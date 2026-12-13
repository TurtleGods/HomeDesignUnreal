"""Deterministic GLB -> OBJ source conversion. No Unreal/editor dependencies.

Preserves node transforms, UVs, normals and material slots; centres X/Z and
grounds Y exactly as the existing Godot model loader does. Output is UE cm.
"""
import base64
import json
import math
from pathlib import Path
import struct


IDENTITY = [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1]


def multiply(a, b):
    return [sum(a[k * 4 + row] * b[col * 4 + k] for k in range(4))
            for col in range(4) for row in range(4)]


def matrix(node):
    if "matrix" in node:
        return node["matrix"]
    x, y, z, w = node.get("rotation", [0, 0, 0, 1])
    sx, sy, sz = node.get("scale", [1, 1, 1])
    tx, ty, tz = node.get("translation", [0, 0, 0])
    return [(1 - 2 * (y*y + z*z))*sx, 2*(x*y + z*w)*sx, 2*(x*z - y*w)*sx, 0,
            2*(x*y - z*w)*sy, (1 - 2*(x*x + z*z))*sy, 2*(y*z + x*w)*sy, 0,
            2*(x*z + y*w)*sz, 2*(y*z - x*w)*sz, (1 - 2*(x*x + y*y))*sz, 0,
            tx, ty, tz, 1]


def point(m, p):
    return [sum(m[k * 4 + row] * p[k] for k in range(3)) + m[12 + row] for row in range(3)]


def normal(m, n):
    # Cofactor matrix is inverse-transpose times determinant. Account for sign.
    a, b, c, d, e, f, g, h, i = m[0], m[4], m[8], m[1], m[5], m[9], m[2], m[6], m[10]
    cof = [e*i-f*h, f*g-d*i, d*h-e*g, c*h-b*i, a*i-c*g, b*g-a*h, b*f-c*e, c*d-a*f, a*e-b*d]
    det = a*cof[0] + b*cof[1] + c*cof[2]
    out = [sum(cof[row*3+k]*n[k] for k in range(3)) * (1 if det >= 0 else -1) for row in range(3)]
    length = math.sqrt(sum(v*v for v in out)) or 1
    return [v/length for v in out]


class Glb:
    def __init__(self, path):
        self.path = Path(path)
        raw = self.path.read_bytes()
        if len(raw) < 20 or struct.unpack_from("<III", raw) != (0x46546C67, 2, len(raw)):
            raise ValueError("Invalid GLB: " + str(path))
        self.document = None
        self.binary = b""
        offset = 12
        while offset < len(raw):
            length, kind = struct.unpack_from("<II", raw, offset)
            chunk = raw[offset+8:offset+8+length]
            if len(chunk) != length:
                raise ValueError("Truncated GLB chunk")
            if kind == 0x4E4F534A:
                self.document = json.loads(chunk)
            elif kind == 0x004E4942:
                self.binary = chunk
            offset += 8 + length
        if not self.document:
            raise ValueError("GLB has no JSON")

    def accessor(self, index):
        data = self.document["accessors"][index]
        if "sparse" in data:
            raise ValueError("Sparse accessor requires an explicit conversion")
        view = self.document["bufferViews"][data["bufferView"]]
        formats = {5120: "b", 5121: "B", 5122: "h", 5123: "H", 5125: "I", 5126: "f"}
        counts = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}
        fmt = "<" + formats[data["componentType"]] * counts[data["type"]]
        step = view.get("byteStride", struct.calcsize(fmt))
        offset = view.get("byteOffset", 0) + data.get("byteOffset", 0)
        return [struct.unpack_from(fmt, self.binary, offset + step*i) for i in range(data["count"])]

    def parts(self):
        nodes = self.document.get("nodes", [])
        roots = self.document.get("scenes", [{}])[self.document.get("scene", 0)].get("nodes")
        if roots is None:
            children = {c for n in nodes for c in n.get("children", [])}
            roots = [i for i in range(len(nodes)) if i not in children]

        def visit(index, parent):
            node = nodes[index]
            world = multiply(parent, matrix(node))
            if "mesh" in node:
                for primitive in self.document["meshes"][node["mesh"]]["primitives"]:
                    if primitive.get("mode", 4) != 4:
                        raise ValueError("Only triangle primitives are supported")
                    attrs = primitive["attributes"]
                    vertices = [point(world, v) for v in self.accessor(attrs["POSITION"])]
                    normals = [normal(world, n) for n in self.accessor(attrs["NORMAL"])] if "NORMAL" in attrs else None
                    uvs = self.accessor(attrs["TEXCOORD_0"]) if "TEXCOORD_0" in attrs else [(0, 0)] * len(vertices)
                    indices = [v[0] for v in self.accessor(primitive["indices"])] if "indices" in primitive else list(range(len(vertices)))
                    determinant = (world[0]*(world[5]*world[10]-world[9]*world[6]) - world[4]*(world[1]*world[10]-world[9]*world[2]) + world[8]*(world[1]*world[6]-world[5]*world[2]))
                    yield dict(vertices=vertices, normals=normals, uvs=uvs, indices=indices,
                               material=primitive.get("material", 0), mirrored=determinant < 0)
            for child in node.get("children", []):
                yield from visit(child, world)

        for root in roots:
            yield from visit(root, IDENTITY)

    def export(self, directory, dimensions):
        directory = Path(directory)
        directory.mkdir(parents=True, exist_ok=True)
        parts = list(self.parts())
        vertices = [v for part in parts for v in part["vertices"]]
        if not vertices:
            raise ValueError("GLB has no geometry")
        low = [min(v[i] for v in vertices) for i in range(3)]
        high = [max(v[i] for v in vertices) for i in range(3)]
        scale = [dimensions[i] * 100 / max(.00001, high[i] - low[i]) for i in range(3)]
        origin = [(low[0]+high[0])/2, low[1], (low[2]+high[2])/2]
        lines = ["mtllib model.mtl", "o model"]
        base = 1
        triangles = 0
        for part in parts:
            for v in part["vertices"]:
                x, y, z = [(v[i]-origin[i])*scale[i] for i in range(3)]
                lines.append("v %.7f %.7f %.7f" % (x, -z, y))
            lines += ["vt %.7f %.7f" % (uv[0], 1-uv[1]) for uv in part["uvs"]]
            # Source dimensions may be adjusted nonuniformly; transform normals too.
            for n in part["normals"] or [(0, 1, 0)] * len(part["vertices"]):
                a = [n[i] / scale[i] for i in range(3)]
                length = math.sqrt(sum(v*v for v in a)) or 1
                lines.append("vn %.7f %.7f %.7f" % (a[0]/length, -a[2]/length, a[1]/length))
            lines.append("usemtl mat_%d" % part["material"])
            lines.append("s 1")
            for offset in range(0, len(part["indices"]), 3):
                face = part["indices"][offset:offset+3]
                if len(face) != 3:
                    raise ValueError("Incomplete triangle")
                if part["mirrored"]:
                    face = [face[0], face[2], face[1]]
                lines.append("f " + " ".join("%d/%d/%d" % (base+i, base+i, base+i) for i in face))
                triangles += 1
            base += len(part["vertices"])
        (directory / "model.obj").write_text("\n".join(lines)+"\n", encoding="ascii")
        materials = self.document.get("materials", [{}])
        (directory / "model.mtl").write_text("\n".join("newmtl mat_%d\nKd 1 1 1\n" % i for i in range(len(materials))), encoding="ascii")
        images = []
        for i, image in enumerate(self.document.get("images", [])):
            suffix = ".jpg" if "jpeg" in image.get("mimeType", "") else ".png"
            if "bufferView" in image:
                view = self.document["bufferViews"][image["bufferView"]]
                content = self.binary[view.get("byteOffset", 0):view.get("byteOffset", 0)+view["byteLength"]]
            elif image.get("uri", "").startswith("data:"):
                content = base64.b64decode(image["uri"].split(",", 1)[1])
            else:
                content = (self.path.parent / image["uri"]).read_bytes()
                suffix = Path(image["uri"]).suffix
            filename = directory / ("image_%d" % i + suffix)
            filename.write_bytes(content)
            images.append(str(filename))
        return dict(triangles=triangles, vertices=len(vertices), materials=materials,
                    textures=self.document.get("textures", []), images=images,
                    dimensions_m=dimensions, obj=str(directory / "model.obj"))


if __name__ == "__main__":
    import sys
    print(json.dumps(Glb(sys.argv[1]).export(sys.argv[2], [float(v) for v in sys.argv[3:6]]), indent=2))

import hashlib
import json
import math
import struct


class Model:
    def __init__(self, target):
        self.target = target
        self.data = bytearray()
        self.doc = dict(asset=dict(version="2.0"), scene=0, scenes=[dict(nodes=[0])],
                        nodes=[dict(mesh=0)], meshes=[dict(primitives=[])],
                        accessors=[], bufferViews=[], materials=[])
        self.groups = []
        self.maps = {}

    def view(self, data):
        views = self.doc["bufferViews"]
        views.append(dict(buffer=0, byteOffset=len(self.data), byteLength=len(data)))
        self.data.extend(data)
        self.data.extend(bytes(-len(data) % 4))
        return len(views)-1

    def material(self, name, color, roughness, texture=None, metal=0):
        pbr = dict(baseColorFactor=[*color, 1], roughnessFactor=roughness, metallicFactor=metal)
        if texture in self.maps:
            pbr["baseColorTexture"] = dict(index=self.maps[texture])
        elif texture:
            png = (self.target.maps / (texture+"_Color.png")).read_bytes()
            images = self.doc.setdefault("images", [])
            i = self.maps[texture] = len(images)
            images.append(dict(bufferView=self.view(png), mimeType="image/png"))
            self.doc.setdefault("textures", []).append(dict(source=i))
            pbr["baseColorTexture"] = dict(index=i)
        self.doc["materials"].append(dict(name=name, pbrMetallicRoughness=pbr))
        self.groups.append([])
        return self.groups[-1]

    def attr(self, rows):
        n = len(rows[0])
        data = b"".join(struct.pack("<"+"f"*n, *row) for row in rows)
        attrs = self.doc["accessors"]
        attrs.append(dict(bufferView=self.view(data), componentType=5126, count=len(rows),
                          type="VEC"+str(n), min=list(map(min, zip(*rows))), max=list(map(max, zip(*rows)))))
        return len(attrs)-1

    def save(self, key, name, size, elevation=0, kind="object", **props):
        for i, group in enumerate(self.groups):
            pos, normals, uv = map(list, zip(*group))
            attrs = dict(POSITION=self.attr(pos), NORMAL=self.attr(normals), TEXCOORD_0=self.attr(uv))
            self.doc["meshes"][0]["primitives"].append(dict(attributes=attrs, material=i, mode=4))
        self.doc["buffers"] = [dict(byteLength=len(self.data))]
        js = json.dumps(self.doc).encode()
        js += b" " * (-len(js) % 4)
        glb = (struct.pack("<4sIII4s", b"glTF", 2, 28+len(js)+len(self.data), len(js), b"JSON")
               + js + struct.pack("<I4s", len(self.data), b"BIN\0") + self.data)
        file = "models/"+key+".glb"
        (self.target.folder / file).write_bytes(glb)
        self.target.catalog["models"].append(dict(id=key, name=name, file=file, dimensions_m=[v/100 for v in size],
            sha256=hashlib.sha256(glb).hexdigest(), properties=dict(type=kind, can_sit=kind in ("sofa","chair","bed"), **props,
            default_elevation_m=elevation/100)))


def face(group, a, b, c, *rest):
    x,y,z = (v-u for u,v in zip(a,b))
    l,m,n = (v-u for u,v in zip(a,c))
    cross = (y*n-z*m,z*l-x*n,x*m-y*l)
    normal = tuple(v/math.hypot(*cross) for v in cross)
    axis = max(range(3), key=lambda i: abs(normal[i]))
    for x,y,z in ([a,b,c,a,c,rest[0]] if rest else [a,b,c]):
        u,v = [(z,-y),(x,z),(x,-y)][axis]
        group.append(((x/100,y/100,z/100), normal, (.5+u/180,.5+(v+(72.5 if axis != 1 else 0))/180)))

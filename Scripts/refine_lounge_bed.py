"""Replace the lounge storage bed in a complete 1.14.0 lounge pack.

The model keeps its original ID so existing catalogue choices resolve to the
newest pack. Source bedroom assets, furniture IDs and older releases stay intact.
"""

from __future__ import annotations

import hashlib
import json
from math import cos, hypot, pi, sin
from pathlib import Path
import shutil
import struct
import zlib
from zipfile import ZIP_DEFLATED, ZipFile

from b03_model import Model, saved


ROOT = Path(__file__).resolve().parents[1]
OLD = saved / "model-packs/homeform-lounge/1.13.0"
NEW = saved / "model-packs/homeform-lounge/1.14.0"
MAPS = saved / "Materials/lounge-bed-1.14.0"
RELEASE = saved / "Release/Homeform-Lounge-1.14.0.zip"


def texture(key: str, color: tuple[int, int, int]) -> None:
    n = 256
    rows = bytearray()
    for y in range(n):
        rows.append(0)
        for x in range(n):
            noise = ((x * 37 + y * 57 + (x * y) % 23) % 11) - 5
            weave = (3 if x % 4 < 2 else -2) + (2 if y % 4 < 2 else -1)
            rows.extend(max(0, min(255, c + noise + weave)) for c in color)

    def chunk(tag: bytes, payload: bytes) -> bytes:
        return (struct.pack(">I", len(payload)) + tag + payload
                + struct.pack(">I", zlib.crc32(tag + payload) & 0xffffffff))

    png = (b"\x89PNG\r\n\x1a\n"
           + chunk(b"IHDR", struct.pack(">IIBBBBB", n, n, 8, 2, 0, 0, 0))
           + chunk(b"IDAT", zlib.compress(bytes(rows), 9)) + chunk(b"IEND", b""))
    (MAPS / f"{key}_Color.png").write_bytes(png)


def unit(a):
    length = hypot(*a)
    return tuple(v / length for v in a)


def sub(a, b):
    return tuple(x - y for x, y in zip(a, b))


def cross(a, b):
    return (a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0])


def triangle(group, a, b, c, outward=None):
    normal = cross(sub(b[0], a[0]), sub(c[0], a[0]))
    if sum(x*y for x, y in zip(normal, outward if outward is not None else a[1])) < 0:
        b, c = c, b
    group.extend((tuple(v/100 for v in p), n, uv) for p, n, uv in (a, b, c))


def box(group, x0, x1, y0, y1, z0, z1, tile=1.8, vertical=False):
    faces = (
        (((x0,y0,z1),(x1,y0,z1),(x1,y1,z1),(x0,y1,z1)), (0,0,1)),
        (((x1,y0,z0),(x0,y0,z0),(x0,y1,z0),(x1,y1,z0)), (0,0,-1)),
        (((x1,y0,z1),(x1,y0,z0),(x1,y1,z0),(x1,y1,z1)), (1,0,0)),
        (((x0,y0,z0),(x0,y0,z1),(x0,y1,z1),(x0,y1,z0)), (-1,0,0)),
        (((x0,y1,z1),(x1,y1,z1),(x1,y1,z0),(x0,y1,z0)), (0,1,0)),
        (((x0,y0,z0),(x1,y0,z0),(x1,y0,z1),(x0,y0,z1)), (0,-1,0)),
    )
    for points, normal in faces:
        v = []
        for p in points:
            a = p[0] if abs(normal[2]) else p[2]
            b = p[1] if abs(normal[1]) < .5 else p[2]
            uv = (b/100/tile, a/100/tile) if vertical else (a/100/tile, b/100/tile)
            v.append((p, normal, uv))
        triangle(group, v[0], v[1], v[2])
        triangle(group, v[0], v[2], v[3])


def rounded_rect(width, depth, radius, steps=8):
    vertices = []
    for sx, sz, offset in ((1,1,0),(-1,1,1),(-1,-1,2),(1,-1,3)):
        for j in range(steps+1):
            angle = (offset+j/steps)*pi/2
            vertices.append((sx*(width/2-radius)+radius*cos(angle),
                             sz*(depth/2-radius)+radius*sin(angle)))
    return vertices


def mattress(group):
    outline = rounded_rect(148, 186, 4.5, 9)
    rings = []
    for y, inset in ((27,2.6),(29,0),(45.5,0),(48,2.6)):
        rings.append([(x*(1-inset/74), y, z*(1-inset/93)) for x,z in outline])
    count = len(outline)
    for lower, upper in zip(rings, rings[1:]):
        for j in range(count):
            k = (j+1)%count
            a,b,c,d = lower[j],lower[k],upper[k],upper[j]
            normal = unit(cross(sub(b,a),sub(d,a)))
            vertices = [(p,normal,(p[0]/42,p[2]/42)) for p in (a,b,c,d)]
            triangle(group,vertices[0],vertices[1],vertices[2])
            triangle(group,vertices[0],vertices[2],vertices[3])
    top = [(p,(0,1,0),(p[0]/42,p[2]/42)) for p in rings[-1]]
    center = ((0,48,0),(0,1,0),(0,0))
    for j in range(count):
        triangle(group,center,top[j],top[(j+1)%count])


def cushion(group, center, size, power=3.6, lean=.0, steps=14, tile=.42):
    def vertex(q):
        scale = sum(abs(a)**power for a in q)**(-1/power)
        x,y,z = (a*scale*b/2 for a,b in zip(q,size))
        nx,ny,nz = (a*abs(a)**(power-2)/b for a,b in zip(q,size))
        z -= lean*y
        ny += lean*nz
        normal = unit((nx,ny,nz))
        return ((center[0]+x,center[1]+y,center[2]+z),normal,
                ((x+.3*z)/100/tile,(-y+.3*z)/100/tile))
    for axis in range(3):
        for sign in (-1,1):
            grid = []
            for j in range(steps+1):
                row = []
                for i in range(steps+1):
                    q = [0,0,0]
                    q[axis] = sign
                    q[(axis+1)%3] = sign*(2*i/steps-1)
                    q[(axis+2)%3] = 2*j/steps-1
                    row.append(vertex(q))
                grid.append(row)
            for a,b in zip(grid,grid[1:]):
                for i in range(steps):
                    triangle(group,a[i],a[i+1],b[i+1])
                    triangle(group,a[i],b[i+1],b[i])


def cover(group, half_width, z0, z1, height, side_drop, foot_drop, phase=0):
    nx,nz = 24,28
    def y_at(x,z):
        folds = (.9*sin(.11*z+.04*x+phase)+.55*sin(.17*x-.04*z+phase))
        return height+folds-.55*(abs(x)/half_width)**8
    def top(x,z):
        dyx = .04*.9*cos(.11*z+.04*x+phase)+.17*.55*cos(.17*x-.04*z+phase)
        dyz = .11*.9*cos(.11*z+.04*x+phase)-.04*.55*cos(.17*x-.04*z+phase)
        return ((x,y_at(x,z),z),unit((-dyx,1,-dyz)),(x/43,z/43))
    grid = [[top(-half_width+2*half_width*i/nx,z0+(z1-z0)*j/nz)
             for i in range(nx+1)] for j in range(nz+1)]
    for a,b in zip(grid,grid[1:]):
        for i in range(nx):
            triangle(group,a[i],a[i+1],b[i+1])
            triangle(group,a[i],b[i+1],b[i])
    for sign in (-1,1):
        for j in range(nz):
            zs = (z0+(z1-z0)*j/nz,z0+(z1-z0)*(j+1)/nz)
            edge = [top(sign*half_width,z) for z in zs]
            hem = [((sign*(half_width+2),y_at(sign*half_width,z)-side_drop+.8*sin(.13*z+phase),z),
                    (sign,.12,0),(z/43,side_drop/43)) for z in zs]
            triangle(group,edge[0],edge[1],hem[1],(sign,0,0))
            triangle(group,edge[0],hem[1],hem[0],(sign,0,0))
    for i in range(nx):
        xs = (-half_width+2*half_width*i/nx,-half_width+2*half_width*(i+1)/nx)
        edge = [top(x,z1) for x in xs]
        hem = [((x,y_at(x,z1)-foot_drop+.7*sin(.08*x+phase),z1+2),
                (0,.12,1),(x/43,foot_drop/43)) for x in xs]
        triangle(group,edge[0],edge[1],hem[1],(0,0,1))
        triangle(group,edge[0],hem[1],hem[0],(0,0,1))


def make_bed(target):
    model = Model(target)
    oak = model.material("淺橡木床架與抽面",(1,1,1),.55,"oak")
    recess = model.material("抽屜陰影縫",(.20,.14,.10),.91)
    sheet = model.material("柔白棉床墊與床單",(1,1,1),.94,"cotton")
    duvet = model.material("米色織紋被套",(1,1,1),.96,"duvet")
    olive = model.material("灰棕床毯",(1,1,1),.96,"olive")
    tan = model.material("亞麻棕靠枕",(1,1,1),.95,"tan")
    sage = model.material("灰米色靠枕",(1,1,1),.95,"sage")

    box(oak,-70,70,0,4,-90,90,vertical=True)
    box(oak,-75,75,4,27,-94,94,vertical=True)
    box(oak,-76,76,26.5,28,-95,95)
    # The shadow recess sits behind separate drawer fronts, including at the foot.
    box(recess,-75,75,5.2,25.8,94,94.5)
    for x0,x1 in ((-74.8,-.25),(.25,74.8)):
        box(oak,x0,x1,5.5,25.2,94.5,95.7,vertical=True)
        box(recess,x0+.6,x1-.6,24.5,25.25,95.72,95.75)
    for side in (-1,1):
        gap0,gap1 = (-75.2,-75) if side<0 else (75,75.2)
        x0,x1 = (-76,-75.25) if side<0 else (75.25,76)
        box(recess,gap0,gap1,5,25.8,-87,88)
        for z0,z1 in ((-86,-.3),(.3,87)):
            box(oak,x0,x1,5.5,25.2,z0,z1,vertical=True)
    mattress(sheet)
    cover(sheet,73,-84,-26,48.5,2,1,.1)
    cover(duvet,80,-28,97,51,14,21,.6)
    cover(olive,78,-49,-14,52.3,16,4,1.4)
    for side in (-1,1):
        cushion(sage,(side*37,69,-75),(66,39,17),3.5,.22)
        cushion(tan,(side*35,66,-60),(47,29,14),3.4,.16)
        cushion(sheet,(side*37,56,-43),(64,14,38),3.8,-.07)

    points = [p for group in model.groups for p,_,_ in group]
    low = [min(axis) for axis in zip(*points)]
    high = [max(axis) for axis in zip(*points)]
    shift = (-(low[0]+high[0])/2,-low[1],-(low[2]+high[2])/2)
    for group in model.groups:
        for j,(p,n,uv) in enumerate(group):
            group[j] = (tuple(a+b for a,b in zip(p,shift)),n,uv)
    size = tuple(round((b-a)*100,2) for a,b in zip(low,high))
    model.save("platform-bed-oak-152","橡木色收納床 152 × 190 cm",size,kind="bed",
               seat_height_ratio=round(48/size[1],6),seat_width_ratio=round(148/size[0],6),
               seat_back_ratio=.25,seat_depth_ratio=round(45/size[2],6))
    return size


def main():
    if not OLD.exists():
        raise SystemExit(f"Missing base lounge pack: {OLD}")
    if NEW.exists() or RELEASE.exists():
        raise SystemExit("Version 1.14.0 already exists; release versions are immutable.")
    MAPS.mkdir(parents=True,exist_ok=True)
    shutil.copyfile(saved/"Materials/b03-tv/oak_Color.png",MAPS/"oak_Color.png")
    for key,rgb in (("cotton",(244,241,235)),("duvet",(211,199,177)),
                    ("olive",(127,123,106)),("tan",(180,160,133)),("sage",(164,161,146))):
        texture(key,rgb)
    shutil.copytree(OLD,NEW)
    class Target:
        folder = NEW
        maps = MAPS
        catalog = {"models":[]}
    size = make_bed(Target)
    catalog_path = NEW/"catalog.json"
    catalog = json.loads(catalog_path.read_text(encoding="utf-8"))
    catalog["version"] = "1.14.0"
    entry = next(item for item in catalog["models"] if item["id"]=="platform-bed-oak-152")
    generated = Target.catalog["models"][0]
    entry.update(dimensions_m=generated["dimensions_m"],sha256=generated["sha256"],
                 properties=generated["properties"])
    catalog_path.write_text(json.dumps(catalog,ensure_ascii=False,indent=2)+"\n",encoding="utf-8")
    source_path = NEW/"source/platform-bed-oak-152.json"
    source = json.loads(source_path.read_text(encoding="utf-8"))
    source["construction"] = "Rounded mattress, sculpted pillows, draped duvet and throw, separate drawer fronts with shadow recesses, oak grain and woven fabrics."
    source_path.write_text(json.dumps(source,ensure_ascii=False,indent=2)+"\n",encoding="utf-8")
    notes = NEW/"RELEASE-NOTES.md"
    previous = notes.read_text(encoding="utf-8") if notes.exists() else ""
    notes.write_text("# 1.14.0\n\n修正橡木色收納床床罩側邊與床尾布面偶爾反轉而出現的黑色缺面。其餘 45 件家具維持原樣。\n\n"+previous,encoding="utf-8")
    RELEASE.parent.mkdir(parents=True,exist_ok=True)
    with ZipFile(RELEASE,"w",ZIP_DEFLATED) as archive:
        for f in sorted(NEW.rglob("*")):
            if f.is_file():
                archive.write(f,f.relative_to(NEW).as_posix())
    digest = hashlib.sha256(RELEASE.read_bytes()).hexdigest()
    Path(str(RELEASE)+".sha256").write_text(f"{digest}  {RELEASE.name}\n",encoding="ascii")
    print(RELEASE, "models",len(catalog["models"]),"bed cm",size)


if __name__=="__main__":
    main()

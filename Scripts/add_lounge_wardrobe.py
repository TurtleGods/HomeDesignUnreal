"""Add the white two-door tall wardrobe (60 x 42 x 201 cm) to a complete lounge pack.

Copies the installed 1.14.0 pack to 1.15.0 and adds one model; the other furniture,
their IDs and older releases stay intact. Centimetres, Y up, +Z front.
Run with: uv run python Scripts/add_lounge_wardrobe.py   (add --replace to rebuild an unpublished 1.15.0)
"""
from __future__ import annotations

import hashlib
import json
from math import cos, hypot, pi, sin
import sys
from pathlib import Path
import shutil
from zipfile import ZIP_DEFLATED, ZipFile

from b03_model import Model, saved

OLD = saved / "model-packs/homeform-lounge/1.14.0"
NEW = saved / "model-packs/homeform-lounge/1.15.0"
MAPS = saved / "Materials/lounge-wardrobe-1.15.0"
RELEASE = saved / "Release/Homeform-Lounge-1.15.0.zip"
KEY, NAME = "wardrobe-white-doors-60", "白色雙門高衣櫃 60 × 42 × 201 cm"


def sub(a, b): return tuple(p-q for p, q in zip(a, b))
def cross(a, b): return (a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0])
def dot(a, b): return sum(p*q for p, q in zip(a, b))


def flat(group, points, outward, tile=1.8, vertical=False):
    """A flat convex polygon facing `outward`, textured by position so adjoining boards share one grain."""
    n = cross(sub(points[1], points[0]), sub(points[2], points[0]))
    if dot(n, outward) < 0:
        points, n = points[::-1], tuple(-v for v in n)
    length = hypot(*n)
    n = tuple(v/length for v in n)
    axis = max(range(3), key=lambda i: abs(n[i]))
    def vertex(p):
        u, v = [(p[2], p[1]), (p[0], p[2]), (p[0], p[1])][axis]
        u, v = u/100/tile, -v/100/tile
        return (tuple(c/100 for c in p), n, (v, u) if vertical else (u, v))
    for i in range(1, len(points)-1):
        group.extend((vertex(points[0]), vertex(points[i]), vertex(points[i+1])))


def box(group, x0, x1, y0, y1, z0, z1, bevel=.12, vertical=False):
    """A board with eased edges: six faces, twelve chamfers and eight corners."""
    lo, hi = (x0, y0, z0), (x1, y1, z1)
    b = min(bevel, *((h-l)/3 for l, h in zip(lo, hi)))
    def corner(signs, flush):
        return tuple((hi[k] if s > 0 else lo[k]) - (0 if k == flush else s*b) for k, s in enumerate(signs))
    def signs(**at):
        return tuple(at.get(k, 0) for k in "xyz")
    names = "xyz"
    for k in range(3):
        i, j = (k+1) % 3, (k+2) % 3
        for s in (-1, 1):
            quad = [corner(signs(**{names[k]: s, names[i]: si, names[j]: sj}), k)
                    for si, sj in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
            flat(group, quad, signs(**{names[k]: s}), vertical=vertical)
        for si in (-1, 1):
            for sj in (-1, 1):
                quad = [corner(signs(**{names[k]: sk, names[i]: si, names[j]: sj}), flush)
                        for flush, order in ((i, (-1, 1)), (j, (1, -1))) for sk in order]
                flat(group, quad, signs(**{names[i]: si, names[j]: sj}), vertical=vertical)
    for sx in (-1, 1):
        for sy in (-1, 1):
            for sz in (-1, 1):
                flat(group, [corner((sx, sy, sz), k) for k in range(3)], (sx, sy, sz), vertical=vertical)


def plate(group, outline, z0, z1):
    """Extrude a convex outline drawn in the XY plane from z0 to z1."""
    cx, cy = (sum(axis)/len(outline) for axis in zip(*outline))
    flat(group, [(x, y, z1) for x, y in outline], (0, 0, 1))
    flat(group, [(x, y, z0) for x, y in outline], (0, 0, -1))
    for (ax, ay), (bx, by) in zip(outline, outline[1:]+outline[:1]):
        flat(group, [(ax, ay, z0), (bx, by, z0), (bx, by, z1), (ax, ay, z1)], ((ax+bx)/2-cx, (ay+by)/2-cy, 0))


def make_wardrobe(target):
    model = Model(target)
    # The same plain white and dark recess as the pack's other white cabinets (white-three-drawer-80, wall-storage-*).
    white = (.9, .89, .86)
    carcass = model.material("白色櫃體", white, .48)
    door = model.material("白色門片", white, .48)
    gap = model.material("門縫陰影", (.018, .019, .02), .8)
    leg = model.material("黑色調整腳", (.05, .05, .05), .5)
    hinge = model.material("鍍鎳鉸鍊", (.72, .72, .7), .35, None, .8)
    for x0, x1 in ((-30, -28.2), (28.2, 30)):
        box(carcass, x0, x1, 1.2, 201, -21, 19.2)                        # side panels
    box(carcass, -28.2, 28.2, 199.2, 201, -21, 19.2)                     # top
    box(carcass, -28.2, 28.2, 1.2, 3, -21, 19.2)                         # bottom
    box(carcass, -28.2, 28.2, 3, 199.2, -20.6, -20.2, .05)               # back
    box(gap, -29.6, 29.6, 1.6, 200.6, 18.9, 19.3, .02)                   # shadow behind the door gaps
    for x0, x1 in ((-29.8, -.15), (.15, 29.8)):                          # two equal full-overlay doors, no handles
        box(door, x0, x1, 1.5, 200.8, 19.4, 21, .14, vertical=True)
    for x in (-28.9, 28.9):                                              # hinge plates seen from the side
        for y in (22, 100, 178):
            box(hinge, x-.5, x+.5, y-2.2, y+2.2, 19.2, 19.42, .05)
    for x in (-26.5, 26.5):                                              # adjustable feet
        for z in (-17.5, 15.5):
            box(leg, x-1.4, x+1.4, 0, .5, z-1.4, z+1.4, .1)
            box(leg, x-.8, x+.8, .5, 1.2, z-.8, z+.8, .1)
    # Black half-round edge pulls, 40 x 60 mm, meeting at the centre gap 92 cm above the floor.
    pull = model.material("黑色半圓把手", (.03, .03, .032), .45)
    for side in (-1, 1):
        edge = side*.15
        outline = [(edge, 89.)]+[(edge+side*4*cos(a), 92+3*sin(a)) for a in (-pi/2+pi*i/24 for i in range(25))][1:-1]+[(edge, 95.)]
        plate(pull, outline, 22.6, 22.9)                                 # the half-round grip plate
        box(pull, min(edge, edge+side*.3), max(edge, edge+side*.3), 89, 95, 21, 22.75, .05)   # the web folding back to the door edge
        box(pull, min(edge, edge+side*1.6), max(edge, edge+side*1.6), 89.2, 94.8, 21, 21.12, .03)  # mounting foot on the door face
    # The pulls stand 1.9 cm proud of the doors; centre the whole piece on its bounds.
    for group in model.groups:
        for j, (p, n, uv) in enumerate(group):
            group[j] = ((p[0], p[1], p[2]-.0095), n, uv)
    model.save(KEY, NAME, (60, 201, 43.9), kind="storage")


def main():
    if not OLD.exists():
        raise SystemExit(f"Missing base lounge pack: {OLD}")
    if "--replace" in sys.argv:        # only while 1.15.0 is still unpublished
        shutil.rmtree(NEW, ignore_errors=True)
        for stale in (RELEASE, Path(str(RELEASE)+".sha256")):
            stale.unlink(missing_ok=True)
    if NEW.exists() or RELEASE.exists():
        raise SystemExit("Version 1.15.0 already exists; release versions are immutable. Pass --replace only if it was never published.")
    shutil.rmtree(MAPS, ignore_errors=True)   # no texture maps are needed any more
    shutil.copytree(OLD, NEW)

    class Target:
        folder = NEW
        maps = MAPS
        catalog = {"models": []}
    make_wardrobe(Target)
    catalog_path = NEW/"catalog.json"
    catalog = json.loads(catalog_path.read_text(encoding="utf-8"))
    if any(item["id"] == KEY for item in catalog["models"]):
        raise SystemExit(f"{KEY} is already in the base pack.")
    catalog["version"] = "1.15.0"
    generated = Target.catalog["models"][0]
    after = next(i for i, item in enumerate(catalog["models"]) if item["id"] == "wardrobe-white-oak-268")
    catalog["models"].insert(after+1, dict(id=KEY, name=NAME, file=generated["file"], dimensions_m=generated["dimensions_m"],
                                           sha256=generated["sha256"], properties={"type": "storage", "can_sit": False},
                                           accuracy="visual approximation"))
    catalog_path.write_text(json.dumps(catalog, ensure_ascii=False, indent=2)+"\n", encoding="utf-8")
    (NEW/"source"/f"{KEY}.json").write_text(json.dumps({
        "id": KEY, "name": NAME, "size_m": [0.60, 2.01, 0.439], "doors": 2,
        "reference": "User-supplied product photo with stated size 60 x 42 x 201 cm",
        "accuracy": "Independent visual approximation. Outer size as stated; body 42 cm deep plus 1.9 cm for the pulls; two equal 30 cm full-overlay doors with black half-round edge pulls (40 x 60 mm) at the centre gap, fixed closed, so the interior is not modelled.",
        "properties": {"type": "storage", "can_sit": False}}, ensure_ascii=False, indent=2)+"\n", encoding="utf-8")
    notes = NEW/"RELEASE-NOTES.md"
    previous = notes.read_text(encoding="utf-8") if notes.exists() else ""
    notes.write_text("# 1.15.0\n\n新增白色雙門高衣櫃，寬 60 × 深 42 × 高 201 cm：兩片等寬全蓋門片、中縫一對黑色半圓把手（40 × 60 mm，含把手總深 43.9 cm）、黑色調整腳，門片固定關閉。"
                     f"其餘 {len(catalog['models'])-1} 件家具維持原樣。\n\n"+previous, encoding="utf-8")
    with ZipFile(RELEASE, "w", ZIP_DEFLATED) as archive:
        for f in sorted(NEW.rglob("*")):
            if f.is_file():
                archive.write(f, f.relative_to(NEW).as_posix())
    digest = hashlib.sha256(RELEASE.read_bytes()).hexdigest()
    Path(str(RELEASE)+".sha256").write_text(f"{digest}  {RELEASE.name}\n", encoding="ascii")
    print(RELEASE, "models", len(catalog["models"]))


if __name__ == "__main__":
    main()

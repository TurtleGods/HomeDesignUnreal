"""Build the 60 x 45 x 45 cm planted aquarium model pack.

The GLB is the static fallback. Homeform's aquarium actor adds clear panes and
animated fish when the app supports the `aquarium` catalog type.
"""
from pathlib import Path
from types import SimpleNamespace
import json
import math
import zipfile

from b03_model import Model, face


ROOT = Path(__file__).resolve().parents[1]
FOLDER = ROOT / "SourceAssets/model-packs/aquarium"
FOLDER.joinpath("models").mkdir(parents=True, exist_ok=True)
catalog = {
    "format": "homeform-model-pack-v1",
    "id": "homeform-aquarium",
    "version": "1.0.0",
    "name": "魚缸與水族造景",
    "models": [],
}
target = SimpleNamespace(folder=FOLDER, maps=FOLDER, catalog=catalog)
model = Model(target)
oak = model.material("warm_oak", (.53, .36, .20), .74)
rim = model.material("graphite_rim", (.055, .065, .068), .54)
sand = model.material("river_sand", (.42, .37, .29), .92)
stone = model.material("slate_stone", (.30, .33, .31), .9)
leaf = model.material("aquatic_plants", (.12, .34, .19), .87)
orange = model.material("amber_fish", (.83, .39, .12), .63)
blue = model.material("blue_fish", (.22, .55, .64), .62)


def box(group, x, y, z, w, h, d):
    a, b, c = x-w/2, x+w/2, y-h/2
    e, f, g = y+h/2, z-d/2, z+d/2
    quads = [
        ((a,c,f),(a,c,g),(b,c,g),(b,c,f)),
        ((a,e,g),(a,e,f),(b,e,f),(b,e,g)),
        ((a,c,g),(a,e,g),(b,e,g),(b,c,g)),
        ((b,c,f),(b,e,f),(a,e,f),(a,c,f)),
        ((a,c,f),(a,e,f),(a,e,g),(a,c,g)),
        ((b,c,g),(b,e,g),(b,e,f),(b,c,f)),
    ]
    for quad in quads:
        face(group, *quad)


def ellipsoid(group, x, y, z, rx, ry, rz, rings=8, segments=12):
    def point(i, j):
        theta = math.pi * i / rings
        phi = math.tau * j / segments
        return (x + rx * math.sin(theta) * math.cos(phi),
                y + ry * math.cos(theta),
                z + rz * math.sin(theta) * math.sin(phi))
    for i in range(rings):
        for j in range(segments):
            a, b, c, d = point(i,j), point(i,j+1), point(i+1,j+1), point(i+1,j)
            if i > 0:
                face(group, a, b, c)
            if i < rings - 1:
                face(group, a, c, d)


box(oak, 0, 2, 0, 60, 4, 45)
box(rim, 0, 5, 0, 59, 2, 44)
box(oak, 0, 43.5, 0, 60, 3, 45)
box(rim, 0, 41.8, 0, 59, .8, 44)
box(sand, 0, 7, 0, 57, 2, 42)
for args in [(-19, 9, -9, 4.5, 2.5, 3), (15, 8.5, -10, 3.5, 2, 2.5), (4, 8, 12, 2.5, 1.5, 2)]:
    ellipsoid(stone, *args)
for group in range(3):
    x = (-21, 21, -6)[group]
    z = (-14, -14, -12)[group]
    for stem in range(4):
        height = 10 + ((stem + group) % 3) * 4
        ellipsoid(leaf, x + stem * 1.8, 9 + height / 2, z + stem * 1.7, .6, height / 2, .7)
for material, x, y, z in [(orange,-10,22,0),(blue,10,27,6)]:
    ellipsoid(material, x, y, z, 2.75, 1.6, 1.25)
    ellipsoid(material, x-3.8, y, z, 1.25, 1.8, .55)

model.save("planted-aquarium-60x45x45", "淺橡木水草魚缸 60 × 45 × 45 cm", (60, 45, 45),
           kind="aquarium", fish_count=3, animated=True)
(FOLDER / "catalog.json").write_text(json.dumps(catalog, ensure_ascii=False, indent=2), encoding="utf-8")
(FOLDER / "README.md").write_text(
    "# 淺橡木水草魚缸\n\n外尺寸 60 × 45 × 45 cm（寬 × 深 × 高）。"
    "Homeform 水族缸物件使用透明玻璃、砂石與水草，並讓三尾魚在缸內循環游動。"
    "靜態 GLB 是舊版程式的預覽；游動效果需要支援 aquarium 物件的新版 Homeform。\n",
    encoding="utf-8",
)
release = ROOT / "Saved/Release"
release.mkdir(parents=True, exist_ok=True)
zip_path = release / "Homeform-Aquarium-1.0.0.zip"
with zipfile.ZipFile(zip_path, "w", zipfile.ZIP_DEFLATED) as archive:
    for path in [FOLDER / "catalog.json", FOLDER / "models/planted-aquarium-60x45x45.glb", FOLDER / "README.md"]:
        archive.write(path, path.relative_to(FOLDER).as_posix())
print(zip_path)

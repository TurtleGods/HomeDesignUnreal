"""Build the Nordic finishes: a grey-washed oak floor and a teal weave, recoloured from installed packs.

Reads the Poly Haven wood pack and the B03 finishes from Saved/model-packs/.materials, writes
Saved/Materials/Homeform-nordic-1.0.0.zip and installs the same files for the editor.
Run with: uv run --with pillow python Scripts/build_nordic_surfaces.py
"""
import hashlib
import json
import shutil
from pathlib import Path
from zipfile import ZipFile, ZIP_STORED

from PIL import Image, ImageEnhance, ImageStat

saved = Path(__file__).resolve().parents[1]/"Saved"
installed = saved/"model-packs/.materials"
pack_id, version = "homeform-nordic", "1.0.0"
out = saved/"Materials/nordic"


def recolour(source, target, saturation, contrast):
    """Keep the grain, move the average colour to target."""
    image = ImageEnhance.Contrast(ImageEnhance.Color(Image.open(source).convert("RGB")).enhance(saturation)).enhance(contrast)
    mean = ImageStat.Stat(image).mean
    bands = [band.point(lambda v, k=target[i]/mean[i]: min(255, round(v*k))) for i, band in enumerate(image.split())]
    return Image.merge("RGB", bands)


def tint(source, target):
    """A one-colour cloth: the weave's light and shade on a new dye."""
    grey = Image.open(source).convert("L")
    mean = ImageStat.Stat(grey).mean[0]
    return Image.merge("RGB", [grey.point(lambda v, c=c: min(255, round(v/mean*c))) for c in target])


def build():
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    wood, b03 = installed/"homeform-wood@1.0.0", installed/"homeform-b03-surfaces@1.2.0"
    materials = []

    def add(key, name, size, depth, colour, normal, roughness, source=None):
        colour.save(out/f"{key}_Color.jpg", quality=93, subsampling=0)
        files = [f"{key}_Color.jpg"]
        for channel, path in (("Normal", normal), ("Roughness", roughness)):
            files.append(f"{key}_{channel}{path.suffix}")
            shutil.copyfile(path, out/files[-1])
        entry = dict(Id=key, Name=name, DefaultSize=size, NormalDepth=depth, RoughnessScale=1, MirrorRepeat=False, SampleRegion=[0, 0, 1, 1],
                     Sha256={f: hashlib.sha256((out/f).read_bytes()).hexdigest() for f in files},
                     Color=files[0], Normal=files[1], Roughness=files[2])
        if source:
            entry["Source"] = source
        materials.append(entry)

    add("grey_oak_planks", "北歐 · 灰橡木地板", 1.2, .5, recolour(wood/"oak_wood_planks_Color.jpg", (190, 176, 160), .42, .8),
        wood/"oak_wood_planks_Normal.jpg", wood/"oak_wood_planks_Roughness.jpg", "https://polyhaven.com/a/oak_wood_planks")
    add("teal_weave", "北歐 · 湖水綠織布", .64, .58, tint(b03/"pebble_Color.png", (38, 128, 132)), b03/"pebble_Normal.png", b03/"pebble_Roughness.png")
    add("mustard_weave", "北歐 · 芥末黃織布", .64, .58, tint(b03/"pebble_Color.png", (214, 163, 62)), b03/"pebble_Normal.png", b03/"pebble_Roughness.png")

    catalog = dict(Format="homeform-material-pack-v1", Id=pack_id, Version=version, Name="北歐 · 淺木與織布", Materials=materials)
    (out/"catalog.json").write_text(json.dumps(catalog, ensure_ascii=False, indent=2), encoding="utf-8")
    (out/"LICENSE.txt").write_text("grey_oak_planks is recoloured from Poly Haven 'Oak Wood Planks' (CC0).\n"
                                   "The weaves are recoloured from the Homeform B03 fine weave.\n", encoding="utf-8")
    target = saved/f"Materials/Homeform-nordic-{version}.zip"
    with ZipFile(target, "w", ZIP_STORED) as z:
        for f in sorted(out.iterdir()):
            z.write(f, f.name)
    Path(str(target)+".sha256").write_text(hashlib.sha256(target.read_bytes()).hexdigest()+"  "+target.name+"\n")
    # An installed version is immutable in the app, so only a missing one is put in place.
    live = installed/f"{pack_id}@{version}"
    if not live.exists():
        shutil.copytree(out, live)
    print(target, len(materials), "installed" if live.exists() else "")


if __name__ == "__main__":
    build()

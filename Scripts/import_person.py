"""Prepare the standing and seated person (SourceAssets/Characters) as cooked meshes.

Uses the same GLB conversion as the model packs. The source materials are all
flagged as blended; only hair, eyebrows and eyelashes need their alpha, as a
cut-out, and everything else is drawn solid.
"""
import hashlib
from pathlib import Path
import sys
import unreal as u

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "Scripts"))
import import_catalog

# Metres as (width, height, depth): the figures built by the character tool, 1.70 m tall.
PEOPLE = [("character-suit-170.glb", "Standing", [.5783, 1.70, .3242]),
          ("character-suit-170-sit.glb", "Seated", [.5783, 1.2949, .6823])]
STRANDS = ("long01", "eyebrow", "eyelashes")
original = import_catalog.material


def material(source, conversion, index, folder):
    source = dict(source)
    if any(word in source.get("name", "") for word in STRANDS):
        source.update(alphaMode="MASK", alphaCutoff=.35, doubleSided=True)
    else:
        source["alphaMode"] = "OPAQUE"
    return original(source, conversion, index, folder)


import_catalog.material = material
folder = ROOT / "SourceAssets" / "Characters"
for filename, name, size in PEOPLE:
    model = dict(id="Suit170_" + name, file=filename, dimensions_m=size,
                 sha256=hashlib.sha256((folder / filename).read_bytes()).hexdigest())
    mesh = import_catalog.prepare(model, folder / "catalog.json", "/Game/Homeform/People/" + name)
    # People are walked around, not into: a simple box keeps them out of the way cheaply.
    u.log("HOMEFORM_PERSON_READY %s %s" % (name, mesh.get_path_name()))
u.log("HOMEFORM_PEOPLE_OK")

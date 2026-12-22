"""Publishes a new version of a material pack with extra materials added.

    python Scripts/extend_material_pack.py <slug> <base.zip> <new version> [--name <pack name>]

The materials to add are the folders under SourceAssets/material-packs/<slug>/
that hold a material.json (one entry of a homeform-material-pack-v1 catalogue)
beside its three maps. Everything in the base ZIP is carried over unchanged.
Writes Homeform-<slug>-<version>.zip and its .sha256 into Saved/Release, and the
new catalog.json into SourceAssets/material-packs/<slug>/. Material ZIPs are not
kept in the repository; the base ZIP comes from the pack's GitHub release.
"""
import argparse
import hashlib
import json
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
args = argparse.ArgumentParser()
args.add_argument("slug"); args.add_argument("base"); args.add_argument("version"); args.add_argument("--name")
args = args.parse_args()
home = ROOT / "SourceAssets" / "material-packs" / args.slug
sha = lambda data: hashlib.sha256(data).hexdigest()

with zipfile.ZipFile(args.base) as base:
    files = {name: base.read(name) for name in base.namelist()}
pack = json.loads(files["catalog.json"].decode("utf-8-sig"))
assert pack["Format"] == "homeform-material-pack-v1" and pack["Id"] == "homeform-" + args.slug, pack["Id"]
added = []
for sheet in sorted(home.glob("*/material.json")):
    entry = json.loads(sheet.read_text(encoding="utf-8"))
    assert all(m["Id"] != entry["Id"] for m in pack["Materials"]), entry["Id"]
    for kind in ("Color", "Normal", "Roughness"):
        name = entry[kind]
        data = (sheet.parent / name).read_bytes()
        assert name not in files and sha(data) == entry["Sha256"][name], name
        files[name] = data
    pack["Materials"].append(entry)
    added.append(entry["Name"])
assert added, "no material.json under " + str(home)
pack["Version"] = args.version
if args.name:
    pack["Name"] = args.name
note = "Added in %s, not covered by the notice below: %s.\n" % (args.version, ", ".join(added))
files["LICENSE.txt"] = note.encode("utf-8") + files.get("LICENSE.txt", b"")
catalog = (json.dumps(pack, ensure_ascii=False, indent=2) + "\n").encode("utf-8")
files["catalog.json"] = catalog

name = "Homeform-%s-%s.zip" % (args.slug, args.version)
release = ROOT / "Saved" / "Release"
release.mkdir(parents=True, exist_ok=True)
target = release / name
with zipfile.ZipFile(target, "w", zipfile.ZIP_DEFLATED) as out:
    for item, data in files.items():
        out.writestr(zipfile.ZipInfo(item, (2026, 1, 1, 0, 0, 0)), data, zipfile.ZIP_DEFLATED)
archive = target.read_bytes()
(home / "catalog.json").write_bytes(catalog)
(release / (name + ".sha256")).write_text("%s  %s\n" % (sha(archive), name), encoding="utf-8", newline="\n")
print(name, len(archive), len(pack["Materials"]), sha(archive))

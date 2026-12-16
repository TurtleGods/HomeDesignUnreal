"""Combine B03 phase outputs, dining and woven sofa into two Homeform installers."""
import hashlib
import json
from pathlib import Path
from zipfile import ZipFile, ZIP_DEFLATED, ZIP_STORED

release = Path(__file__).resolve().parents[1]/"Saved/Release"
# The two packs are versioned separately: new objects that reuse existing finishes
# only raise the model pack.
versions = dict(Models="1.5.0", Materials="1.2.0")
parts = ("TV", "Living", "Window", "Lighting", "Sofa", "Dining")


def combine(surfaces, inputs):
    label = "Materials" if surfaces else "Models"
    version = versions[label]
    if surfaces:
        key = "Materials"
        catalog = dict(Format="homeform-material-pack-v1", Id="homeform-b03-surfaces",
                       Version=version, Name="B03 · 客餐廳全套材質", Materials=[])
    else:
        key = "models"
        catalog = dict(format="homeform-model-pack-v1", id="homeform-b03",
                       version=version, name="B03 · 客餐廳全套物件", models=[])
    files = {}
    for part in parts:
        src = ("Surfaces" if part=="TV" else part+"-Surfaces") if surfaces else part
        if surfaces and part=="Sofa":
            src = "Weave"
        rev = {"TV":"1.0.1", "Dining":"1.5.0"}.get(src, "1.0.0")
        with ZipFile(inputs/f"Homeform-B03-{src}-{rev}.zip") as z:
            for entry in json.loads(z.read("catalog.json"))[key]:
                hashes = entry["Sha256"] if surfaces else {entry["file"]:entry["sha256"]}
                dining_oak = surfaces and part=="Dining" and entry["Id"]=="oak"
                if dining_oak:
                    entry.update(Id="dining-oak", Name="B03 · 淺橡木（餐廚）")
                if surfaces and part=="Dining" and entry["Id"]=="black":
                    # Identical maps, keep the living room preset for existing projects.
                    if not all(files[path]==z.read(path) and hashlib.sha256(files[path]).hexdigest()==digest
                               for path,digest in hashes.items()):
                        raise ValueError("Dining black finish has changed")
                    continue
                for path,digest in list(hashes.items()):
                    data = z.read(path)
                    if dining_oak and path in files and files[path]!=data:
                        new_path="dining-"+path
                        hashes[new_path]=hashes.pop(path)
                        for channel in ("Color","Roughness","Normal"):
                            if entry[channel]==path:
                                entry[channel]=new_path
                        path=new_path
                    if (path in files and files[path]!=data) or hashlib.sha256(data).hexdigest()!=digest:
                        raise ValueError(path)
                    files[path] = data
                if not surfaces and entry["id"]=="b03-console":
                    entry["properties"]["type"]="tvstand"
                catalog[key].append(entry)
    ids = [m["Id" if surfaces else "id"] for m in catalog[key]]
    assert len(ids)==len(set(ids))==(30 if surfaces else 36)
    target = release/f"Homeform-B03-{label}-{version}.zip"
    with ZipFile(target,"w",ZIP_STORED if surfaces else ZIP_DEFLATED) as z:
        z.writestr("catalog.json",json.dumps(catalog,ensure_ascii=False,indent=2).encode())
        for path,data in files.items():
            z.writestr(path,data)
    with ZipFile(target) as z:
        assert not z.testzip() and all(z.read(k)==v for k,v in files.items())
    Path(str(target)+".sha256").write_text(hashlib.sha256(target.read_bytes()).hexdigest()+"  "+target.name+"\n")
    print(target,len(ids),len(files))


if __name__=="__main__":
    import argparse
    import subprocess
    import sys
    import tempfile
    import shutil
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--from-release", action="store_true", help="Merge existing phase ZIPs instead of rebuilding")
    args=parser.parse_args()
    release.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(dir=release.parent, prefix="B03Build-") as tmp:
        if args.from_release:
            inputs=release
        else:
            # Keep intermediate installs and ZIP files out of the live catalog.
            root=Path(tmp)
            scripts=root/"Scripts"
            scripts.mkdir()
            for pattern in ("*b03*.py","B03Maps.cs","SofaWeave.cs","build_b03_maps.ps1","bake_sofa.ps1"):
                for f in Path(__file__).resolve().parent.glob(pattern):
                    shutil.copy2(f,scripts/f.name)
            shutil.copytree(release.parents[1]/"SourceAssets/b03-tv",root/"SourceAssets/b03-tv")
            for part in parts:
                bake="bake_sofa.ps1" if part=="Sofa" else "build_b03_maps.ps1"
                flags=[] if part in ("TV","Sofa") else ["-"+part]
                subprocess.run([shutil.which("pwsh") or "powershell.exe","-NoProfile","-File",str(scripts/bake),*flags],check=True)
                subprocess.run([sys.executable,str(scripts/f"build_b03_{part.lower()}.py")],check=True)
            inputs=root/"Saved/Release"
        combine(False,inputs)
        # A released ZIP is never rewritten: its checksum is already published.
        if (release/f"Homeform-B03-Materials-{versions['Materials']}.zip").exists():
            print("Materials",versions["Materials"],"already built, left untouched")
        else:
            combine(True,inputs)

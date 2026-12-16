"""Combine the four B03 releases into two standalone Homeform installers."""
import hashlib
import json
from pathlib import Path
from zipfile import ZipFile, ZIP_DEFLATED, ZIP_STORED

release = Path(__file__).resolve().parents[1]/"Saved/Release"
version = "1.0.0"
parts = ("TV", "Living", "Window", "Lighting")


def combine(surfaces):
    label = "Materials" if surfaces else "Models"
    if surfaces:
        key = "Materials"
        catalog = dict(Format="homeform-material-pack-v1", Id="homeform-b03-surfaces",
                       Version=version, Name="B03 · 客廳全套材質", Materials=[])
    else:
        key = "models"
        catalog = dict(format="homeform-model-pack-v1", id="homeform-b03",
                       version=version, name="B03 · 客廳全套物件", models=[])
    files = {}
    for part in parts:
        src = ("Surfaces" if part=="TV" else part+"-Surfaces") if surfaces else part
        rev = "1.0.1" if src=="TV" else version
        with ZipFile(release/f"Homeform-B03-{src}-{rev}.zip") as z:
            for entry in json.loads(z.read("catalog.json"))[key]:
                hashes = entry["Sha256"] if surfaces else {entry["file"]:entry["sha256"]}
                for path,digest in hashes.items():
                    data = z.read(path)
                    if path in files or hashlib.sha256(data).hexdigest()!=digest:
                        raise ValueError(path)
                    files[path] = data
                if not surfaces and entry["id"]=="b03-console":
                    entry["properties"]["type"]="tvstand"
                catalog[key].append(entry)
    ids = [m["Id" if surfaces else "id"] for m in catalog[key]]
    assert len(ids)==len(set(ids))==(23 if surfaces else 19)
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
    combine(False)
    combine(True)

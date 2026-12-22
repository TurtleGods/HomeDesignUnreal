"""Imports the basic finishes that travel with the application as Unreal textures.

The ZIP in SourceAssets/material-packs/starter (format homeform-material-pack-v1) is
checked against its SHA-256 list, its maps are imported to /Game/Homeform/Surfaces,
and Content/Homeform/Data/materials.json records where each one went.
Run with SceneBuilder.uproject; do not add -nullrhi.
"""
import hashlib
import json
import tempfile
import zipfile
from pathlib import Path
import unreal as u

ROOT = Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()))
SOURCE = ROOT / "SourceAssets" / "material-packs"
TARGET = ROOT / "Content" / "Homeform" / "Data" / "materials.json"
TOOLS = u.AssetToolsHelpers.get_asset_tools()


def bring_in(file, folder, kind):
    task = u.AssetImportTask()
    task.set_editor_property("filename", str(file))
    task.set_editor_property("destination_path", folder)
    task.set_editor_property("destination_name", "T_" + file.stem)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", False)
    TOOLS.import_asset_tasks([task])
    path = folder + "/T_" + file.stem
    texture = u.load_asset(path)
    assert texture, path
    if kind == "Normal":
        texture.set_editor_property("srgb", False)
        texture.set_editor_property("compression_settings", u.TextureCompressionSettings.TC_NORMALMAP)
        # The packs carry OpenGL-style normal maps; the material accounts for the direction itself.
        texture.set_editor_property("flip_green_channel", False)
    elif kind == "Roughness":
        texture.set_editor_property("srgb", False)
        texture.set_editor_property("compression_settings", u.TextureCompressionSettings.TC_MASKS)
    else:
        texture.set_editor_property("srgb", True)
    u.EditorAssetLibrary.save_loaded_asset(texture)
    return path + "." + "T_" + file.stem


materials = []
# Only the two basic finishes travel with the application. Every other material
# pack is a download of its own, so it is not imported here.
for archive in sorted((SOURCE / "starter").glob("*.zip")):
    with tempfile.TemporaryDirectory() as scratch, zipfile.ZipFile(archive) as pack:
        manifest = json.loads(pack.read("catalog.json").decode("utf-8-sig"))
        assert manifest["Format"] == "homeform-material-pack-v1", archive
        folder = "/Game/Homeform/Surfaces/%s_%s" % (manifest["Id"].replace("-", "_"), manifest["Version"].replace(".", "_"))
        for entry in manifest["Materials"]:
            record = {k: entry[k] for k in ("Name", "DefaultSize", "NormalDepth", "RoughnessScale", "MirrorRepeat", "SampleRegion")}
            record["Key"] = "%s@%s/%s" % (manifest["Id"], manifest["Version"], entry["Id"])
            record["DefaultHeight"] = entry.get("DefaultHeight", entry["DefaultSize"])
            record["Pack"] = manifest["Name"]
            for kind in ("Color", "Normal", "Roughness"):
                name = entry[kind]
                data = pack.read(name)
                assert hashlib.sha256(data).hexdigest() == entry["Sha256"][name], name
                file = Path(scratch) / name
                file.write_bytes(data)
                record[kind] = bring_in(file, folder, kind)
            materials.append(record)
TARGET.write_text(json.dumps(dict(version=1, materials=materials), ensure_ascii=False, indent=2), encoding="utf-8")
print("HOMEFORM_MATERIALS_IMPORTED %d" % len(materials))

"""Prepare original GLB packs as cooked assets, with original PBR materials.

No authoring code or Python is required by the packaged game. Re-running skips
prepared meshes. HF_MODEL_LIMIT can bound an initial conversion smoke test.
"""
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import sys
import unreal as u

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "Scripts"))
from glb_source import Glb

TOOLS = u.AssetToolsHelpers.get_asset_tools()
MESHES = u.get_editor_subsystem(u.StaticMeshEditorSubsystem)
LIB = u.MaterialEditingLibrary


def asset(path):
    return u.load_asset(path) if u.EditorAssetLibrary.does_asset_exist(path) else None


def import_texture(filename, folder, name, normal=False, masks=False):
    path = folder + "/" + name
    texture = asset(path)
    if not texture:
        task = u.AssetImportTask()
        for key, value in dict(filename=str(filename), destination_path=folder, destination_name=name, automated=True, save=True).items():
            task.set_editor_property(key, value)
        TOOLS.import_asset_tasks([task])
        texture = u.load_asset(path)
    if not texture:
        raise RuntimeError("Texture import failed: " + path)
    if normal:
        texture.set_editor_property("compression_settings", u.TextureCompressionSettings.TC_NORMALMAP)
        texture.set_editor_property("flip_green_channel", True)
    elif masks:
        texture.set_editor_property("compression_settings", u.TextureCompressionSettings.TC_MASKS)
    texture.set_editor_property("srgb", not (normal or masks))
    u.EditorAssetLibrary.save_loaded_asset(texture)
    return texture


def material(source, conversion, index, folder):
    name = "M_%d" % index
    existing = asset(folder + "/" + name)
    if existing:
        return existing
    mat = TOOLS.create_asset(name, folder, u.Material, u.MaterialFactoryNew())
    pbr = source.get("pbrMetallicRoughness", {})

    def expression(cls):
        return LIB.create_material_expression(mat, cls)

    def scalar(value, parameter=None):
        node = expression(u.MaterialExpressionScalarParameter if parameter else u.MaterialExpressionConstant)
        node.set_editor_property("default_value" if parameter else "r", value)
        if parameter:
            node.set_editor_property("parameter_name", parameter)
        return node

    def vector(values, parameter=None):
        values = list(values[:3]) + [1]
        node = expression(u.MaterialExpressionVectorParameter if parameter else u.MaterialExpressionConstant3Vector)
        node.set_editor_property("default_value" if parameter else "constant", u.LinearColor(*values))
        if parameter:
            node.set_editor_property("parameter_name", parameter)
        return node

    def times(a, b):
        node = expression(u.MaterialExpressionMultiply)
        LIB.connect_material_expressions(a, "", node, "A")
        LIB.connect_material_expressions(b, "", node, "B")
        return node

    def texture(info, kind="color"):
        image_index = conversion["textures"][info["index"]]["source"]
        tex = import_texture(conversion["images"][image_index], folder,
                             "T_%d_%s" % (image_index, kind), normal=kind == "normal", masks=kind == "masks")
        node = expression(u.MaterialExpressionTextureSample)
        node.set_editor_property("texture", tex)
        node.set_editor_property("sampler_type", {"color": u.MaterialSamplerType.SAMPLERTYPE_COLOR,
                                  "normal": u.MaterialSamplerType.SAMPLERTYPE_NORMAL,
                                  "masks": u.MaterialSamplerType.SAMPLERTYPE_MASKS}[kind])
        return node

    def channel(node, letter):
        mask = expression(u.MaterialExpressionComponentMask)
        for component in "rgba":
            mask.set_editor_property(component, component == "r")
        if not LIB.connect_material_expressions(node, letter.upper(), mask, "Input"):
            raise RuntimeError("Texture channel connection failed: " + letter)
        return mask

    tint = vector(pbr.get("baseColorFactor", [1, 1, 1, 1]), "Tint")
    color_sample = texture(pbr["baseColorTexture"]) if "baseColorTexture" in pbr else None
    color = times(tint, color_sample) if color_sample else tint
    LIB.connect_material_property(color, "", u.MaterialProperty.MP_BASE_COLOR)
    masks = texture(pbr["metallicRoughnessTexture"], "masks") if "metallicRoughnessTexture" in pbr else None
    for name, default, component, prop in [("roughnessFactor", 1, "g", u.MaterialProperty.MP_ROUGHNESS),
                                           ("metallicFactor", 1, "b", u.MaterialProperty.MP_METALLIC)]:
        value = scalar(pbr.get(name, default))
        if masks:
            value = times(value, channel(masks, component))
        LIB.connect_material_property(value, "", prop)
    if "normalTexture" in source:
        LIB.connect_material_property(texture(source["normalTexture"], "normal"), "", u.MaterialProperty.MP_NORMAL)
    emission = vector(source.get("emissiveFactor", [0, 0, 0]))
    if "emissiveTexture" in source:
        emission = times(emission, texture(source["emissiveTexture"]))
    emission = times(emission, scalar(source.get("extensions", {}).get("KHR_materials_emissive_strength", {}).get("emissiveStrength", 1)))
    LIB.connect_material_property(times(emission, scalar(1, "LightOn")), "", u.MaterialProperty.MP_EMISSIVE_COLOR)
    mat.set_editor_property("two_sided", source.get("doubleSided", False))
    alpha = source.get("alphaMode", "OPAQUE")
    if alpha in ("MASK", "BLEND"):
        mat.set_editor_property("blend_mode", u.BlendMode.BLEND_MASKED if alpha == "MASK" else u.BlendMode.BLEND_TRANSLUCENT)
        opacity = scalar(pbr.get("baseColorFactor", [1, 1, 1, 1])[3])
        if color_sample:
            opacity = times(opacity, channel(color_sample, "a"))
        LIB.connect_material_property(opacity, "", u.MaterialProperty.MP_OPACITY_MASK if alpha == "MASK" else u.MaterialProperty.MP_OPACITY)
        if alpha == "MASK":
            mat.set_editor_property("opacity_mask_clip_value", source.get("alphaCutoff", .5))
    LIB.layout_material_expressions(mat)
    LIB.recompile_material(mat)
    u.EditorAssetLibrary.save_loaded_asset(mat)
    return mat


def prepare(model, catalog, folder):
    path = catalog.parent / model["file"]
    if hashlib.sha256(path.read_bytes()).hexdigest() != model["sha256"]:
        raise ValueError("Source model hash mismatch: " + str(path))
    name = "SM_" + re.sub(r"[^A-Za-z0-9_]", "_", model["id"])
    mesh = asset(folder + "/" + name)
    if mesh:
        stamp = u.EditorAssetLibrary.get_metadata_tag(mesh, "HomeformSourceHash")
        version = u.EditorAssetLibrary.get_metadata_tag(mesh, "HomeformPipelineVersion")
        if stamp and (stamp != model["sha256"] or version != "1"):
            return prepare(model, catalog, folder + "/r_" + model["sha256"][:12] + "_p1")
        # A mesh whose stamp cannot be read is taken as current and left untouched: stamping and saving it here
        # rewrote every prepared model on each run.
        return mesh
    conversion = Glb(path).export(ROOT / "Saved" / "ModelSources" / model["id"], model["dimensions_m"])
    materials = [material(data, conversion, index, folder) for index, data in enumerate(conversion["materials"])]
    options = u.FbxImportUI()
    for key, value in dict(import_mesh=True, import_as_skeletal=False, import_materials=False, import_textures=False,
                           mesh_type_to_import=u.FBXImportType.FBXIT_STATIC_MESH).items():
        options.set_editor_property(key, value)
    static = options.get_editor_property("static_mesh_import_data")
    for key, value in dict(convert_scene=False, convert_scene_unit=False, combine_meshes=True,
                           auto_generate_collision=False, generate_lightmap_u_vs=False,
                           normal_import_method=u.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS).items():
        static.set_editor_property(key, value)
    task = u.AssetImportTask()
    for key, value in dict(filename=conversion["obj"], destination_path=folder, destination_name=name,
                           automated=True, save=True, factory=u.FbxFactory(), options=options).items():
        task.set_editor_property(key, value)
    TOOLS.import_asset_tasks([task])
    mesh = u.load_asset(folder + "/" + name)
    if not mesh:
        raise RuntimeError("Mesh import failed: " + model["id"])
    for index, slot in enumerate(mesh.get_editor_property("static_materials")):
        match = re.search(r"mat_(\d+)", str(slot.get_editor_property("imported_material_slot_name")))
        material_index = int(match.group(1)) if match else index
        mesh.set_material(index, materials[min(material_index, len(materials)-1)])
    settings = MESHES.get_lod_build_settings(mesh, 0)
    settings.set_editor_property("distance_field_resolution_scale", 1.0)
    MESHES.set_lod_build_settings(mesh, 0, settings)
    mesh.get_editor_property("body_setup").set_editor_property("collision_trace_flag", u.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
    u.EditorAssetLibrary.set_metadata_tag(mesh, "HomeformSourceHash", model["sha256"])
    u.EditorAssetLibrary.set_metadata_tag(mesh, "HomeformPipelineVersion", "1")
    u.EditorAssetLibrary.save_loaded_asset(mesh)
    bounds = mesh.get_bounding_box()
    size = bounds.max - bounds.min
    expected = [model["dimensions_m"][i]*100 for i in (0, 2, 1)]
    assert all(abs(a-b) < .5 for a, b in zip((size.x, size.y, size.z), expected)), (model["id"], size, expected)
    return mesh


def build():
    entries = []
    source = ROOT / "SourceAssets" / "model-packs"
    pack = os.environ.get("HF_BUILD_PACK")
    if pack:
        if not re.fullmatch(r"[a-z0-9-]+", pack):
            raise ValueError("Invalid pack folder")
        catalogs = [source / pack / "catalog.json"]
        limit = None
    else:
        catalogs = sorted(source.glob("*/catalog.json"), key=lambda path: (path.parent.name != "lounge", str(path)))
        limit = int(os.environ.get("HF_MODEL_LIMIT", "10000"))
    for catalog in catalogs:
        manifest = json.loads(catalog.read_text(encoding="utf-8-sig"))
        for model in manifest["models"]:
            if limit is not None and len(entries) >= limit:
                break
            key = manifest["id"] + "/" + model["id"]
            folder = "/Game/Homeform/Models/" + re.sub(r"[^A-Za-z0-9_]", "_", key)
            mesh = prepare(model, catalog, folder)
            entries.append(dict(id=key, name=model["name"], dimensions_m=model["dimensions_m"],
                                properties=model.get("properties", {}), mesh=mesh.get_path_name(),
                                source=model["file"], pack=manifest["id"], version=manifest["version"],
                                sha1=hashlib.sha1((catalog.parent / model["file"]).read_bytes()).hexdigest()))
            u.log("HOMEFORM_MODEL_READY %d %s" % (len(entries), key))
    if pack:
        # A partial import must never replace the editor's full lookup table.
        output = ROOT / "Saved" / "PackBuild" / pack / "prepared.json"
        output.parent.mkdir(parents=True, exist_ok=True)
        output.write_text(json.dumps(dict(version=1, models=entries), ensure_ascii=False, indent=2), encoding="utf-8")
        u.log("HOMEFORM_PACK_READY %s %d models" % (pack, len(entries)))
        return
    data = ROOT / "Content" / "Homeform" / "Data"
    data.mkdir(parents=True, exist_ok=True)
    (data / "catalog.json").write_text(json.dumps(dict(version=1, models=entries), ensure_ascii=False, indent=2), encoding="utf-8", newline="\n")
    # Scripts/prepare_runtime.py writes the runtime copy of the sample project; only fill it in when missing.
    if not (data / "B9.homeform.json").exists():
        shutil.copy2(ROOT / "SourceAssets" / "Projects" / "B9.homeform.json", data / "B9.homeform.json")
    u.log("HOMEFORM_CATALOG_OK %d models" % len(entries))


if __name__ == "__main__":
    build()

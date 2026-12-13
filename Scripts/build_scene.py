"""Generate real, saved static-mesh geometry for Lumen software tracing.

Run with UnrealEditor-Cmd -ExecutePythonScript. Does not modify the Godot scene.
All source dimensions are metres; Unreal geometry uses centimetres, Z up.
"""
import json
import math
from pathlib import Path


PROJECT = Path(__file__).resolve().parents[1]
SOURCE = PROJECT / "SourceAssets" / "Projects" / "B9.homeform.json"
MAP = "/Game/B09/Maps/B09F14"


def architecture(data):
    """Yield labelled oriented boxes; openings remain genuine empty space."""
    boxes = []

    def box(label, x, y, z, w, d, h, yaw=0, material="Wall"):
        if min(w, d, h) <= .001:
            return
        boxes.append(dict(label=label, position=[x * 100, y * 100, z * 100],
                          size=[w * 100, d * 100, h * 100], yaw=yaw, material=material, source_id=item["Id"]))

    for item in data["Items"]:
        kind = item["Kind"]
        x, y = item["X"], item["Z"]
        w, d, h = item["Width"], item["Depth"], item["Height"]
        base = item.get("Y", 0)
        yaw = -math.degrees(item.get("Rotation", 0))
        label = item["Name"]

        def part(suffix, offset, bottom, width, height, depth=d, material="Wall"):
            angle = math.radians(yaw)
            box(label + suffix, x + math.cos(angle) * offset, y + math.sin(angle) * offset,
                bottom + height / 2, width, depth, height, yaw, material)

        if kind == "floorzone":
            # Place floor top at source elevation. Ceiling overlaps walls vertically.
            box(label, x, y, base - .06, w, d, .12, yaw, "Outdoor" if item.get("IsOutdoor") else "Floor")
            if not item.get("IsOutdoor"):
                box(label + " ceiling", x, y, data["Room"]["Height"] + .10, w + .04, d + .04, .20, yaw, "Ceiling")
        elif kind in ("wall", "column"):
            part("", 0, base, w, h)
        elif kind in ("doorway", "windowwall", "slidingdoor"):
            opening = min(w, item.get("OpeningWidth", .9))
            sill = item.get("SillHeight", 0) if kind == "windowwall" else 0
            top = min(h, sill + item.get("OpeningHeight", 2.3))
            side = (w - opening) / 2
            part(" jamb L", -(w + opening) / 4, base, side, h)
            part(" jamb R", (w + opening) / 4, base, side, h)
            part(" sill", 0, base, opening, sill)
            part(" lintel", 0, base + top, opening, h - top)
            if kind in ("windowwall", "slidingdoor"):
                # Opaque perimeter only: no fake transparent/shadowing plane in the opening.
                frame = .025
                part(" frame bottom", 0, base + sill, opening, frame, .045, "Frame")
                part(" frame top", 0, base + top - frame, opening, frame, .045, "Frame")
                for sign in (-1, 1):
                    part(" frame " + str(sign), sign * (opening - frame) / 2,
                         base + sill, frame, top - sill, .045, "Frame")
        elif kind == "cabinet":
            part("", 0, base, w, h, material="Cabinet")
    return boxes


def build():
    import unreal as u
    data = json.loads(SOURCE.read_text(encoding="utf-8-sig"))
    boxes = architecture(data)
    assets = u.AssetToolsHelpers.get_asset_tools()
    editor = u.get_editor_subsystem(u.EditorActorSubsystem)
    levels = u.get_editor_subsystem(u.LevelEditorSubsystem)
    u.EditorAssetLibrary.make_directory("/Game/B09/Maps")
    if u.EditorAssetLibrary.does_asset_exist(MAP):
        if not levels.load_level(MAP):
            raise RuntimeError("Could not load generated B09F14 map")
        # Only replace the generated actors in the project's B09 folder.
        for actor in editor.get_all_level_actors():
            if str(actor.get_folder_path()).startswith("B09"):
                editor.destroy_actor(actor)
    elif not levels.new_level(MAP):
        raise RuntimeError("Could not create B09F14 map")

    def material(name, color, roughness, glow=0):
        path = "/Game/B09/Materials/" + name
        existing = u.load_asset(path)
        if existing:
            return existing
        mat = assets.create_asset(name, "/Game/B09/Materials", u.Material, u.MaterialFactoryNew())
        lib = u.MaterialEditingLibrary
        tint = lib.create_material_expression(mat, u.MaterialExpressionVectorParameter, -400, 0)
        tint.set_editor_property("parameter_name", "Tint")
        tint.set_editor_property("default_value", u.LinearColor(*color))
        lib.connect_material_property(tint, "", u.MaterialProperty.MP_BASE_COLOR)
        rough = lib.create_material_expression(mat, u.MaterialExpressionConstant, -400, 160)
        rough.set_editor_property("r", roughness)
        lib.connect_material_property(rough, "", u.MaterialProperty.MP_ROUGHNESS)
        emission = lib.create_material_expression(mat, u.MaterialExpressionScalarParameter, -400, 320)
        emission.set_editor_property("parameter_name", "Glow")
        emission.set_editor_property("default_value", glow)
        multiply = lib.create_material_expression(mat, u.MaterialExpressionMultiply, -100, 240)
        lib.connect_material_expressions(tint, "", multiply, "A")
        lib.connect_material_expressions(emission, "", multiply, "B")
        lib.connect_material_property(multiply, "", u.MaterialProperty.MP_EMISSIVE_COLOR)
        lib.recompile_material(mat)
        u.EditorAssetLibrary.save_loaded_asset(mat)
        return mat

    # Linear values corresponding to the original warm wall / taupe floor palette.
    palette = {
        "Wall": ((.68, .64, .58, 1), .84),
        "Ceiling": ((.855, .823, .776, 1), .9),
        "Floor": ((.402, .347, .292, 1), .52),
        "Outdoor": ((.287, .337, .305, 1), .9),
        "Frame": ((.045, .052, .050, 1), .34),
        "Cabinet": ((.665, .631, .552, 1), .58),
        "LED": ((1, .69, .38, 1), .65),
    }
    mats = {k: material("M_" + k, c, r, 2 if k == "LED" else 0) for k, (c, r) in palette.items()}
    # Bake dimensions into each mesh rather than nonuniformly scaling a shared
    # cube: Lumen software distance fields do not support nonuniform scaling.
    mesh_subsystem = u.get_editor_subsystem(u.StaticMeshEditorSubsystem)
    mesh_cache = {}

    def sized_mesh(size):
        key = tuple(round(s, 3) for s in size)
        if key in mesh_cache:
            return mesh_cache[key]
        name = "SM_B09Block_" + "_".join(str(round(s * 1000)) for s in key)
        path = "/Game/B09/Geometry/" + name
        if not u.EditorAssetLibrary.does_asset_exist(path):
            # Import explicit source geometry: duplicated engine primitives can
            # keep their original imported bounds after a build-scale change.
            generated = PROJECT / "Saved" / "GeneratedGeometry"
            generated.mkdir(parents=True, exist_ok=True)
            filename = generated / (name + ".obj")
            x, y, z = (s / 2 for s in key)
            vertices = [(-x, -y, -z), (x, -y, -z), (x, y, -z), (-x, y, -z),
                        (-x, -y, z), (x, -y, z), (x, y, z), (-x, y, z)]
            faces = [(1, 4, 3, 2), (5, 6, 7, 8), (1, 2, 6, 5),
                     (2, 3, 7, 6), (3, 4, 8, 7), (4, 1, 5, 8)]
            lines = ["o " + name] + ["v %.6f %.6f %.6f" % v for v in vertices]
            lines += ["vt 0 0", "vt 1 0", "vt 1 1", "vt 0 1", "s off"]
            lines += ["f " + " ".join("%d/%d" % (v, i + 1) for i, v in enumerate(face)) for face in faces]
            filename.write_text("\n".join(lines) + "\n", encoding="ascii")
            options = u.FbxImportUI()
            options.set_editor_property("import_mesh", True)
            options.set_editor_property("import_as_skeletal", False)
            options.set_editor_property("mesh_type_to_import", u.FBXImportType.FBXIT_STATIC_MESH)
            options.set_editor_property("import_materials", False)
            options.set_editor_property("import_textures", False)
            mesh_options = options.get_editor_property("static_mesh_import_data")
            mesh_options.set_editor_property("convert_scene", False)
            mesh_options.set_editor_property("convert_scene_unit", False)
            mesh_options.set_editor_property("auto_generate_collision", True)
            mesh_options.set_editor_property("generate_lightmap_u_vs", False)
            task = u.AssetImportTask()
            task.set_editor_property("filename", str(filename))
            task.set_editor_property("destination_path", "/Game/B09/Geometry")
            task.set_editor_property("destination_name", name)
            task.set_editor_property("automated", True)
            task.set_editor_property("save", True)
            task.set_editor_property("factory", u.FbxFactory())
            task.set_editor_property("options", options)
            assets.import_asset_tasks([task])
            mesh = u.load_asset(path)
            if not mesh:
                raise RuntimeError("Static mesh import failed: " + name)
            settings = mesh_subsystem.get_lod_build_settings(mesh, 0)
            settings.set_editor_property("distance_field_resolution_scale", 4.0)
            mesh_subsystem.set_lod_build_settings(mesh, 0, settings)
            mesh_subsystem.remove_collisions(mesh)
            mesh_subsystem.add_simple_collisions(mesh, u.ScriptCollisionShapeType.BOX)
            u.EditorAssetLibrary.save_loaded_asset(mesh)
        else:
            mesh = u.load_asset(path)
        mesh_cache[key] = mesh
        return mesh

    def spawn(cls, label, pos, rot=(0, 0, 0), folder="B09"):
        actor = editor.spawn_actor_from_class(cls, u.Vector(*pos), u.Rotator(pitch=rot[0], yaw=rot[1], roll=rot[2]))
        if not actor:
            raise RuntimeError("Spawn failed: " + label)
        actor.set_actor_label(label)
        actor.set_folder_path(folder)
        return actor

    def block(label, pos, size, mat, yaw=0, tag=None, folder="B09/Architecture"):
        actor = spawn(u.StaticMeshActor, label, pos, (0, yaw, 0), folder)
        component = actor.static_mesh_component
        component.set_static_mesh(sized_mesh(size))
        component.set_material(0, mats[mat])
        component.set_mobility(u.ComponentMobility.STATIC)
        component.set_collision_profile_name("BlockAll")
        actor.set_actor_scale3d(u.Vector(1, 1, 1))
        if tag:
            actor.set_editor_property("tags", [tag])
        return actor

    for b in boxes:
        block(b["label"], b["position"], b["size"], b["material"], b["yaw"], tag="HomeformArchitecture")

    # Four inward-set troughs in the living/dining room. Sources sit above opaque
    # shelves, face upward, and are hidden from the occupied room below.
    fixtures = [
        ("West", (-337, 300), (14, 218), 0),
        ("East", (24, 300), (14, 218), 0),
        ("North", (-156.5, 181), (361, 14), 90),
        ("South", (-156.5, 419), (361, 14), 90),
    ]
    for name, (x, y), (w, d), yaw in fixtures:
        block("Cove shelf " + name, (x, y, 300), (w, d, 8), "Ceiling", folder="B09/Cove")
        # Low perimeter lips conceal the upward-facing source without closing its top.
        if w > d:
            for sign in (-1, 1):
                block("Cove lip " + name + str(sign), (x, y + sign * (d / 2 - 1), 307), (w, 2, 8), "Ceiling", folder="B09/Cove")
        else:
            for sign in (-1, 1):
                block("Cove lip " + name + str(sign), (x + sign * (w / 2 - 1), y, 307), (2, d, 8), "Ceiling", folder="B09/Cove")
        block("LED " + name, (x, y, 304.25), (max(2, w - 4), max(2, d - 4), .5), "LED", tag="LED", folder="B09/Cove")
        light = spawn(u.RectLight, "Uplight " + name, (x, y, 306), (90, yaw, 0), "B09/Lighting")
        light.set_editor_property("tags", ["Cove"])
        component = light.get_component_by_class(u.RectLightComponent)
        component.set_mobility(u.ComponentMobility.MOVABLE)
        component.set_editor_property("intensity_units", u.LightUnits.LUMENS)
        component.set_intensity(1200)
        component.set_source_width(max(w, d) - 4)
        component.set_source_height(6)
        component.set_attenuation_radius(650)
        component.set_use_temperature(True)
        component.set_temperature(3000)
        component.set_cast_shadows(True)

    direct = spawn(u.RectLight, "Direct comparison light", (-156, 300, 325), (-90, 0, 0), "B09/Lighting")
    direct.set_editor_property("tags", ["Direct"])
    component = direct.get_component_by_class(u.RectLightComponent)
    component.set_mobility(u.ComponentMobility.MOVABLE)
    component.set_editor_property("intensity_units", u.LightUnits.LUMENS)
    component.set_intensity(0)
    component.set_source_width(60)
    component.set_source_height(60)
    component.set_attenuation_radius(800)

    sun = spawn(u.DirectionalLight, "Daylight (N)", (0, 0, 700), (-38, 25, 0), "B09/Lighting")
    sun.set_editor_property("tags", ["Day"])
    sun_light = sun.get_component_by_class(u.DirectionalLightComponent)
    sun_light.set_mobility(u.ComponentMobility.MOVABLE)
    sun_light.set_editor_property("atmosphere_sun_light", True)
    sun_light.set_intensity(0)
    sky = spawn(u.SkyLight, "Day sky", (0, 0, 500), folder="B09/Lighting")
    sky_light = sky.get_component_by_class(u.SkyLightComponent)
    sky_light.set_mobility(u.ComponentMobility.MOVABLE)
    sky_light.set_editor_property("real_time_capture", True)
    sky_light.set_intensity(0)
    spawn(u.SkyAtmosphere, "Atmosphere", (0, 0, 0), folder="B09/Lighting")

    volume = spawn(u.PostProcessVolume, "Fixed exposure / Lumen quality", (0, 0, 0), folder="B09/Lighting")
    volume.set_editor_property("unbound", True)
    post = volume.get_editor_property("settings")
    for name, value in {
        "auto_exposure_method": u.AutoExposureMethod.AEM_MANUAL,
        "auto_exposure_bias": -1.0,
        "auto_exposure_apply_physical_camera_exposure": False,
        "lumen_scene_lighting_quality": 2.0,
        "lumen_final_gather_quality": 2.0,
        "motion_blur_amount": 0.0,
        "white_temp": 4500.0,
    }.items():
        post.set_editor_property("override_" + name, True)
        post.set_editor_property(name, value)
    volume.set_editor_property("settings", post)
    spawn(u.PlayerStart, "Living room start", (-100, 390, 90), (0, -125, 0), "B09/Gameplay")
    u.EditorLevelLibrary.set_level_viewport_camera_info(u.Vector(-100, 390, 165), u.Rotator(pitch=5, yaw=-125, roll=0))
    # Check the actual Unreal transforms and baked mesh bounds, not just JSON.
    actors = editor.get_all_level_actors()
    by_label = {actor.get_actor_label(): actor for actor in actors}
    for b in boxes:
        actor = by_label[b["label"]]
        origin, extent = actor.get_actor_bounds(False)
        angle = math.radians(b["yaw"])
        w, d, h = b["size"]
        expected = [abs(math.cos(angle)) * w / 2 + abs(math.sin(angle)) * d / 2,
                    abs(math.sin(angle)) * w / 2 + abs(math.cos(angle)) * d / 2, h / 2]
        assert all(abs(a - v) < .2 for a, v in zip((origin.x, origin.y, origin.z), b["position"])), b["label"]
        assert all(abs(a - v) < .2 for a, v in zip((extent.x, extent.y, extent.z), expected)), (b["label"], extent, expected)
    cove_lights = [actor for actor in actors if actor.actor_has_tag("Cove")]
    assert len(cove_lights) == 4
    assert all(actor.get_actor_forward_vector().z > .999 for actor in cove_lights), "Cove lights must face the ceiling"
    u.log("B09_SCENE_VALIDATE_OK: actual mesh bounds, transforms, 4 upward sources")
    if not levels.save_current_level():
        raise RuntimeError("Map save failed")
    u.EditorAssetLibrary.save_directory("/Game/B09", only_if_is_dirty=False, recursive=True)
    manifest = dict(source=str(SOURCE.name), geometry_count=len(boxes), cove_count=len(fixtures),
                    map=MAP, room_height_cm=data["Room"]["Height"] * 100,
                    coordinate_mapping="UE(X,Y,Z)=Godot(X,Z,Y)*100", boxes=boxes)
    (PROJECT / "Saved").mkdir(exist_ok=True)
    (PROJECT / "Saved" / "scene-manifest.json").write_text(json.dumps(manifest, ensure_ascii=False, indent=2), encoding="utf-8")
    u.log("B09_SCENE_BUILD_OK: %d architectural blocks, %d cove lights" % (len(boxes), len(fixtures)))


if __name__ == "__main__":
    build()

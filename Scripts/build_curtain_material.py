"""Build the adjustable sheer using a standalone runtime texture."""
import unreal as u

lib = u.MaterialEditingLibrary
folder = "/Game/Homeform/Materials"
name = "M_CurtainVoile"
shared = folder + "/T_CurtainVoile"
texture = u.load_asset(shared)
assert texture
mat = u.load_asset(folder + "/" + name) if u.EditorAssetLibrary.does_asset_exist(folder + "/" + name) else None
if mat:
    lib.delete_all_material_expressions(mat)
else:
    mat = u.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, u.Material, u.MaterialFactoryNew())
mat.set_editor_property("blend_mode", u.BlendMode.BLEND_TRANSLUCENT)
mat.set_editor_property("two_sided", True)
weave = lib.create_material_expression(mat, u.MaterialExpressionTextureSample)
weave.set_editor_property("texture", texture)
assert lib.connect_material_property(weave, "RGB", u.MaterialProperty.MP_BASE_COLOR)
rough = lib.create_material_expression(mat, u.MaterialExpressionConstant)
rough.set_editor_property("r", .95)
assert lib.connect_material_property(rough, "", u.MaterialProperty.MP_ROUGHNESS)
alpha = lib.create_material_expression(mat, u.MaterialExpressionScalarParameter)
alpha.set_editor_property("parameter_name", "Opacity")
alpha.set_editor_property("default_value", .81)
assert lib.connect_material_property(alpha, "", u.MaterialProperty.MP_OPACITY)
lib.layout_material_expressions(mat)
assert u.EditorAssetLibrary.save_loaded_asset(mat, False)
u.log("HOMEFORM_VOILE_READY " + texture.get_path_name())

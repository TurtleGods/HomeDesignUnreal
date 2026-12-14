"""Materials used by geometry that is created while the game runs.

M_PackModel  lit surface for models loaded from installed packs and for
             built-in furniture: Tint x BaseTexture, Roughness, Metallic,
             Emissive x LightOn.
M_Flat       unlit workspace colour (ground, grid, backdrop): Tint x Glow.
M_Preview    see-through placement preview: Tint x Glow at Opacity.
"""
import unreal as u

FOLDER = "/Game/Homeform/Materials"
TOOLS = u.AssetToolsHelpers.get_asset_tools()
LIB = u.MaterialEditingLibrary


def create(name):
    path = FOLDER + "/" + name
    if u.EditorAssetLibrary.does_asset_exist(path):
        u.EditorAssetLibrary.delete_asset(path)
    return TOOLS.create_asset(name, FOLDER, u.Material, u.MaterialFactoryNew())


def scalar(mat, name, value):
    node = LIB.create_material_expression(mat, u.MaterialExpressionScalarParameter)
    node.set_editor_property("parameter_name", name)
    node.set_editor_property("default_value", value)
    return node


def vector(mat, name, value):
    node = LIB.create_material_expression(mat, u.MaterialExpressionVectorParameter)
    node.set_editor_property("parameter_name", name)
    node.set_editor_property("default_value", u.LinearColor(*value))
    return node


def times(mat, a, b, a_pin=""):
    node = LIB.create_material_expression(mat, u.MaterialExpressionMultiply)
    assert LIB.connect_material_expressions(a, a_pin, node, "A")
    assert LIB.connect_material_expressions(b, "", node, "B")
    return node


def finish(mat):
    LIB.layout_material_expressions(mat)
    LIB.recompile_material(mat)
    u.EditorAssetLibrary.save_loaded_asset(mat)


def pack_model():
    mat = create("M_PackModel")
    texture = LIB.create_material_expression(mat, u.MaterialExpressionTextureSampleParameter2D)
    texture.set_editor_property("parameter_name", "BaseTexture")
    texture.set_editor_property("texture", u.load_asset("/Engine/EngineResources/WhiteSquareTexture"))
    color = times(mat, texture, vector(mat, "Tint", (1, 1, 1, 1)), "RGB")
    assert LIB.connect_material_property(color, "", u.MaterialProperty.MP_BASE_COLOR)
    assert LIB.connect_material_property(scalar(mat, "Roughness", .8), "", u.MaterialProperty.MP_ROUGHNESS)
    assert LIB.connect_material_property(scalar(mat, "Metallic", 0), "", u.MaterialProperty.MP_METALLIC)
    glow = times(mat, vector(mat, "Emissive", (0, 0, 0, 1)), scalar(mat, "LightOn", 1))
    assert LIB.connect_material_property(glow, "", u.MaterialProperty.MP_EMISSIVE_COLOR)
    mat.set_editor_property("two_sided", True)
    finish(mat)


def flat(name, translucent):
    mat = create(name)
    mat.set_editor_property("shading_model", u.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)
    color = times(mat, vector(mat, "Tint", (1, 1, 1, 1)), scalar(mat, "Glow", 1))
    assert LIB.connect_material_property(color, "", u.MaterialProperty.MP_EMISSIVE_COLOR)
    if translucent:
        mat.set_editor_property("blend_mode", u.BlendMode.BLEND_TRANSLUCENT)
        assert LIB.connect_material_property(scalar(mat, "Opacity", .42), "", u.MaterialProperty.MP_OPACITY)
    finish(mat)


pack_model()
flat("M_Flat", False)
flat("M_Preview", True)
print("HOMEFORM_RUNTIME_MATERIALS_READY")

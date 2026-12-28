"""Materials used by geometry that is created while the game runs.

M_PackModel  lit surface for models loaded from installed packs and for
             built-in furniture: Tint x BaseTexture, NormalMap, Roughness and
             Metallic x SurfaceMap (green, blue), Emissive x LightOn.
M_PackGlass  the same, see-through at Opacity, for glTF alphaMode BLEND.
M_Flat       unlit workspace colour (ground, grid, backdrop): Tint x Glow.
M_Preview    see-through placement preview: Tint x Glow at Opacity.
M_Glass      clear glass for sliding door panels.
M_Surface    floors, walls and other structure: Tint x ColorMap with normal and
             roughness maps laid out in real centimetres, so resizing a wall
             never stretches its texture. Plain colours leave the maps unset.
"""
import unreal as u

FOLDER = "/Game/Homeform/Materials"
TOOLS = u.AssetToolsHelpers.get_asset_tools()
LIB = u.MaterialEditingLibrary


def create(name):
    path = FOLDER + "/" + name
    if u.EditorAssetLibrary.does_asset_exist(path):
        # Rebuilt in place: Windows may still hold the file of an asset that was only just loaded.
        mat = u.load_asset(path)
        LIB.delete_all_material_expressions(mat)
        return mat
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
    if "-nullrhi" not in u.SystemLibrary.get_command_line().lower():
        LIB.recompile_material(mat)
    u.EditorAssetLibrary.save_loaded_asset(mat)


def map_parameter(mat, name, default="/Engine/EngineResources/WhiteSquareTexture", kind=u.MaterialSamplerType.SAMPLERTYPE_COLOR):
    node = LIB.create_material_expression(mat, u.MaterialExpressionTextureSampleParameter2D)
    node.set_editor_property("parameter_name", name)
    node.set_editor_property("texture", u.load_asset(default))
    node.set_editor_property("sampler_type", kind)
    return node


def pack_model(name="M_PackModel", glass=False):
    mat = create(name)
    if glass:
        mat.set_editor_property("blend_mode", u.BlendMode.BLEND_TRANSLUCENT)
        # Highlights on glass need the lighting of a surface, not of a volume.
        mat.set_editor_property("translucency_lighting_mode", u.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
    texture = map_parameter(mat, "BaseTexture")
    color = times(mat, texture, vector(mat, "Tint", (1, 1, 1, 1)), "RGB")
    assert LIB.connect_material_property(color, "", u.MaterialProperty.MP_BASE_COLOR)
    # A white map leaves the plain values, a flat map the plain surface.
    masks = map_parameter(mat, "SurfaceMap")
    assert LIB.connect_material_property(times(mat, masks, scalar(mat, "Roughness", .8), "G"), "", u.MaterialProperty.MP_ROUGHNESS)
    assert LIB.connect_material_property(times(mat, masks, scalar(mat, "Metallic", 0), "B"), "", u.MaterialProperty.MP_METALLIC)
    bump = map_parameter(mat, "NormalMap", "/Engine/EngineMaterials/FlatNormal", u.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    assert LIB.connect_material_property(bump, "RGB", u.MaterialProperty.MP_NORMAL)
    if glass:
        assert LIB.connect_material_property(times(mat, texture, scalar(mat, "Opacity", .25), "A"), "", u.MaterialProperty.MP_OPACITY)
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


def custom(mat, code, output, names):
    node = LIB.create_material_expression(mat, u.MaterialExpressionCustom)
    node.set_editor_property("code", code)
    node.set_editor_property("output_type", output)
    inputs = []
    for name in names:
        entry = u.CustomInput()
        entry.set_editor_property("input_name", name)
        inputs.append(entry)
    node.set_editor_property("inputs", inputs)
    return node


def link(source, pin, target, name):
    assert LIB.connect_material_expressions(source, pin, target, name), name


def sample(mat, name, default, kind, uv):
    node = LIB.create_material_expression(mat, u.MaterialExpressionTextureSampleParameter2D)
    node.set_editor_property("parameter_name", name)
    node.set_editor_property("texture", u.load_asset(default))
    node.set_editor_property("sampler_type", kind)
    link(uv, "", node, "UVs")
    return node


# Every part is the engine cube stretched to BoxSize (cm) and centred at Offset (cm)
# inside its item. Texture coordinates come from those real distances:
# Layout = repeat width, repeat length (cm), rotation (radians), mirror repeat (0/1).
UV_CODE = """float3 p = LocalPos * BoxSize.xyz / 100.0 + Offset.xyz;
float3 n = abs(normalize(LocalNormal));
float2 uv = n.z > .5 ? p.xy : (n.x > .5 ? float2(p.y, -p.z) : float2(p.x, -p.z));
float s = sin(Layout.z), c = cos(Layout.z);
uv = float2(uv.x * c + uv.y * s, uv.y * c - uv.x * s) / max(Layout.xy, 1.0);
float2 dir = 1.0;
if (Layout.w > .5)
{
    float2 phase = uv - 2.0 * floor(uv / 2.0);
    dir = lerp(1.0, -1.0, step(1.0, phase));
    uv = Region.xy + (1.0 - abs(phase - 1.0)) * Region.zw;
}
return float4(uv, dir);"""

# Bends the face normal by the map along the same axes the coordinates use. The result
# is divided by the stretch twice so that the engine's local-to-world step leaves a true normal.
NORMAL_CODE = """float3 face = normalize(LocalNormal);
float3 n = abs(face);
float3 U = n.x > .5 ? float3(0, 1, 0) : float3(1, 0, 0);
float3 V = n.z > .5 ? float3(0, 1, 0) : float3(0, 0, -1);
float s = sin(Layout.z), c = cos(Layout.z);
float3 U2 = c * U + s * V, V2 = c * V - s * U;
float3 bent = face + Depth * (Map.x * Dir.x * U2 - Map.y * Dir.y * V2);
float3 scale = max(BoxSize.xyz / 100.0, .0001);
return bent / (scale * scale);"""


def surface():
    mat = create("M_Surface")
    mat.set_editor_property("tangent_space_normal", False)
    position = LIB.create_material_expression(mat, u.MaterialExpressionTransformPosition)
    position.set_editor_property("transform_source_type", u.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_WORLD)
    position.set_editor_property("transform_type", u.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_LOCAL)
    link(LIB.create_material_expression(mat, u.MaterialExpressionWorldPosition), "", position, "")
    normal = LIB.create_material_expression(mat, u.MaterialExpressionTransform)
    normal.set_editor_property("transform_source_type", u.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_WORLD)
    normal.set_editor_property("transform_type", u.MaterialVectorCoordTransform.TRANSFORM_LOCAL)
    link(LIB.create_material_expression(mat, u.MaterialExpressionVertexNormalWS), "", normal, "")
    box = vector(mat, "BoxSize", (100, 100, 100, 0))
    offset = vector(mat, "Offset", (0, 0, 0, 0))
    layout = vector(mat, "Layout", (100, 100, 0, 0))
    region = vector(mat, "Region", (0, 0, 1, 1))
    layout4 = LIB.create_material_expression(mat, u.MaterialExpressionAppendVector)
    link(layout, "", layout4, "A"); link(layout, "A", layout4, "B")
    region4 = LIB.create_material_expression(mat, u.MaterialExpressionAppendVector)
    link(region, "", region4, "A"); link(region, "A", region4, "B")
    coords = custom(mat, UV_CODE, u.CustomMaterialOutputType.CMOT_FLOAT4, ["LocalPos", "LocalNormal", "BoxSize", "Offset", "Layout", "Region"])
    link(position, "", coords, "LocalPos"); link(normal, "", coords, "LocalNormal")
    link(box, "", coords, "BoxSize"); link(offset, "", coords, "Offset"); link(layout4, "", coords, "Layout"); link(region4, "", coords, "Region")
    uv = LIB.create_material_expression(mat, u.MaterialExpressionComponentMask)
    for channel, on in (("r", True), ("g", True), ("b", False), ("a", False)): uv.set_editor_property(channel, on)
    link(coords, "", uv, "")
    direction = LIB.create_material_expression(mat, u.MaterialExpressionComponentMask)
    for channel, on in (("r", False), ("g", False), ("b", True), ("a", True)): direction.set_editor_property(channel, on)
    link(coords, "", direction, "")

    colour = sample(mat, "ColorMap", "/Engine/EngineResources/WhiteSquareTexture", u.MaterialSamplerType.SAMPLERTYPE_COLOR, uv)
    assert LIB.connect_material_property(times(mat, colour, vector(mat, "Tint", (1, 1, 1, 1)), "RGB"), "", u.MaterialProperty.MP_BASE_COLOR)

    bump = sample(mat, "NormalMap", "/Engine/EngineMaterials/DefaultNormal", u.MaterialSamplerType.SAMPLERTYPE_NORMAL, uv)
    bent = custom(mat, NORMAL_CODE, u.CustomMaterialOutputType.CMOT_FLOAT3, ["LocalNormal", "Map", "Dir", "Layout", "Depth", "BoxSize"])
    link(normal, "", bent, "LocalNormal"); link(bump, "RGB", bent, "Map"); link(direction, "", bent, "Dir")
    link(layout4, "", bent, "Layout"); link(scalar(mat, "NormalDepth", 0), "", bent, "Depth"); link(box, "", bent, "BoxSize")
    world = LIB.create_material_expression(mat, u.MaterialExpressionTransform)
    world.set_editor_property("transform_source_type", u.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_LOCAL)
    world.set_editor_property("transform_type", u.MaterialVectorCoordTransform.TRANSFORM_WORLD)
    link(bent, "", world, "")
    unit = LIB.create_material_expression(mat, u.MaterialExpressionNormalize)
    link(world, "", unit, "")
    assert LIB.connect_material_property(unit, "", u.MaterialProperty.MP_NORMAL)

    # MapWeight 0 keeps the plain Roughness; 1 reads the roughness map.
    rough = sample(mat, "RoughnessMap", "/Engine/EngineResources/WhiteSquareTexture", u.MaterialSamplerType.SAMPLERTYPE_COLOR, uv)
    mixed = custom(mat, "return lerp(Plain, clamp(Map * Scale, .08, 1.0), Weight);", u.CustomMaterialOutputType.CMOT_FLOAT1, ["Plain", "Map", "Scale", "Weight"])
    link(scalar(mat, "Roughness", .8), "", mixed, "Plain"); link(rough, "R", mixed, "Map")
    link(scalar(mat, "RoughnessScale", 1), "", mixed, "Scale"); link(scalar(mat, "MapWeight", 0), "", mixed, "Weight")
    assert LIB.connect_material_property(mixed, "", u.MaterialProperty.MP_ROUGHNESS)
    finish(mat)


def glass():
    mat = create("M_Glass")
    mat.set_editor_property("blend_mode", u.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("two_sided", True)
    assert LIB.connect_material_property(vector(mat, "Tint", (.55, .76, .83, 1)), "", u.MaterialProperty.MP_BASE_COLOR)
    assert LIB.connect_material_property(scalar(mat, "Opacity", .22), "", u.MaterialProperty.MP_OPACITY)
    assert LIB.connect_material_property(scalar(mat, "Roughness", .08), "", u.MaterialProperty.MP_ROUGHNESS)
    finish(mat)


def panorama():
    mat = create("M_Panorama")
    mat.set_editor_property("shading_model", u.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)
    mat.set_editor_property("is_sky", False)
    uv = custom(mat, """
float3 d = normalize(-ViewDir);
return float2(0.5 + atan2(d.y,d.x)*0.159154943 + Yaw/360.0,
              clamp(0.5 - asin(clamp(d.z,-1.0,1.0))*0.318309886 ,0.00013,0.99987));
""", u.CustomMaterialOutputType.CMOT_FLOAT2, ["ViewDir", "Yaw"])
    link(LIB.create_material_expression(mat, u.MaterialExpressionCameraVectorWS), "", uv, "ViewDir")
    link(scalar(mat, "Yaw", 0), "", uv, "Yaw")
    tex = sample(mat, "Panorama", "/Engine/EngineResources/WhiteSquareTexture", u.MaterialSamplerType.SAMPLERTYPE_COLOR, uv)
    sky = custom(mat, """
float weight = lerp(1.0, smoothstep(0.0, 0.12, -ViewDir.z), SkyOnly);
return lerp(float3(0.46,0.53,0.60), Photo, weight);
""", u.CustomMaterialOutputType.CMOT_FLOAT3, ["Photo", "ViewDir", "SkyOnly"])
    link(tex, "RGB", sky, "Photo")
    link(LIB.create_material_expression(mat, u.MaterialExpressionCameraVectorWS), "", sky, "ViewDir")
    link(scalar(mat, "SkyOnly", 0), "", sky, "SkyOnly")
    color = times(mat, sky, scalar(mat, "Brightness", 1))
    assert LIB.connect_material_property(color, "", u.MaterialProperty.MP_EMISSIVE_COLOR)
    finish(mat)


ONLY = u.SystemLibrary.get_command_line().lower()
if "-panoramaonly" not in ONLY:
    pack_model()
    pack_model("M_PackGlass", True)
if "-panoramaonly" not in ONLY and "-packonly" not in ONLY:
    surface()
    glass()
    flat("M_Flat", False)
    flat("M_Preview", True)
if "-packonly" not in ONLY:
    panorama()
print("HOMEFORM_RUNTIME_MATERIALS_READY")

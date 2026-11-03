# Run inside the editor: console `py "<this file>"`, or UnrealEditor-Cmd -run=pythonscript -script="<this file>".
# Builds /Game/UI/Map/M_Minimap, the UI material UWDMinimapWidget draws the round minimap with. Running it again
# rebuilds the graph.
#
# Parameters (set per frame by the widget):
#   MapTexture  the level's map image (AWDMapInfo)
#   Pivot       where the player stands on the image, 0-1 from the left and top (R, G)
#   Angle       the player's yaw in radians; the image turns so that the view points up
#   Zoom        the share of the image the minimap's diameter covers
#   HasMap      0 when the level has no image: only the ground colour shows
#   Ground      the colour outside the image
#   Opacity     the whole minimap's opacity
# Outside the circle the material is transparent, with a soft 1.5% edge.
import unreal

PATH = "/Game/UI/Map"
NAME = "M_Minimap"

assets = unreal.EditorAssetLibrary
lib = unreal.MaterialEditingLibrary
full = PATH + "/" + NAME
material = unreal.load_asset(full) if assets.does_asset_exist(full) else unreal.AssetToolsHelpers.get_asset_tools().create_asset(
    NAME, PATH, unreal.Material, unreal.MaterialFactoryNew())
lib.delete_all_material_expressions(material)
material.set_editor_property("material_domain", unreal.MaterialDomain.MD_UI)
material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)


def node(cls, x, y):
    return lib.create_material_expression(material, cls, x, y)


def link(source, source_output, target, target_input):
    if not lib.connect_material_expressions(source, source_output, target, target_input):
        unreal.log_warning("M_Minimap: could not link %s.%s -> %s.%s" % (source.get_name(), source_output, target.get_name(), target_input))


def custom_input(name):
    item = unreal.CustomInput()
    item.set_editor_property("input_name", name)
    return item


def custom(x, y, code, inputs, output_type):
    expression = node(unreal.MaterialExpressionCustom, x, y)
    expression.set_editor_property("code", code)
    expression.set_editor_property("output_type", output_type)
    expression.set_editor_property("inputs", [custom_input(name) for name in inputs])
    return expression


def scalar(name, default, x, y):
    expression = node(unreal.MaterialExpressionScalarParameter, x, y)
    expression.set_editor_property("parameter_name", name)
    expression.set_editor_property("default_value", default)
    return expression


def vector(name, default, x, y):
    expression = node(unreal.MaterialExpressionVectorParameter, x, y)
    expression.set_editor_property("parameter_name", name)
    expression.set_editor_property("default_value", default)
    return expression


uv = node(unreal.MaterialExpressionTextureCoordinate, -1200, 0)
pivot = vector("Pivot", unreal.LinearColor(0.5, 0.5, 0, 0), -1200, 120)
angle = scalar("Angle", 0.0, -1200, 300)
zoom = scalar("Zoom", 0.25, -1200, 400)
has_map = scalar("HasMap", 1.0, -1200, 500)
ground = vector("Ground", unreal.LinearColor(0.12, 0.14, 0.11, 1), -1200, 600)
# 벡터 파라미터의 기본 출력은 RGB뿐이라 불투명도는 따로 받는다
opacity = scalar("Opacity", 0.85, -1200, 780)

# Screen offset from the centre, turned by the yaw, scaled onto the image round the player
map_uv = custom(-800, 0, """float2 d = UV - 0.5;
float c = cos(Angle);
float s = sin(Angle);
return Pivot.xy + float2(d.x * c - d.y * s, d.x * s + d.y * c) * Zoom;""", ["UV", "Pivot", "Angle", "Zoom"], unreal.CustomMaterialOutputType.CMOT_FLOAT2)
link(uv, "", map_uv, "UV")
link(pivot, "", map_uv, "Pivot")
link(angle, "", map_uv, "Angle")
link(zoom, "", map_uv, "Zoom")

texture = node(unreal.MaterialExpressionTextureSampleParameter2D, -500, 0)
texture.set_editor_property("parameter_name", "MapTexture")
texture.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
# 파라미터 텍스처도 기본값이 있어야 컴파일된다
texture.set_editor_property("texture", unreal.load_asset("/Engine/EngineResources/DefaultTexture"))
link(map_uv, "", texture, "UVs")

# The image over the ground where it covers, then the circle
final = custom(-200, 0, """float2 inside = step(0.0, MapUV) * step(MapUV, 1.0);
float onMap = inside.x * inside.y * HasMap;
float3 colour = lerp(Ground.rgb, MapColor.rgb, onMap * 0.85);
float edge = 1.0 - smoothstep(0.485, 0.5, length(UV - 0.5));
return float4(colour, Opacity * edge);""", ["MapColor", "MapUV", "UV", "HasMap", "Ground", "Opacity"], unreal.CustomMaterialOutputType.CMOT_FLOAT4)
link(texture, "RGBA", final, "MapColor")
link(map_uv, "", final, "MapUV")
link(uv, "", final, "UV")
link(has_map, "", final, "HasMap")
link(ground, "", final, "Ground")
link(opacity, "", final, "Opacity")

rgb = node(unreal.MaterialExpressionComponentMask, 100, 0)
rgb.set_editor_property("r", True)
rgb.set_editor_property("g", True)
rgb.set_editor_property("b", True)
rgb.set_editor_property("a", False)
alpha = node(unreal.MaterialExpressionComponentMask, 100, 150)
alpha.set_editor_property("r", False)
alpha.set_editor_property("g", False)
alpha.set_editor_property("b", False)
alpha.set_editor_property("a", True)
link(final, "", rgb, "")
link(final, "", alpha, "")
lib.connect_material_property(rgb, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
lib.connect_material_property(alpha, "", unreal.MaterialProperty.MP_OPACITY)

lib.recompile_material(material)
assets.save_asset(full)
unreal.log("Built %s" % full)

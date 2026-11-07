"""섬광탄 번쩍임의 빛 판 재질을 만들어 BP에 넣는다(에디터 콘솔 `py "<이 파일>"` 또는 커맨드릿). 다시 돌려도 된다.

  M_FlashFlare  AWDFlashBurst가 카메라를 보게 세우는 엔진 Plane(100cm)에 씌움. 더하기 · 언릿.
                가운데 아주 밝은 점 + 넓은 빛 + 가로로 긴 빛줄기 · 짧은 세로 빛줄기. Fade(0~1)는 액터가 매 프레임 넣는다.
BP_FlashbangProjectile의 flare_material에 넣는다(생성자에서 찾지 않는 이유는 build_ability_fx.py 머리말과 같음).
"""
import unreal as ue

FOLDER = "/Game/Materials/Abilities"
PROJECTILE = "/Game/Blueprints/Abilities/BP_FlashbangProjectile"
assets = ue.EditorAssetLibrary
tools = ue.AssetToolsHelpers.get_asset_tools()
mel = ue.MaterialEditingLibrary

# 판의 UV: 가운데 0, 가장자리 ±1. 판 X축이 화면 위쪽(MakeFromZX의 X = 월드 위)이라 UV.x가 세로
FLARE_PIXEL = """
float2 p = (UV - 0.5) * 2.0;
float r = length(p);
float edge = 1.0 - smoothstep(0.85, 1.0, r);
float core = pow(saturate(1.0 - r * 2.2), 4.0) * 12.0;
float glow = pow(saturate(1.0 - r), 3.0) * 1.2;
float across = exp(-abs(p.x) * 70.0) * pow(saturate(1.0 - abs(p.y)), 1.5) * 2.5;
float upright = exp(-abs(p.y) * 90.0) * pow(saturate(1.0 - abs(p.x)), 3.0) * 0.8;
return Tint.rgb * (core + glow + (across + upright) * edge) * Fade * edge;
"""


def connect(a, a_out, b, b_in):
    # 연결 실패는 조용히 넘어가므로 확인한다(AIWorkNotes)
    if not mel.connect_material_expressions(a, a_out, b, b_in):
        ue.log_error("FlashFX: material connect failed %s.%s -> %s.%s" % (a.get_name(), a_out, b.get_name(), b_in))


def expression(material, cls, x, y, **props):
    node = mel.create_material_expression(material, cls, x, y)
    for key, value in props.items():
        node.set_editor_property(key, value)
    return node


def build_flare():
    name = "M_FlashFlare"
    path = FOLDER + "/" + name
    if assets.does_asset_exist(path):
        material = ue.load_asset(path)
        mel.delete_all_material_expressions(material)
    else:
        material = tools.create_asset(name, FOLDER, ue.Material, ue.MaterialFactoryNew())
    material.set_editor_property("blend_mode", ue.BlendMode.BLEND_ADDITIVE)
    material.set_editor_property("shading_model", ue.MaterialShadingModel.MSM_UNLIT)
    material.set_editor_property("two_sided", True)

    pixel = expression(material, ue.MaterialExpressionCustom, -300, 0, code=FLARE_PIXEL,
                       output_type=ue.CustomMaterialOutputType.CMOT_FLOAT3, description="FlashFlare")
    inputs = []
    for input_name in ("UV", "Tint", "Fade"):
        entry = ue.CustomInput()
        entry.set_editor_property("input_name", input_name)
        inputs.append(entry)
    pixel.set_editor_property("inputs", inputs)
    connect(expression(material, ue.MaterialExpressionTextureCoordinate, -600, 0, coordinate_index=0), "", pixel, "UV")
    connect(expression(material, ue.MaterialExpressionVectorParameter, -600, 120, parameter_name="Tint",
                       default_value=ue.LinearColor(1.0, 0.96, 0.88, 1.0)), "", pixel, "Tint")
    connect(expression(material, ue.MaterialExpressionScalarParameter, -600, 260, parameter_name="Fade", default_value=1.0), "", pixel, "Fade")

    out = expression(material, ue.MaterialExpressionMultiply, 0, 0)
    connect(pixel, "", out, "A")
    connect(expression(material, ue.MaterialExpressionScalarParameter, -200, 160, parameter_name="Intensity", default_value=8.0), "", out, "B")
    mel.connect_material_property(out, "", ue.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.recompile_material(material)
    assets.save_asset(path, only_if_is_dirty=False)
    return material


flare = build_flare()
bp = ue.load_asset(PROJECTILE)
cdo = ue.get_default_object(bp.generated_class())
cdo.set_editor_property("flare_material", flare)
ue.BlueprintEditorLibrary.compile_blueprint(bp)
assets.save_asset(PROJECTILE, only_if_is_dirty=False)
ue.log("Flash FX built")

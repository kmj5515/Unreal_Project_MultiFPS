"""L_Outpost의 흙먼지: 바닥 가까이 바람 따라 흐르는 옅은 먼지 층(에디터 · 커맨드릿). 다시 돌려도 된다.
직접 돌리면 맵을 열어 먼지만 다시 놓고 저장하고, dress_details.dress_details()도 부른다. 충돌 · 판정 영향 없음.

나이아가라는 파이썬으로 만들 수 없어 재질 하나로 흉내 낸다: 맵 전체를 덮는 상자(엔진 Cube)에 M_Dust를 씌우고,
재질이 화면 픽셀마다 시선을 따라 6곳(가까울수록 촘촘)에서 구름 노이즈(T_DustNoise, make_dust_texture.py)를
읽어 바닥 높이 DUST_HEIGHT 아래만 쌓는다. 깊이 테스트를 끄고 장면 깊이까지만 재므로 벽 뒤 먼지는 안 보이고,
상자 안팎 어디서 보든 뒷면 한 겹만 그린다. 바람은 세 겹의 노이즈가 서로 다른 방향 · 속도로 흐르는 것:
구름 몸통 · 잔무늬에 더해 아주 큰 덩이(60m) 겹이 짙은 곳 · 옅은 곳을 천천히 옮겨 같은 무늬가 반복돼 보이지 않게 한다.
"""
import os

import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
ASSETS = "/Game/Maps/Outpost"
MATERIALS = "/Game/Materials/Environment"
LEVEL = "/Game/Maps/L_Outpost"
FOLDER = "Dressing/Details/Atmosphere"
LABEL = "Ambient_Dust"
MEL = unreal.MaterialEditingLibrary
assets = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()

# 시선 샘플: 최대 거리 40m(먼 먼지는 안개가 맡음), 바닥에서 3.5m 아래. 겹마다 크기(cm) · 흐름 방향 · 바람 대비 빠르기가 다르다.
# 큰 덩이는 진하기를 0.35~1.3배로 곱해 평균은 예전과 비슷하게. 바람은 Wind(cm/s, 예전 고정 2.4m/s가 빠르다고 해서 1m/s)
CODE = """
float3 dir = -normalize(CamVec);
float maxD = min(Depth, 4000.0);
float2 drift = float2(0.94, 0.34) * Wind * Time;
float2 sway = float2(-0.42, 0.91) * Wind * Time;
float acc = 0.0;
for (int i = 0; i < 6; i++)
{
    float t = (i + 0.5) / 6.0;
    float3 p = CamPos + dir * (t * t * maxD);
    float h = saturate(1.0 - p.z / 350.0);
    float body = Tex.SampleLevel(TexSampler, (p.xy - drift) / 3000.0, 0).r;
    float detail = Tex.SampleLevel(TexSampler, (p.xy - sway * 1.3) / 1100.0 + 0.37, 0).r;
    float patch = Tex.SampleLevel(TexSampler, (p.xy - drift * 0.45) / 6000.0 + 0.71, 0).r;
    acc += smoothstep(0.4, 0.8, body * 0.65 + detail * 0.35) * h * lerp(0.35, 1.3, smoothstep(0.3, 0.7, patch));
}
// 뒷면만(TwoSidedSign < 0), 바로 앞 물체(1인칭 무기)에는 거의 없음
return acc / 6.0 * saturate(maxD / 600.0) * (Side < 0.0 ? 1.0 : 0.0);
"""


def connect(a, a_out, b, b_in):
    # 연결 실패는 조용히 넘어가므로 확인한다(AIWorkNotes)
    if not MEL.connect_material_expressions(a, a_out, b, b_in):
        unreal.log_error("Dust: material connect failed %s.%s -> %s.%s" % (a.get_name(), a_out, b.get_name(), b_in))


def import_noise():
    task = unreal.AssetImportTask()
    task.filename = os.path.join(HERE, "Decals", "T_DustNoise.png")
    task.destination_path = ASSETS
    task.destination_name = "T_DustNoise"
    task.replace_existing = True
    task.automated = True
    task.save = False
    tools.import_asset_tasks([task])
    texture = unreal.load_asset(ASSETS + "/T_DustNoise")
    texture.set_editor_property("srgb", False)
    texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_GRAYSCALE)
    assets.save_loaded_asset(texture)
    return texture


def build_material(texture):
    path = MATERIALS + "/M_Dust"
    if assets.does_asset_exist(path):
        material = unreal.load_asset(path)
        MEL.delete_all_material_expressions(material)
    else:
        material = tools.create_asset("M_Dust", MATERIALS, unreal.Material, unreal.MaterialFactoryNew())
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    material.set_editor_property("two_sided", True)
    material.set_editor_property("disable_depth_test", True)

    def node(cls, x, y, **props):
        expression = MEL.create_material_expression(material, cls, x, y)
        for key, value in props.items():
            expression.set_editor_property(key, value)
        return expression

    custom = node(unreal.MaterialExpressionCustom, -300, 200, code=CODE, output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT1, description="Dust")
    inputs = []
    for name in ("Tex", "Depth", "CamVec", "CamPos", "Time", "Side", "Wind"):
        entry = unreal.CustomInput()
        entry.set_editor_property("input_name", name)
        inputs.append(entry)
    custom.set_editor_property("inputs", inputs)
    connect(node(unreal.MaterialExpressionTextureObject, -700, 0, texture=texture), "", custom, "Tex")
    connect(node(unreal.MaterialExpressionSceneDepth, -700, 100), "", custom, "Depth")
    connect(node(unreal.MaterialExpressionCameraVectorWS, -700, 200), "", custom, "CamVec")
    connect(node(unreal.MaterialExpressionCameraPositionWS, -700, 300), "", custom, "CamPos")
    connect(node(unreal.MaterialExpressionTime, -700, 400), "", custom, "Time")
    connect(node(unreal.MaterialExpressionTwoSidedSign, -700, 500), "", custom, "Side")
    connect(node(unreal.MaterialExpressionScalarParameter, -700, 600, parameter_name="Wind", default_value=100.0), "", custom, "Wind")

    density = node(unreal.MaterialExpressionScalarParameter, -300, 400, parameter_name="Density", default_value=1.8)
    opacity = node(unreal.MaterialExpressionMultiply, 0, 300)
    connect(custom, "", opacity, "A")
    connect(density, "", opacity, "B")
    MEL.connect_material_property(opacity, "", unreal.MaterialProperty.MP_OPACITY)
    colour = node(unreal.MaterialExpressionVectorParameter, 0, 0, parameter_name="Color", default_value=unreal.LinearColor(0.62, 0.53, 0.41, 1.0))
    MEL.connect_material_property(colour, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    MEL.recompile_material(material)
    assets.save_asset(path, only_if_is_dirty=False)
    return build_instance(material)


def build_instance(parent):
    # 맵에서 보는 값은 MI에서 조정한다. 언릿이라 그늘에서도 같은 밝기로 떠 보이므로 색은 땅보다 어둡게,
    # 진하기는 시야를 가리지 않을 만큼만(1.8은 골목 끝이 하얗게 덮였고 0.6도 과하다고 해서 0.25)
    path = MATERIALS + "/MI_Dust"
    if assets.does_asset_exist(path):
        instance = unreal.load_asset(path)
    else:
        instance = tools.create_asset("MI_Dust", MATERIALS, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(instance, parent)
    MEL.set_material_instance_scalar_parameter_value(instance, "Density", 0.25)
    MEL.set_material_instance_vector_parameter_value(instance, "Color", unreal.LinearColor(0.32, 0.27, 0.21, 1.0))
    assets.save_asset(path, only_if_is_dirty=False)
    return instance


def place(folder=FOLDER):
    """지금 열린 레벨에 먼지 상자를 하나 놓는다(있던 것은 지움)."""
    material = build_material(import_noise())
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    for actor in actors.get_all_level_actors():
        if actor.get_actor_label() == LABEL:
            actors.destroy_actor(actor)
    # 맵(150 × 120m)보다 조금 크게, 바닥 아래 1m ~ 위 7m. 재질이 높이로 거르므로 상자 크기는 덮기만 하면 된다
    actor = actors.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(0, 0, 300))
    component = actor.static_mesh_component
    component.set_static_mesh(unreal.load_asset("/Engine/BasicShapes/Cube"))
    component.set_material(0, material)
    component.set_collision_profile_name("NoCollision")
    component.set_editor_property("can_ever_affect_navigation", False)
    component.set_editor_property("cast_shadow", False)
    actor.set_actor_scale3d(unreal.Vector(170, 140, 8))
    actor.set_actor_label(LABEL)
    actor.set_folder_path(folder)


if __name__ == "__main__":
    unreal.EditorLoadingAndSavingUtils.load_map(LEVEL)
    place()
    unreal.EditorLoadingAndSavingUtils.save_current_level()
    unreal.log("Dust placed")

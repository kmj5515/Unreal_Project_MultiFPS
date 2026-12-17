# L_Outpost 꾸미기 3차: 사이트 표지 · 길 안내(벽 데칼), 바닥 얼룩, 바람 소리, 맵 밖 산, 흙먼지(place_dust.py).
# dress_outpost.dress()가 끝에 부른다(Dressing/Details 폴더라 다시 꾸미면 지우고 새로 놓는다). 게임 판정에 영향 없음: 모두 충돌 없음.
# 그림 · 메시 · 소리 원본: make_map_decals.py(Decals/*.png), make_backdrop_mesh.py(OBJ, 재질 M_Backdrop은 여기서 만듦), SourceArt/Sounds/make_sounds.py(S_Amb_*_Loop).
# 바람 말고 배경음(새 · 먼 기지 소음)은 build_sounds.py가 /Game/Audio/Ambient로 가져온 것을 놓기만 한다.
import math
import os
import random
import sys

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import place_dust  # noqa: E402

HERE = os.path.dirname(os.path.abspath(__file__))
WAV = os.path.join(os.path.dirname(HERE), "..", "MultiFPS", "SourceArt", "Sounds", "Wav")
FOLDER = "Dressing/Details"
ASSETS = "/Game/Maps/Outpost"
ENV = "/Game/Materials/Environment"
SEED = 13
BACKDROP_LABEL = "Backdrop_Hills"

# 벽 데칼: (그림, 벽면 위 점 x, y, 바깥 법선, 가운데 높이, 반너비 cm). 반높이는 그림 비율대로
SITE_SIGNS = [
    # A: 초크로 들어오면 정면인 뒷벽(단상 위), 코트야드 문 옆 벽
    ("Site_A", 4500, -4300, (-1, 0), 390, 160),
    ("Site_A", 4000, -2000, (0, -1), 330, 160),
    ("Site_B", 4000, 4650, (-1, 0), 390, 160),
    ("Site_B", 3600, 2000, (0, 1), 330, 160),
]
# 길 안내: 보는 사람 기준 화살표 방향(R/L). +X를 보면 +Y가 오른쪽(B 쪽)
GUIDES = [
    # 공격 스폰 앞 벽: 왼쪽 A Main, 오른쪽 B Main
    ("Guide_A_L", -4800, -2500, (-1, 0), 260, 150),
    ("Guide_B_R", -4800, 2500, (-1, 0), 260, 150),
    # 미드 끝 타워: 왼쪽 A 짧은 문, 오른쪽 B 짧은 문
    ("Guide_A_L", 2000, -550, (-1, 0), 300, 150),
    ("Guide_B_R", 2000, 550, (-1, 0), 300, 150),
    # 수비 스폰 가림벽(-X를 보면 -Y가 오른쪽)
    ("Guide_A_R", 6300, -700, (1, 0), 260, 150),
    ("Guide_B_L", 6300, 700, (1, 0), 260, 150),
]
# 그림별 칠 색 · 불투명도
PAINT = {"Site": ((0.85, 0.58, 0.08), 0.9), "Guide": ((0.82, 0.8, 0.74), 0.85), "Stain": ((0.035, 0.03, 0.025), 0.75)}
STAIN_COUNT = 60

assets = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
MEL = unreal.MaterialEditingLibrary
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def import_file(filename, name, folder):
    task = unreal.AssetImportTask()
    task.filename = filename
    task.destination_path = folder
    task.destination_name = name
    task.replace_existing = True
    task.automated = True
    task.save = True
    tools.import_asset_tasks([task])
    return unreal.load_asset(folder + "/" + name)


def decal_master():
    path = ASSETS + "/M_Decal_Paint"
    if assets.does_asset_exist(path):
        return unreal.load_asset(path)
    material = tools.create_asset("M_Decal_Paint", ASSETS, unreal.Material, unreal.MaterialFactoryNew())
    material.set_editor_property("material_domain", unreal.MaterialDomain.MD_DEFERRED_DECAL)
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)

    def node(cls):
        return MEL.create_material_expression(material, cls, 0, 0)

    texture = node(unreal.MaterialExpressionTextureSampleParameter2D)
    texture.set_editor_property("parameter_name", "Paint")
    tint = node(unreal.MaterialExpressionVectorParameter)
    tint.set_editor_property("parameter_name", "Tint")
    opacity = node(unreal.MaterialExpressionScalarParameter)
    opacity.set_editor_property("parameter_name", "Opacity")
    opacity.set_editor_property("default_value", 1.0)
    roughness = node(unreal.MaterialExpressionScalarParameter)
    roughness.set_editor_property("parameter_name", "Roughness")
    roughness.set_editor_property("default_value", 0.85)
    color = node(unreal.MaterialExpressionMultiply)
    MEL.connect_material_expressions(texture, "RGB", color, "A")
    MEL.connect_material_expressions(tint, "", color, "B")
    alpha = node(unreal.MaterialExpressionMultiply)
    MEL.connect_material_expressions(texture, "A", alpha, "A")
    MEL.connect_material_expressions(opacity, "", alpha, "B")
    MEL.connect_material_property(color, "", unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(alpha, "", unreal.MaterialProperty.MP_OPACITY)
    MEL.connect_material_property(roughness, "", unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.layout_material_expressions(material)
    MEL.recompile_material(material)
    assets.save_loaded_asset(material)
    return material


def decal_material(master, name):
    texture = import_file(os.path.join(HERE, "Decals", "T_Decal_%s.png" % name), "T_Decal_" + name, ASSETS + "/Decals")
    path = "%s/Decals/MI_Decal_%s" % (ASSETS, name)
    instance = unreal.load_asset(path) if assets.does_asset_exist(path) else tools.create_asset(
        "MI_Decal_" + name, ASSETS + "/Decals", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(instance, master)
    color, opacity = PAINT[name.split("_")[0]]
    MEL.set_material_instance_texture_parameter_value(instance, "Paint", texture)
    MEL.set_material_instance_vector_parameter_value(instance, "Tint", unreal.LinearColor(color[0], color[1], color[2], 1.0))
    MEL.set_material_instance_scalar_parameter_value(instance, "Opacity", opacity)
    MEL.update_material_instance(instance)
    assets.save_loaded_asset(instance)
    return instance, texture.blueprint_get_size_x() / texture.blueprint_get_size_y()


def place_decal(material, location, rotation, half_width, half_height, depth, label):
    actor = actors.spawn_actor_from_class(unreal.DecalActor, location, rotation)
    component = actor.decal
    component.set_decal_material(material)
    # 데칼 크기는 반크기: X는 투영 깊이, Y는 그림 세로(V), Z는 그림 가로(U)
    component.set_editor_property("decal_size", unreal.Vector(depth, half_height, half_width))
    actor.set_actor_label(label)
    actor.set_folder_path(FOLDER + "/Decals")
    return actor


def wall_decals(materials):
    for name, x, y, (nx, ny), z, half_width in SITE_SIGNS + GUIDES:
        material, aspect = materials[name]
        # 데칼 +X가 벽 안쪽을 향하고, 롤 90이면 그림 위가 위 · 오른쪽이 보는 사람 오른쪽(Rotator 인자는 roll, pitch, yaw)
        yaw = math.degrees(math.atan2(-ny, -nx))
        place_decal(material, unreal.Vector(x, y, z), unreal.Rotator(90, 0, yaw), half_width, half_width / aspect, 40, "Decal_" + name)


def ground_stains(materials, rng, obstacles):
    names = [n for n in materials if n.startswith("Stain")]
    count = 0
    for _ in range(STAIN_COUNT * 10):
        if count >= STAIN_COUNT:
            break
        x, y = rng.uniform(-7300, 7300), rng.uniform(-5800, 5800)
        size = rng.uniform(80, 260)
        if any(x0 - size < x < x1 + size and y0 - size < y < y1 + size for x0, x1, y0, y1 in obstacles):
            continue
        material, _ = materials[rng.choice(names)]
        # 아래를 향해 투영(피치 -90), 돌림은 아무렇게나
        place_decal(material, unreal.Vector(x, y, 0), unreal.Rotator(rng.uniform(0, 360), -90, 0), size, size, 60, "Decal_Stain")
        count += 1


# 배경 반복음 → (액터 이름, 음량). 바람이 바탕, 나머지는 그 아래로 얇게
AMBIENCE = {
    "/Game/Audio/Ambient/S_Amb_Birds_Loop": ("Ambient_Birds", 0.12),
    "/Game/Audio/Ambient/S_Amb_Distant_Loop": ("Ambient_Distant", 0.15),
}


def ambient_loop(sound, label, volume):
    """맵 전체에 같은 크기로 깔리는 반복음 하나. 같은 이름이 있으면 바꿔 놓는다(따로 다시 돌려도 겹치지 않게)."""
    for old in actors.get_all_level_actors():
        if isinstance(old, unreal.AmbientSound) and old.get_actor_label() == label:
            actors.destroy_actor(old)
    actor = actors.spawn_actor_from_class(unreal.AmbientSound, unreal.Vector(0, 0, 300))
    component = actor.get_component_by_class(unreal.AudioComponent)
    component.set_editor_property("sound", sound)
    # 감쇠 없음 = 어디서나 같은 크기(2D)
    component.set_editor_property("allow_spatialization", False)
    component.set_editor_property("volume_multiplier", volume)
    actor.set_actor_label(label)
    actor.set_folder_path(FOLDER + "/Audio")


def wind():
    sound = import_file(os.path.normpath(os.path.join(WAV, "S_Amb_Wind_Loop.wav")), "S_Amb_Wind_Loop", ASSETS)
    sound.set_editor_property("looping", True)
    sound.set_editor_property("sound_class_object", unreal.load_asset("/Game/Audio/SC_Effects"))
    assets.save_loaded_asset(sound)
    ambient_loop(sound, "Ambient_Wind", 0.3)


def ambience():
    for path, (label, volume) in AMBIENCE.items():
        sound = unreal.load_asset(path)
        if not sound:
            unreal.log_warning("Ambience: %s 없음 — build_sounds.py 먼저" % path)
            continue
        ambient_loop(sound, label, volume)


# 먼 배경 음영(언릿). 구운 조명 중요 영역 밖이라 해 그림자 판정이 늘 가려짐으로 나와 하늘빛만 받아 검푸르게 보였음.
# 해 방향 · 색은 outpost_atmosphere가 맞춘다. 밝기 · 색은 PIE에서 맵 바닥과 이어져 보이게 맞춘 값(10/π로 두면 하얗게 떴음)
BACKDROP_LIGHT = """
float3 c = Albedo;
c = lerp(c, dot(c, float3(0.3, 0.59, 0.11)).xxx, Desat);
return c * (SunColor * SunStrength * saturate(dot(normalize(N), normalize(L))) + Ambient);
"""


def connect(a, a_out, b, b_in):
    # 연결 실패는 조용히 넘어가므로 확인한다(AIWorkNotes)
    if not MEL.connect_material_expressions(a, a_out, b, b_in):
        unreal.log_error("Backdrop: material connect failed %s.%s -> %s.%s" % (a.get_name(), a_out, b.get_name(), b_in))


def backdrop_material():
    path = ENV + "/M_Backdrop"
    if assets.does_asset_exist(path):
        material = unreal.load_asset(path)
        MEL.delete_all_material_expressions(material)
    else:
        material = tools.create_asset("M_Backdrop", ENV, unreal.Material, unreal.MaterialFactoryNew())
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)

    def node(cls, x, y, **props):
        expression = MEL.create_material_expression(material, cls, x, y)
        for key, value in props.items():
            expression.set_editor_property(key, value)
        return expression

    def scalar(name, value, y):
        return node(unreal.MaterialExpressionScalarParameter, -700, y, parameter_name=name, default_value=value)

    def vector(name, value, y):
        return node(unreal.MaterialExpressionVectorParameter, -700, y, parameter_name=name, default_value=value)

    # 땅 텍스처를 월드 XY로 크게 깐다(Tiling cm마다 한 번, 80m는 갈라진 판 무늬가 너무 크게 보였음)
    mask = node(unreal.MaterialExpressionComponentMask, -1100, 0, r=True, g=True, b=False, a=False)
    connect(node(unreal.MaterialExpressionWorldPosition, -1300, 0), "", mask, "")
    uv = node(unreal.MaterialExpressionDivide, -950, 0)
    connect(mask, "", uv, "A")
    connect(scalar("Tiling", 3000.0, 100), "", uv, "B")
    ground = unreal.load_asset(ENV + "/MI_Outpost_Ground")
    texture = MEL.get_material_instance_texture_parameter_value(ground, "BaseColor")
    sample = node(unreal.MaterialExpressionTextureSampleParameter2D, -700, -200, parameter_name="BaseColor", texture=texture)
    connect(uv, "", sample, "UVs")
    albedo = node(unreal.MaterialExpressionMultiply, -450, -200)
    connect(sample, "RGB", albedo, "A")
    connect(vector("Tint", unreal.LinearColor(0.82, 0.62, 0.42, 1.0), -50), "", albedo, "B")

    custom = node(unreal.MaterialExpressionCustom, -200, 100, code=BACKDROP_LIGHT,
                  output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT3, description="BackdropLight")
    names = ("Albedo", "Desat", "N", "L", "SunColor", "SunStrength", "Ambient")
    inputs = []
    for name in names:
        entry = unreal.CustomInput()
        entry.set_editor_property("input_name", name)
        inputs.append(entry)
    custom.set_editor_property("inputs", inputs)
    connect(albedo, "", custom, "Albedo")
    connect(scalar("Desaturation", 0.2, 200), "", custom, "Desat")
    connect(node(unreal.MaterialExpressionVertexNormalWS, -700, 300), "", custom, "N")
    connect(vector("SunDirection", unreal.LinearColor(-0.37, 0.26, 0.45, 0.0), 400), "", custom, "L")
    connect(vector("SunColor", unreal.LinearColor(1.0, 0.84, 0.66, 1.0), 500), "", custom, "SunColor")
    connect(scalar("SunStrength", 1.8, 600), "", custom, "SunStrength")
    connect(vector("Ambient", unreal.LinearColor(0.2, 0.22, 0.28, 1.0), 700), "", custom, "Ambient")
    MEL.connect_material_property(custom, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    MEL.recompile_material(material)
    assets.save_asset(path, only_if_is_dirty=False)

    instance_path = ENV + "/MI_Outpost_Backdrop"
    if assets.does_asset_exist(instance_path):
        instance = unreal.load_asset(instance_path)
    else:
        instance = tools.create_asset("MI_Outpost_Backdrop", ENV, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(instance, material)
    assets.save_asset(instance_path, only_if_is_dirty=False)
    return instance


def backdrop():
    material = backdrop_material()
    mesh = import_file(os.path.join(HERE, "SM_OutpostBackdrop.obj"), "SM_OutpostBackdrop", ASSETS)
    mesh.set_material(0, material)
    assets.save_loaded_asset(mesh)
    for old in actors.get_all_level_actors():
        if old.get_actor_label() == BACKDROP_LABEL:
            actors.destroy_actor(old)
    actor = actors.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(0, 0, 0))
    component = actor.static_mesh_component
    component.set_static_mesh(mesh)
    # 언릿이라 구울 것이 없다: Movable로 두면 굽기에서 빠짐
    component.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)
    component.set_collision_profile_name("NoCollision")
    component.set_editor_property("can_ever_affect_navigation", False)
    component.set_editor_property("cast_shadow", False)
    actor.set_actor_label(BACKDROP_LABEL)
    actor.set_folder_path(FOLDER + "/Backdrop")


def dress_details(obstacles):
    rng = random.Random(SEED)
    master = decal_master()
    names = ["Site_A", "Site_B"] + ["Guide_%s_%s" % (l, d) for l in "AB" for d in "RL"] + ["Stain_%d" % i for i in (1, 2, 3)]
    materials = {name: decal_material(master, name) for name in names}
    wall_decals(materials)
    ground_stains(materials, rng, obstacles)
    wind()
    ambience()
    backdrop()
    place_dust.place(FOLDER + "/Atmosphere")
    unreal.log("Outpost details: %d wall decals" % (len(SITE_SIGNS) + len(GUIDES)))


if __name__ == "__main__":
    # 에디터 Cmd에 py "<이 파일>": 먼 배경만 다시 만든다(재질 · 메시 · 액터). 해 방향은 outpost_atmosphere.py
    # py "<이 파일>" ambience: 배경음(새 · 먼 소음)만 다시 놓는다. 둘 다 맵 저장은 따로
    if len(sys.argv) > 1 and sys.argv[1] == "ambience":
        ambience()
    else:
        backdrop()

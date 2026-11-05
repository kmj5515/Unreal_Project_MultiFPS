# L_Outpost 꾸미기 3차: 사이트 표지 · 길 안내(벽 데칼), 바닥 얼룩, 문 위 등, 바람 소리, 맵 밖 산.
# dress_outpost.dress()가 끝에 부른다(Dressing/Details 폴더라 다시 꾸미면 지우고 새로 놓는다). 게임 판정에 영향 없음: 모두 충돌 없음.
# 그림 · 메시 · 소리 원본: make_map_decals.py(Decals/*.png), make_backdrop_mesh.py(OBJ), SourceArt/Sounds/make_sounds.py(S_Amb_Wind_Loop).
import math
import os
import random

import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
WAV = os.path.join(os.path.dirname(HERE), "..", "MultiFPS", "SourceArt", "Sounds", "Wav")
FOLDER = "Dressing/Details"
ASSETS = "/Game/Maps/Outpost"
ENV = "/Game/Materials/Environment"
SEED = 13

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
LAMP_HEIGHT = 330.0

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


def lamps(door_spots):
    """문 위 벽등: 받침 상자 + 노란 전구 + 그림자 없는 작은 점광원."""
    cube = unreal.load_asset("/Engine/BasicShapes/Cube")
    trim = unreal.load_asset(ENV + "/MI_Outpost_Trim")
    bulb = unreal.load_asset("/Game/Materials/Gear/MI_Glow_Amber")
    for (x, y), (nx, ny) in door_spots:
        for size, out, material in (((30, 18, 12), 9, trim), ((14, 10, 8), 22, bulb)):
            actor = actors.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(x + nx * out, y + ny * out, LAMP_HEIGHT - (8 if material == bulb else 0)),
                                                  unreal.Rotator(0, 0, math.degrees(math.atan2(ny, nx))))
            actor.static_mesh_component.set_static_mesh(cube)
            actor.static_mesh_component.set_material(0, material)
            actor.static_mesh_component.set_collision_profile_name("NoCollision")
            actor.static_mesh_component.set_editor_property("can_ever_affect_navigation", False)
            actor.static_mesh_component.set_editor_property("cast_shadow", False)
            actor.set_actor_scale3d(unreal.Vector(size[1] / 100, size[0] / 100, size[2] / 100))
            actor.set_actor_label("Lamp_Body" if material == trim else "Lamp_Bulb")
            actor.set_folder_path(FOLDER + "/Lamps")
        light = actors.spawn_actor_from_class(unreal.PointLight, unreal.Vector(x + nx * 45, y + ny * 45, LAMP_HEIGHT - 25))
        component = light.point_light_component
        component.set_editor_property("intensity_units", unreal.LightUnits.CANDELAS)
        # 낮에도 문 둘레만 은은하게: 세면 벽이 하얗게 날아간다
        component.set_editor_property("intensity", 25.0)
        component.set_editor_property("light_color", unreal.Color(255, 190, 120, 255))
        component.set_editor_property("attenuation_radius", 450.0)
        component.set_editor_property("cast_shadows", False)
        component.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)
        light.set_actor_label("Lamp_Light")
        light.set_folder_path(FOLDER + "/Lamps")


def wind():
    sound = import_file(os.path.normpath(os.path.join(WAV, "S_Amb_Wind_Loop.wav")), "S_Amb_Wind_Loop", ASSETS)
    sound.set_editor_property("looping", True)
    sound.set_editor_property("sound_class_object", unreal.load_asset("/Game/Audio/SC_Effects"))
    assets.save_loaded_asset(sound)
    actor = actors.spawn_actor_from_class(unreal.AmbientSound, unreal.Vector(0, 0, 300))
    component = actor.get_component_by_class(unreal.AudioComponent)
    component.set_editor_property("sound", sound)
    # 감쇠 없음 = 어디서나 같은 크기(2D)
    component.set_editor_property("allow_spatialization", False)
    component.set_editor_property("volume_multiplier", 0.3)
    actor.set_actor_label("Ambient_Wind")
    actor.set_folder_path(FOLDER + "/Audio")


def backdrop():
    path = ENV + "/MI_Outpost_FarGround"
    if not assets.does_asset_exist(path):
        # 먼 땅: 땅 재질을 크게 깔아 멀리서 무늬가 자글거리지 않게
        instance = tools.create_asset("MI_Outpost_FarGround", ENV, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        source = unreal.load_asset(ENV + "/MI_Outpost_Ground")
        MEL.set_material_instance_parent(instance, source.get_editor_property("parent"))
        for param in ("BaseColor", "Normal", "ORM"):
            MEL.set_material_instance_texture_parameter_value(instance, param, MEL.get_material_instance_texture_parameter_value(source, param))
        MEL.set_material_instance_scalar_parameter_value(instance, "Tiling", 8000.0)
        MEL.set_material_instance_scalar_parameter_value(instance, "NormalStrength", 0.4)
        MEL.set_material_instance_scalar_parameter_value(instance, "Desaturation", 0.35)
        MEL.set_material_instance_vector_parameter_value(instance, "Tint", unreal.LinearColor(0.8, 0.7, 0.56, 1.0))
        MEL.update_material_instance(instance)
        assets.save_loaded_asset(instance)
    mesh = import_file(os.path.join(HERE, "SM_OutpostBackdrop.obj"), "SM_OutpostBackdrop", ASSETS)
    mesh.set_material(0, unreal.load_asset(path))
    assets.save_loaded_asset(mesh)
    actor = actors.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(0, 0, 0))
    component = actor.static_mesh_component
    component.set_static_mesh(mesh)
    component.set_collision_profile_name("NoCollision")
    component.set_editor_property("can_ever_affect_navigation", False)
    component.set_editor_property("cast_shadow", False)
    actor.set_actor_label("Backdrop_Hills")
    actor.set_folder_path(FOLDER + "/Backdrop")


def dress_details(obstacles, door_spots):
    rng = random.Random(SEED)
    master = decal_master()
    names = ["Site_A", "Site_B"] + ["Guide_%s_%s" % (l, d) for l in "AB" for d in "RL"] + ["Stain_%d" % i for i in (1, 2, 3)]
    materials = {name: decal_material(master, name) for name in names}
    wall_decals(materials)
    ground_stains(materials, rng, obstacles)
    lamps(door_spots)
    wind()
    backdrop()
    unreal.log("Outpost details: %d lamps" % len(door_spots))

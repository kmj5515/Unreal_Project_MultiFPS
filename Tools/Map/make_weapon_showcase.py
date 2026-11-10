"""개발용 무기 진열 맵 L_WeaponShowcase를 새로 만든다(에디터 · 커맨드릿, 다시 돌리면 덮어씀).

바닥 · 빛만 있는 빈 맵에 AWDWeaponShowcase 하나를 놓아, 시작하면 무기마다 캐릭터가 하나씩 서서 그 무기를 든다.
게임 모드는 엔진 기본(GameModeBase)이라 라운드 · 봇 없이 날아다니는 관전 폰으로 둘러본다.
캐릭터는 +X를 보고 +Y로 줄 서며, 시작 지점은 줄 앞에서 줄을 바라본다.
"""
import os
import sys

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import baked_lighting

LEVEL ="/Game/Maps/L_WeaponShowcase"
WEAPONS = "/Game/Blueprints/Weapons"
CHARACTER = "/Game/Blueprints/Characters/BP_Character"
SPACING = 200.0
# 부모 클래스용이라 들어도 의미 없는 것
SKIP = ("BP_Weapon_Grenade",)
assets = unreal.EditorAssetLibrary
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def weapon_classes():
    classes = []
    for path in assets.list_assets(WEAPONS, recursive=False):
        blueprint = unreal.load_asset(path)
        if isinstance(blueprint, unreal.Blueprint) and blueprint.get_name().startswith("BP_Weapon_") and blueprint.get_name() not in SKIP:
            classes.append(blueprint.generated_class())
    return classes


def build():
    if assets.does_asset_exist(LEVEL):
        assets.delete_asset(LEVEL)
    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).new_level(LEVEL)
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    world.get_world_settings().set_editor_property("default_game_mode", unreal.GameModeBase.static_class())

    floor = actors.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(0, 1000, 0))
    floor.static_mesh_component.set_static_mesh(unreal.load_asset("/Engine/BasicShapes/Plane"))
    floor.set_actor_scale3d(unreal.Vector(40, 60, 1))
    floor.set_actor_label("Floor")

    sun = actors.spawn_actor_from_class(unreal.DirectionalLight, unreal.Vector(0, 0, 500), unreal.Rotator(pitch=-45, yaw=150, roll=0))
    sun.set_actor_label("Sun")
    sun.light_component.set_editor_property("atmosphere_sun_light", True)
    sky = actors.spawn_actor_from_class(unreal.SkyLight, unreal.Vector(0, 0, 300))
    actors.spawn_actor_from_class(unreal.SkyAtmosphere, unreal.Vector(0, 0, 0))

    classes = weapon_classes()
    showcase = actors.spawn_actor_from_class(unreal.WDWeaponShowcase, unreal.Vector(0, 0, 0))
    showcase.set_actor_label("WeaponShowcase")
    showcase.set_editor_property("character_class", unreal.load_asset(CHARACTER).generated_class())
    showcase.set_editor_property("extra_weapons", classes)
    showcase.set_editor_property("spacing", SPACING)

    # 줄 가운데 앞 3m, 가슴 높이에서 줄을 본다
    middle = SPACING * (len(classes) - 1) * 0.5
    actors.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(300, middle, 150), unreal.Rotator(pitch=0, yaw=180, roll=0))

    # 조명 이동성 · 중요 영역. 굽기는 따로(baked_lighting.py 설명)
    baked_lighting.apply()
    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).save_current_level()
    unreal.log("Weapon showcase: %d weapons" % len(classes))


build()

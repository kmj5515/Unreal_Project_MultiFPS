# Run inside the editor (editor closed):
#   UnrealEditor-Cmd.exe <uproject> -run=pythonscript -script="<this file>"
# Builds /Game/Maps/L_Outpost, the first match map, as a grey box: a copy of L_TestRange (its lighting, navigation
# and game objects) with new geometry, spawns, bomb sites and callouts. Running it again rebuilds the level.
#
# +X runs from the attackers (bottom of the map) to the defenders (top), +Y from A (left) to B (right).
# Three lanes leave the attackers' spawn: A Main, Mid and B Main, each turning off a strip in front of the spawn.
# Mid enters by a door and splits round a building, so no line of sight runs down it. A Link joins Mid and A Main just
# before A's choke; Mid opens into the Courtyard round the Tower, with short doors onto both sites; the defenders reach the sites
# from the Back Hall behind them. The layout lives in outpost_layout.py; dress_outpost.py dresses the result.
import os
import sys

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from outpost_layout import BLOCKS, BUILDING, CALLOUTS, COVER, HALF_X, HALF_Y, SITES, SPAWN_YS, platform_boxes
import dress_outpost
import place_bot_spots

SOURCE = "/Game/Maps/L_TestRange"
LEVEL = "/Game/Maps/L_Outpost"

assets = unreal.EditorAssetLibrary
# 레벨이 있으면 그 자리에서 다시 짓는다(지울 땐 참조 때문에 실패한다). 지형 · 스폰 · 꾸미기는 아래에서 모두 지우고 새로 만든다
if not assets.does_asset_exist(LEVEL):
    assets.duplicate_asset(SOURCE, LEVEL)
unreal.EditorLoadingAndSavingUtils.load_map(LEVEL)
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
cube = unreal.load_asset("/Engine/BasicShapes/Cube")


def material_of(label):
    for actor in actors.get_all_level_actors():
        if actor.get_actor_label() == label:
            return actor.static_mesh_component.get_material(0)
    return None


floor_material = material_of("Floor")
wall_material = material_of("Wall_North")
cover_material = material_of("Crate_ASite_1")

# The old geometry and spawns go; the sites, already named, move
for actor in list(actors.get_all_level_actors()):
    if isinstance(actor, (unreal.StaticMeshActor, unreal.PlayerStart)):
        actors.destroy_actor(actor)


def box(label, folder, x0, x1, y0, y1, z0, z1, material):
    # The engine cube is 100 across, centred
    center = unreal.Vector((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2)
    actor = actors.spawn_actor_from_class(unreal.StaticMeshActor, center)
    actor.static_mesh_component.set_static_mesh(cube)
    actor.set_actor_scale3d(unreal.Vector((x1 - x0) / 100, (y1 - y0) / 100, (z1 - z0) / 100))
    if material:
        actor.static_mesh_component.set_material(0, material)
    actor.set_actor_label(label)
    actor.set_folder_path(folder)
    return actor


box("Floor", "Geometry", -HALF_X, HALF_X, -HALF_Y, HALF_Y, -100, 0, floor_material)
box("Wall_Attack", "Geometry/Outer", -HALF_X - 100, -HALF_X, -HALF_Y - 100, HALF_Y + 100, 0, BUILDING, wall_material)
box("Wall_Defense", "Geometry/Outer", HALF_X, HALF_X + 100, -HALF_Y - 100, HALF_Y + 100, 0, BUILDING, wall_material)
box("Wall_A", "Geometry/Outer", -HALF_X, HALF_X, -HALF_Y - 100, -HALF_Y, 0, BUILDING, wall_material)
box("Wall_B", "Geometry/Outer", -HALF_X, HALF_X, HALF_Y, HALF_Y + 100, 0, BUILDING, wall_material)
for label, (x0, x1, y0, y1, height) in BLOCKS.items():
    box(label, "Geometry/Blocks", x0, x1, y0, y1, 0, height, wall_material)
for label, (x, y, size, height) in COVER.items():
    box(label, "Geometry/Cover", x - size / 2, x + size / 2, y - size / 2, y + size / 2, 0, height, cover_material)
for label, x0, x1, y0, y1, height in platform_boxes():
    box(label, "Geometry/Platforms", x0, x1, y0, y1, 0, height, cover_material)

for index, y in enumerate(SPAWN_YS):
    for tag, x, yaw in (("Attack", -6800 + (index % 2) * 200, 0.0), ("Defense", 6800 - (index % 2) * 200, 180.0)):
        start = actors.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(x, y, 100), unreal.Rotator(0, 0, yaw))
        start.set_editor_property("player_start_tag", tag)
        start.set_actor_label("PlayerStart_%s_%d" % (tag, index + 1))
        start.set_folder_path("Spawns")

site_class = unreal.load_class(None, "/Script/MultiFPS.WDBombSite")
for site in [actor for actor in actors.get_all_level_actors() if actor.get_class() == site_class]:
    (x, y), (ex, ey) = SITES[site.get_actor_label()]
    site.set_actor_location(unreal.Vector(x, y, 250), False, False)
    site.get_editor_property("area").set_box_extent(unreal.Vector(ex, ey, 300))

# Navigation over the whole floor
for actor in actors.get_all_level_actors():
    if isinstance(actor, unreal.NavMeshBoundsVolume):
        origin, extent = actor.get_actor_bounds(False)
        scale = actor.get_actor_scale3d()
        actor.set_actor_location(unreal.Vector(0, 0, 300), False, False)
        actor.set_actor_scale3d(unreal.Vector(scale.x * (HALF_X + 200) / extent.x, scale.y * (HALF_Y + 200) / extent.y, scale.z))

map_info_class = unreal.load_class(None, "/Script/MultiFPS.WDMapInfo")
map_info = [actor for actor in actors.get_all_level_actors() if actor.get_class() == map_info_class][0]
callouts = []
for key, name, center, extent in CALLOUTS:
    callout = unreal.WDMapCallout()
    callout.set_editor_property("name", unreal.NSLOCTEXT("Callouts", "Outpost_" + key, name))
    callout.set_editor_property("center", unreal.Vector2D(*center))
    callout.set_editor_property("extent", unreal.Vector2D(*extent))
    callouts.append(callout)
map_info.set_editor_property("callouts", callouts)

dress_outpost.dress()
place_bot_spots.place()
unreal.EditorLoadingAndSavingUtils.save_current_level()
unreal.log("Built %s: %d blocks, %d cover, %d callouts" % (LEVEL, len(BLOCKS), len(COVER), len(callouts)))

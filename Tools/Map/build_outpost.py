# Run inside the editor (editor closed):
#   UnrealEditor-Cmd.exe <uproject> -run=pythonscript -script="<this file>"
# Builds /Game/Maps/L_Outpost, the first match map, as a grey box: a copy of L_TestRange (its lighting, navigation
# and game objects) with new geometry, spawns, bomb sites and callouts. Running it again rebuilds the level.
#
# +X runs from the attackers (bottom of the map) to the defenders (top), +Y from A (left) to B (right).
# Three lanes leave the attackers' spawn: A Main, Mid and B Main. A Link joins Mid and A Main just before A's choke;
# Mid opens into the Courtyard round the Tower, with short doors onto both sites; the defenders reach the sites
# from the Back Hall behind them.
import unreal

SOURCE = "/Game/Maps/L_TestRange"
LEVEL = "/Game/Maps/L_Outpost"

HALF_X = 7500.0
HALF_Y = 6000.0
BUILDING = 800.0
WALL = 600.0

# name: (x0, x1, y0, y1, height). Buildings and walls fill what is not floor.
BLOCKS = {
    # Attackers' spawn: a room open towards the lanes
    "AttackCorner_A": (-7500, -5500, -6000, -3000, BUILDING),
    "AttackCorner_B": (-7500, -5500, 3000, 6000, BUILDING),
    # Between the lanes
    "Block_AMid": (-5500, -500, -3500, -1500, BUILDING),
    "Block_BMid": (-5500, 500, 1500, 3500, BUILDING),
    "Narrow_AMain": (-4000, -1000, -6000, -5000, BUILDING),
    "Narrow_BMain": (-3500, -1500, 5000, 6000, BUILDING),
    # Chokes onto the sites
    "Choke_A_Outer": (500, 1500, -6000, -4800, BUILDING),
    "Choke_A_Inner": (500, 1500, -3800, -1500, BUILDING),
    "Choke_B_Outer": (500, 1500, 4800, 6000, BUILDING),
    "Choke_B_Inner": (500, 1500, 1500, 3800, BUILDING),
    "Tower": (2000, 4000, -1000, 1000, BUILDING),
    # Site walls: short doors from the Courtyard, back doors from the Back Hall
    "Wall_AShort_1": (1500, 2500, -2000, -1700, WALL),
    "Wall_AShort_2": (3200, 4800, -2000, -1700, WALL),
    "Wall_ABack_1": (4500, 4800, -6000, -3500, WALL),
    "Wall_ABack_2": (4500, 4800, -2800, -2000, WALL),
    "Wall_BShort_1": (1500, 2200, 1700, 2000, WALL),
    "Wall_BShort_2": (2900, 4300, 1700, 2000, WALL),
    "Wall_BBack_1": (4000, 4300, 2000, 2800, WALL),
    "Wall_BBack_2": (4000, 4300, 3500, 6000, WALL),
    # Defenders' spawn
    "DefenseCorner_A": (5500, 7500, -6000, -3000, BUILDING),
    "DefenseCorner_B": (5500, 7500, 3000, 6000, BUILDING),
}

# name: (x, y, size, height). Crates and low walls to fight from.
COVER = {
    "Crate_AMain_1": (-2500, -4200, 200, 200),
    "Crate_AMain_2": (-200, -4400, 300, 300),
    "Crate_ALink": (0, -2500, 200, 150),
    "Crate_Mid_1": (-2500, 0, 600, 120),
    "Crate_Mid_2": (-500, 900, 200, 200),
    "Crate_Mid_3": (1000, -700, 300, 300),
    "Crate_BMain_1": (-2500, 4300, 200, 200),
    "Crate_BMain_2": (0, 4500, 300, 300),
    "Crate_ASite_1": (2600, -4600, 200, 200),
    "Crate_ASite_2": (3400, -3400, 300, 300),
    "Crate_ASite_3": (2200, -3000, 200, 150),
    "Crate_ASite_4": (3800, -5200, 200, 200),
    "Crate_BSite_1": (2400, 3300, 300, 300),
    "Crate_BSite_2": (3200, 4600, 200, 200),
    "Crate_BSite_3": (2000, 5000, 200, 150),
    "Crate_BSite_4": (3100, 3000, 200, 200),
    "Crate_Courtyard": (4500, 0, 200, 200),
    "Crate_BackHall_A": (5100, -4000, 200, 200),
    "Crate_BackHall_B": (5100, 4000, 200, 200),
}

SITES = {
    "BombSite_A": ((3000, -4000), (1200, 1500)),
    "BombSite_B": ((2750, 4000), (1000, 1500)),
}

SPAWN_YS = (-800, -400, 0, 400, 800)

# key, English name, centre, half extent
CALLOUTS = [
    ("ASite", "A Site", (3000, -4000), (1500, 2000)),
    ("BSite", "B Site", (2750, 4000), (1250, 2000)),
    ("AMain", "A Main", (-2500, -4750), (3000, 1250)),
    ("BMain", "B Main", (-2500, 4750), (3000, 1250)),
    ("ALink", "A Link", (0, -2500), (500, 1000)),
    ("Mid", "Mid", (-2500, 0), (3000, 1500)),
    ("Courtyard", "Courtyard", (2750, 0), (2250, 1700)),
    ("Tower", "Tower", (3000, 0), (1000, 1000)),
    ("AChoke", "A Choke", (1000, -4300), (500, 500)),
    ("BChoke", "B Choke", (1000, 4300), (500, 500)),
    ("BackHall", "Back Hall", (5000, 0), (500, 6000)),
    ("AttackerSpawn", "Attacker Spawn", (-6500, 0), (1000, 3000)),
    ("DefenderSpawn", "Defender Spawn", (6500, 0), (1000, 3000)),
]

assets = unreal.EditorAssetLibrary
if assets.does_asset_exist(LEVEL):
    assets.delete_asset(LEVEL)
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

unreal.EditorLoadingAndSavingUtils.save_current_level()
unreal.log("Built %s: %d blocks, %d cover, %d callouts" % (LEVEL, len(BLOCKS), len(COVER), len(callouts)))

# Run inside the editor (editor closed):
#   UnrealEditor-Cmd.exe <uproject> -run=pythonscript -script="<this file>"
# L_Outpost의 봇 자리(AWDTacticalSpot)를 outpost_layout.BOT_SPOTS대로 다시 놓는다. 있던 자리는 지운다.
# build_outpost.py도 끝에 부른다.
import math
import os
import sys

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from outpost_layout import BOT_SPOTS, ENTRANCES

LEVEL = "/Game/Maps/L_Outpost"
KINDS = {
    "Defend": unreal.WDTacticalSpotKind.DEFEND,
    "PostPlant": unreal.WDTacticalSpotKind.POST_PLANT,
    "Stage": unreal.WDTacticalSpotKind.STAGE,
}


def place():
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    spot_class = unreal.load_class(None, "/Script/MultiFPS.WDTacticalSpot")
    site_class = unreal.load_class(None, "/Script/MultiFPS.WDBombSite")
    level_actors = actors.get_all_level_actors()
    for actor in level_actors:
        if actor.get_class() == spot_class:
            actors.destroy_actor(actor)
    sites = {actor.get_actor_label(): actor for actor in level_actors if actor.get_class() == site_class}

    counts = {}
    for kind, site, x, y, z, entrance, priority in BOT_SPOTS:
        wx, wy = ENTRANCES[entrance]
        yaw = math.degrees(math.atan2(wy - y, wx - x))
        spot = actors.spawn_actor_from_class(spot_class, unreal.Vector(x, y, z), unreal.Rotator(0, 0, yaw))
        spot.set_editor_property("kind", KINDS[kind])
        spot.set_editor_property("site", sites[site])
        spot.set_editor_property("priority", priority)
        counts[(kind, site)] = counts.get((kind, site), 0) + 1
        spot.set_actor_label("Spot_%s_%s_%d" % (kind, site[-1], counts[(kind, site)]))
        spot.set_folder_path("BotSpots")
    unreal.log("Placed %d bot spots" % len(BOT_SPOTS))


if __name__ == "__main__":
    unreal.EditorLoadingAndSavingUtils.load_map(LEVEL)
    place()
    unreal.EditorLoadingAndSavingUtils.save_current_level()

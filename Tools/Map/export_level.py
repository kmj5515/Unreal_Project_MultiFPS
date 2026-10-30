# Run inside the editor (editor closed):
#   UnrealEditor-Cmd.exe <uproject> -run=pythonscript -script="<this file> [level]"
# Writes MultiFPS/Saved/MapGen/<level>.json: every box-shaped static mesh, spawn and bomb site of LEVEL,
# for draw_map.py. Only axis-aligned meshes are drawn right; rotations are written but not used.
import json
import os
import sys
import unreal

LEVEL = sys.argv[1] if len(sys.argv) > 1 else "/Game/Maps/L_TestRange"

out_dir = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), "MapGen")
os.makedirs(out_dir, exist_ok=True)
out_path = os.path.join(out_dir, LEVEL.split("/")[-1] + ".json")

unreal.EditorLoadingAndSavingUtils.load_map(LEVEL)
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
data = {"boxes": [], "starts": [], "sites": []}
for actor in actors:
    if isinstance(actor, unreal.StaticMeshActor):
        # 꾸미기(dress_outpost.py)는 지도에 그리지 않는다
        if str(actor.get_folder_path()).startswith("Dressing"):
            continue
        mesh = actor.static_mesh_component.static_mesh
        if not mesh:
            continue
        bounds = mesh.get_bounding_box()
        transform = actor.get_actor_transform()
        scale = transform.scale3d
        data["boxes"].append({
            "name": actor.get_name(),
            "loc": [transform.translation.x, transform.translation.y, transform.translation.z],
            "yaw": transform.rotation.rotator().yaw,
            "min": [bounds.min.x * scale.x, bounds.min.y * scale.y, bounds.min.z * scale.z],
            "max": [bounds.max.x * scale.x, bounds.max.y * scale.y, bounds.max.z * scale.z],
        })
    elif isinstance(actor, unreal.PlayerStart):
        location = actor.get_actor_location()
        data["starts"].append({"tag": str(actor.player_start_tag), "loc": [location.x, location.y, location.z]})
    elif actor.get_class().get_name() == "WDBombSite":
        origin, extent = actor.get_actor_bounds(False)
        data["sites"].append({"label": actor.get_actor_label(), "loc": [origin.x, origin.y, origin.z], "ext": [extent.x, extent.y, extent.z]})

with open(out_path, "w") as f:
    json.dump(data, f, indent=1)
unreal.log("Exported %d boxes to %s" % (len(data["boxes"]), out_path))

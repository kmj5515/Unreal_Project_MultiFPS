# Run inside the editor (editor closed), after draw_map.py:
#   UnrealEditor-Cmd.exe <uproject> -run=pythonscript -script="<this file> [level] [extent_cm]"
# Imports MultiFPS/Saved/MapGen/T_Map_<level>.png to /Game/Maps/Images as a UI texture, and points LEVEL's
# AWDMapInfo at it (placing one at the origin if the level has none), then saves both.
import os
import sys
import unreal

LEVEL = sys.argv[1] if len(sys.argv) > 1 else "/Game/Maps/L_TestRange"
EXTENT = float(sys.argv[2]) if len(sys.argv) > 2 else 12800.0  # The same extent draw_map.py drew

level_name = LEVEL.split("/")[-1]
texture_name = "T_Map_" + level_name[2:]
gen_dir = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), "MapGen")

task = unreal.AssetImportTask()
task.filename = os.path.join(gen_dir, texture_name + ".png")
task.destination_path = "/Game/Maps/Images"
task.replace_existing = True
task.automated = True
task.save = True
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])

texture = unreal.load_asset("/Game/Maps/Images/" + texture_name)
texture.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
texture.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
unreal.EditorAssetLibrary.save_loaded_asset(texture)

unreal.EditorLoadingAndSavingUtils.load_map(LEVEL)
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
map_info_class = unreal.load_class(None, "/Script/MultiFPS.WDMapInfo")
found = [actor for actor in actors.get_all_level_actors() if actor.get_class() == map_info_class]
map_info = found[0] if found else actors.spawn_actor_from_class(map_info_class, unreal.Vector(0, 0, 0))
map_info.set_actor_label("MapInfo")
map_info.set_editor_property("map_texture", texture)
map_info.set_editor_property("map_extent", EXTENT)
unreal.EditorLoadingAndSavingUtils.save_current_level()
unreal.log("Map info of %s shows %s" % (level_name, texture_name))

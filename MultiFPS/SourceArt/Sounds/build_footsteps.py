"""make_footsteps.py가 만든 표면별 발소리를 가져와 BP_Character의 발소리 컴포넌트(SurfaceSounds)에 넣는다(에디터 · 커맨드릿). 다시 돌려도 된다.

  /Game/Audio/Footsteps/<표면>/S_Footstep_<표면>_<L|R>_<번호>  SC_Effects, 감쇠 ATT_Footstep(기본 발소리와 같음)
  표면 번호는 DefaultEngine.ini PhysicalSurfaces · Game/WDSurfaceSettings.h WDSurfaces와 같게 둔다.
"""
import glob
import os
import unreal as ue

HERE = os.path.dirname(os.path.abspath(__file__))
WAV = os.path.join(HERE, "Wav")
FOLDER = "/Game/Audio/Footsteps"
CHARACTER = "/Game/Blueprints/Characters/BP_Character"
SURFACES = {"Wood": 3, "Metal": 4, "Sandbag": 5, "Dirt": 6}
assets = ue.EditorAssetLibrary

effects = ue.load_asset("/Game/Audio/SC_Effects")
attenuation = ue.load_asset(FOLDER + "/ATT_Footstep")
bp = ue.load_asset(CHARACTER)
footsteps = ue.get_default_object(bp.generated_class()).get_editor_property("footsteps")
saved = []
for surface, index in SURFACES.items():
    folder = "%s/%s" % (FOLDER, surface)
    sounds = []
    for path in sorted(glob.glob(os.path.join(WAV, "S_Footstep_%s_*.wav" % surface))):
        name = os.path.basename(path)[:-4]
        task = ue.AssetImportTask()
        task.filename = path
        task.destination_path = folder
        task.destination_name = name
        task.replace_existing = True
        task.automated = True
        task.save = False
        ue.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
        sound = ue.load_asset(folder + "/" + name)
        assert sound, name
        sound.set_editor_property("sound_class_object", effects)
        sound.set_editor_property("attenuation_settings", attenuation)
        sounds.append(sound)
        saved.append(sound.get_path_name())
    assert sounds, "make_footsteps.py를 먼저 돌린다: " + surface
    footsteps.set_surface_sounds(index, sounds)
    ue.log("Footsteps %s: %d sounds" % (surface, len(sounds)))

ue.BlueprintEditorLibrary.compile_blueprint(bp)
saved.append(CHARACTER)
for path in saved:
    assets.save_asset(path, only_if_is_dirty=False)
ue.log("Footsteps built: %d assets" % len(saved))

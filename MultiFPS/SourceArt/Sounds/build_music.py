"""배경 음악 가져오기(헤드리스 에디터): make_music.py가 만든 Wav/Music/*.wav → /Game/Audio/Music (반복, SC_Music).
SC_Music이 없으면 SC_Interface를 복제해 만든다(설정의 '음악 음량'이 이 클래스를 조절, DefaultGame.ini VolumeCategories).
사용: UnrealEditor-Cmd <uproject> -run=pythonscript -script=<이 파일>
"""
import os

import unreal as ue

HERE = os.path.dirname(os.path.abspath(__file__))
MUSIC = "/Game/Audio/Music"
CLASS = "/Game/Audio/SC_Music"
# 메뉴에서 효과 · 대사보다 뒤에 깔리게(사운드 클래스 기본 음량, 플레이어 음량이 그 위에 곱해진다)
MUSIC_VOLUME = 0.35

assets = ue.EditorAssetLibrary
if not assets.does_asset_exist(CLASS):
    assets.duplicate_asset("/Game/Audio/SC_Interface", CLASS)
sound_class = ue.load_asset(CLASS)
props = sound_class.get_editor_property("properties")
props.set_editor_property("volume", MUSIC_VOLUME)
sound_class.set_editor_property("properties", props)
assets.save_asset(CLASS, only_if_is_dirty=False)

for name in sorted(os.listdir(os.path.join(HERE, "Wav", "Music"))):
    if not name.endswith(".wav"):
        continue
    task = ue.AssetImportTask()
    task.filename = os.path.join(HERE, "Wav", "Music", name)
    task.destination_path = MUSIC
    task.destination_name = name[:-4]
    task.replace_existing = True
    task.automated = True
    task.save = False
    ue.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    sound = ue.load_asset(MUSIC + "/" + name[:-4])
    sound.set_editor_property("looping", True)
    sound.set_editor_property("sound_class_object", sound_class)
    assets.save_asset(sound.get_path_name(), only_if_is_dirty=False)
    ue.log("Music imported %s %.1fs" % (sound.get_path_name(), sound.get_editor_property("duration")))

"""요원 초상화 3단계: T_Portrait_<요원>.png를 /Game/UI/Agents에 같은 이름으로 덮어 가져온다(요원 데이터 참조는 그대로).
에디터 콘솔 `py "<이 파일>"` 또는 에디터를 끄고 커맨드릿 -run=pythonscript.
"""
import os

import unreal as ue

HERE = os.path.dirname(os.path.abspath(__file__))
FOLDER = "/Game/UI/Agents"
AGENTS = ["Volt", "Atlas", "Warden"]

tools = ue.AssetToolsHelpers.get_asset_tools()
for name in AGENTS:
    task = ue.AssetImportTask()
    task.filename = os.path.join(HERE, "T_Portrait_%s.png" % name)
    task.destination_path = FOLDER
    task.destination_name = "T_Portrait_" + name
    task.replace_existing = True
    task.automated = True
    task.save = False
    tools.import_asset_tasks([task])
    texture = ue.load_asset("%s/T_Portrait_%s" % (FOLDER, name))
    # UI 전용: 밉 없이, UI 텍스처 그룹(스트리밍 안 함)
    texture.set_editor_property("compression_settings", ue.TextureCompressionSettings.TC_EDITOR_ICON)
    texture.set_editor_property("lod_group", ue.TextureGroup.TEXTUREGROUP_UI)
    texture.set_editor_property("mip_gen_settings", ue.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    ue.EditorAssetLibrary.save_loaded_asset(texture, False)
    ue.log("Portrait imported: " + name)

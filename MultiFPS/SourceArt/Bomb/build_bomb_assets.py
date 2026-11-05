"""폭탄 메시를 가져와 재질을 입힌다(에디터 콘솔 `py "<이 파일>"`). 다시 돌려도 된다.
메시는 make_bomb_mesh.py가 만든 OBJ, 재질은 워든이 만든 M_TacticalGear 인스턴스. 폭탄 · 폭탄 무기는 C++에서 이 경로를 읽는다.
"""
import os
import unreal as ue

HERE = os.path.dirname(os.path.abspath(__file__))
FOLDER = "/Game/Blueprints/Game"
GEAR = "/Game/Materials/Gear"
NAME = "SM_DemolitionCharge"

task = ue.AssetImportTask()
task.filename = os.path.join(HERE, NAME + ".obj")
task.destination_path = FOLDER
task.destination_name = NAME
task.automated = True
task.replace_existing = True
task.save = True
ue.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])

mesh = ue.load_asset(FOLDER + "/" + NAME)
for index, name in enumerate(("MI_Gear_Olive", "MI_Gear_White", "MI_Gear_Black", "MI_Gear_Screen", "MI_Gear_MedRed", "MI_Glow_SensorRed")):
    mesh.set_material(index, ue.load_asset(GEAR + "/" + name))
ue.EditorAssetLibrary.save_asset(FOLDER + "/" + NAME, only_if_is_dirty=False)
ue.log("Bomb mesh built: " + NAME)

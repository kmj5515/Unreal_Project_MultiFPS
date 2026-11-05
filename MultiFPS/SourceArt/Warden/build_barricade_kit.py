"""바리게이트 능력 손에 접힌 바리게이트(SM_BarricadeKit)를 든다. 다시 돌려도 된다.
에디터 콘솔 `py "<이 파일>"` 또는 커맨드릿 `-run=pythonscript -script=<이 파일>`.

build_warden_assets.py를 다시 돌리지 않는 이유: 재질(M_TacticalGear)을 지우고 다시 만드는 줄
(MaterialEditingLibrary.delete_all_material_expressions)에서 에디터가 `!IsRooted()`로 죽었다(2026-11-06).
재질 인스턴스는 그 스크립트가 만든 것을 불러 쓴다. 메시는 make_warden_meshes.py가 만든 OBJ.
"""
import os
import unreal as ue

HERE = os.path.dirname(os.path.abspath(__file__))
FOLDER = "/Game/Blueprints/Abilities"
GEAR = "/Game/Materials/Gear"
NAME = "SM_BarricadeKit"

task = ue.AssetImportTask()
task.filename = os.path.join(HERE, NAME + ".obj")
task.destination_path = FOLDER
task.destination_name = NAME
task.automated = True
task.replace_existing = True
task.save = True
ue.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
kit = ue.load_asset(FOLDER + "/" + NAME)
# 펼친 칸(SM_BarricadePanel)과 같은 강판 · 틀 · 관측창 색 + 검정 띠
for index, mi in enumerate(("MI_Gear_Olive", "MI_Gear_DarkSteel", "MI_Gear_Glass", "MI_Gear_Black")):
    kit.set_material(index, ue.load_asset(GEAR + "/" + mi))

bp = ue.load_asset(FOLDER + "/BP_Ability_Barricade")
cdo = ue.get_default_object(bp.generated_class())
hands = cdo.get_editor_property("first_person_hands")
hands.set_editor_property("open_hands", False)  # 펴는 자세면 장치가 숨는다
cdo.set_editor_property("first_person_hands", hands)
# 서류 가방처럼 위 손잡이를 주먹에 쥐고 옆면이 앞을 향하게(시야를 덜 가림). 관측창(+X)은 화면 가운데 쪽.
# 구급상자(-2, 20, -9 · yaw 90)에서 PIE 화면으로 맞춤(2026-11-06). Rotator 위치 인자는 (roll, pitch, yaw) 순서라 이름으로 넣는다
for component in ("first_person_device_mesh", "third_person_device_mesh"):
    part = cdo.get_editor_property(component)
    part.set_static_mesh(kit)
    for index in range(kit.get_num_sections(0)):
        part.set_material(index, None)
    part.set_editor_property("relative_location", ue.Vector(-2, 20, -13))
    part.set_editor_property("relative_rotation", ue.Rotator(roll=0, pitch=0, yaw=0))
    part.set_editor_property("relative_scale3d", ue.Vector(0.4, 0.4, 0.4))
ue.BlueprintEditorLibrary.compile_blueprint(bp)
for path in (FOLDER + "/" + NAME, FOLDER + "/BP_Ability_Barricade"):
    ue.EditorAssetLibrary.save_asset(path, only_if_is_dirty=False)
ue.log("Barricade kit built")

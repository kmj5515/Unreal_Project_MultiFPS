"""표면 물리 재질을 만들고 맵에서 쓰는 재질에 넣는다. 다시 돌려도 된다.
에디터를 끄고 커맨드릿 -run=pythonscript, 또는 에디터 콘솔 `py "<이 파일>"`.

  /Game/Physics/PM_<표면>  표면 종류(DefaultEngine.ini PhysicalSurfaces, 관통 배율은 DefaultGame.ini WDSurfaceSettings)
  재질 → 표면은 MATERIALS. 충돌이 단순 도형이어도 메시 첫 재질의 물리 재질을 쓴다.
  새 재질을 맵에 쓰면 여기에 더하고 다시 돌린다. 없는 재질은 Default(콘크리트와 같은 배율).
"""
import unreal as ue

FOLDER = "/Game/Physics"
SURFACES = {"Concrete": 1, "Plaster": 2, "Wood": 3, "Metal": 4, "Sandbag": 5, "Dirt": 6}
TRENCH = "/Game/MilitaryTrench/Assets/3D/"
OUTPOST = "/Game/Materials/Environment/"
MATERIALS = {
    OUTPOST + "MI_Outpost_Concrete": "Concrete",
    OUTPOST + "MI_Outpost_Plaster": "Plaster",
    OUTPOST + "MI_Outpost_Earth": "Dirt",
    OUTPOST + "MI_Outpost_Ground": "Dirt",
    # 엄폐 블록은 칠한 강철
    OUTPOST + "MI_Outpost_BlockGreen": "Metal",
    OUTPOST + "MI_Outpost_BlockRust": "Metal",
    OUTPOST + "MI_Outpost_BlockBlue": "Metal",
    TRENCH + "Ind_Storage_Barrel_Metal_Rust_01/Materials/MI_Ind_Storage_Barrel_Metal_Rust_01": "Metal",
    TRENCH + "Mil_Trench_Barrier_Sandbag_Canvas_01/Materials/MI_Mil_Trench_Barrier_Sandbag_Canvas_01": "Sandbag",
    TRENCH + "Mil_Trench_Barrier_Sandbag_Canvas_02/Materials/MI_Mil_Trench_Barrier_Sandbag_Canvas_02": "Sandbag",
    TRENCH + "Mil_Trench_Barrier_Sandbag_Canvas_Round_01/Materials/MI_Mil_Trench_Barrier_Sandbag_Canvas_Round_01": "Sandbag",
    TRENCH + "Mil_Trench_Barrier_Sandbag_Canvas_Square_01/Materials/MI_Mil_Trench_Barrier_Sandbag_Canvas_Square_01": "Sandbag",
    TRENCH + "Mil_Trench_Equipment_Sandbag_Canvas_Stack_01/Materials/MI_Mil_Trench_Equipment_Sandbag_Canvas_Stack_01": "Sandbag",
    TRENCH + "Mil_Trench_Storage_Crate_Wood_M_01/Materials/MI_Mil_Trench_Storage_Crate_Wood_M_01": "Wood",
    TRENCH + "Mil_Trench_Equipment_Obstacle_Wood_01/Materials/MI_Mil_Trench_Equipment_Obstacle_Wood_01": "Wood",
    TRENCH + "Mil_Trench_Emplacement_Logs_Wood/Materials/MI_Mil_Trench_Emplacement_Logs_Wood": "Wood",
    TRENCH + "Mil_Trench_Tree_Burnt_01/Materials/MI_Mil_Trench_Tree_Burnt_01": "Wood",
    TRENCH + "Mil_Trench_Tree_Burnt_03/Materials/MI_Mil_Trench_Tree_Burnt_03": "Wood",
    TRENCH + "Mil_Trench_Wire_Barbed_Set/Materials/MI_Mil_Trench_Wire_Barbed_Set": "Metal",
    TRENCH + "Mil_Trench_Equipment_Stake_Metal_Rusted_01/Materials/MI_Mil_Trench_Equipment_Stake_Metal_Rusted_01": "Metal",
    TRENCH + "Mil_Trench_Storage_Box_Metal_Rusted/Materials/MI_Mil_Trench_Storage_Box_Metal_Rusted": "Metal",
    OUTPOST + "MI_Outpost_FarGround": "Dirt",
    # Trim · Window · 바위 조각은 Default(콘크리트)
}

assets = ue.EditorAssetLibrary
tools = ue.AssetToolsHelpers.get_asset_tools()
physical = {}
for name, index in SURFACES.items():
    path = "%s/PM_%s" % (FOLDER, name)
    material = ue.load_asset(path) if assets.does_asset_exist(path) else tools.create_asset("PM_" + name, FOLDER, ue.PhysicalMaterial, ue.PhysicalMaterialFactoryNew())
    # 이름 붙인 표면은 파이썬에 숨김 열거 값이라 C++ 도우미로 넣는다
    ue.WDSurfaceSettings.set_surface_type(material, index)
    assets.save_loaded_asset(material, False)
    physical[name] = material

for path, surface in MATERIALS.items():
    material = ue.load_asset(path)
    assert material, path
    # 머티리얼 인스턴스는 bOverridePhysMaterial을 켜야 PhysMaterial을 쓴다(아니면 부모 것)
    if material.get_editor_property("phys_material") != physical[surface] or not material.get_editor_property("override_phys_material"):
        material.set_editor_property("override_phys_material", True)
        material.set_editor_property("phys_material", physical[surface])
        assets.save_loaded_asset(material, False)
    ue.log("Surface %s -> %s" % (path.rsplit("/", 1)[-1], surface))
ue.log("Physical materials done: %d materials" % len(MATERIALS))

"""워든을 현대 장비로 바꾼다(에디터 콘솔 `py "<이 파일>"`). 다시 돌려도 된다.

  얼음벽 → 바리게이트   BP_Barricade: 칸마다 SM_BarricadePanel, 밑동 모래주머니(MilitaryTrench), 금속 파편
  냉기 구체 → 철조망    BP_SlowZone_RazorWire: 바닥에 철조망 뭉치, 냉기 입자 없음, 흙빛 바닥 표시. 투사체는 통(SM_WireCanister)
  치유 → 구급상자       BP_Ability_MedKit 손에 SM_MedKit
  부활 → 제세동기       BP_Ability_Defibrillator 손에 SM_Defibrillator

재질은 M_TacticalGear 하나(Color · Roughness · Metallic, 커스텀 프리미티브 데이터 0번 Damage만큼 칠이 벗겨지고 긁힘)와
색만 다른 인스턴스들. 메시는 make_warden_meshes.py가 만든 OBJ. 이름(번역 키)은 MCP set_properties로 따로 넣는다.
"""
import os
import unreal as ue

HERE = os.path.dirname(os.path.abspath(__file__))
FOLDER = "/Game/Blueprints/Abilities"
GEAR = "/Game/Materials/Gear"
assets = ue.EditorAssetLibrary
tools = ue.AssetToolsHelpers.get_asset_tools()
mel = ue.MaterialEditingLibrary
saved = []


def import_mesh(name):
    task = ue.AssetImportTask()
    task.filename = os.path.join(HERE, name + ".obj")
    task.destination_path = FOLDER
    task.destination_name = name
    task.automated = True
    task.replace_existing = True
    task.save = True
    tools.import_asset_tasks([task])
    mesh = ue.load_asset(FOLDER + "/" + name)
    saved.append(FOLDER + "/" + name)
    return mesh


def build_master():
    path = GEAR + "/M_TacticalGear"
    if assets.does_asset_exist(path):
        mat = ue.load_asset(path)
        mel.delete_all_material_expressions(mat)
    else:
        mat = tools.create_asset("M_TacticalGear", GEAR, ue.Material, ue.MaterialFactoryNew())
    nodes = {}

    def node(name, cls, x, y, **props):
        e = mel.create_material_expression(mat, cls, x, y)
        for k, v in props.items():
            e.set_editor_property(k, v)
        nodes[name] = e
        return e

    def link(a, b, b_in=""):
        if not mel.connect_material_expressions(nodes[a], "", nodes[b], b_in):
            ue.log_warning("TacticalGear link failed: %s -> %s.%s" % (a, b, b_in))

    node("Color", ue.MaterialExpressionVectorParameter, -900, -200, parameter_name="Color", default_value=ue.LinearColor(0.2, 0.22, 0.13, 1))
    node("Rough", ue.MaterialExpressionScalarParameter, -900, 300, parameter_name="Roughness", default_value=0.7)
    node("Metal", ue.MaterialExpressionScalarParameter, -900, 400, parameter_name="Metallic", default_value=0.3)
    node("BaseWear", ue.MaterialExpressionScalarParameter, -1300, 150, parameter_name="Wear", default_value=0.15)
    node("Damage", ue.MaterialExpressionScalarParameter, -1300, 250, parameter_name="Damage", default_value=0.0,
         use_custom_primitive_data=True, primitive_data_index=0)
    # 칠이 벗겨진 곳: 노이즈가 문턱(1 - 마모 - 맞은 정도)을 넘는 곳. 맞을수록 넓어진다
    node("WP", ue.MaterialExpressionWorldPosition, -1500, 0)
    node("Freq", ue.MaterialExpressionConstant, -1500, 80, r=0.15)
    node("Pos", ue.MaterialExpressionMultiply, -1300, 0)
    link("WP", "Pos", "A"); link("Freq", "Pos", "B")
    node("Noise", ue.MaterialExpressionNoise, -1100, 0, scale=1.0, levels=4, output_min=0.0, output_max=1.0,
         noise_function=ue.NoiseFunction.NOISEFUNCTION_GRADIENT_ALU)
    link("Pos", "Noise")
    node("DamageScale", ue.MaterialExpressionConstant, -1300, 330, r=0.55)
    node("DamageWear", ue.MaterialExpressionMultiply, -1100, 250)
    link("Damage", "DamageWear", "A"); link("DamageScale", "DamageWear", "B")
    node("WearSum", ue.MaterialExpressionAdd, -950, 180)
    link("BaseWear", "WearSum", "A"); link("DamageWear", "WearSum", "B")
    node("Edge", ue.MaterialExpressionOneMinus, -800, 180)
    link("WearSum", "Edge")
    node("Over", ue.MaterialExpressionSubtract, -700, 50)
    link("Noise", "Over", "A"); link("Edge", "Over", "B")
    node("Sharp", ue.MaterialExpressionConstant, -700, 150, r=12.0)
    node("MaskRaw", ue.MaterialExpressionMultiply, -550, 50)
    link("Over", "MaskRaw", "A"); link("Sharp", "MaskRaw", "B")
    node("Mask", ue.MaterialExpressionSaturate, -420, 50)
    link("MaskRaw", "Mask")
    node("Bare", ue.MaterialExpressionConstant3Vector, -550, -100, constant=ue.LinearColor(0.3, 0.29, 0.27, 1))
    node("BaseColor", ue.MaterialExpressionLinearInterpolate, -250, -150)
    link("Color", "BaseColor", "A"); link("Bare", "BaseColor", "B"); link("Mask", "BaseColor", "Alpha")
    node("One", ue.MaterialExpressionConstant, -550, 450, r=0.9)
    node("Metallic", ue.MaterialExpressionLinearInterpolate, -250, 400)
    link("Metal", "Metallic", "A"); link("One", "Metallic", "B"); link("Mask", "Metallic", "Alpha")
    node("BareRough", ue.MaterialExpressionConstant, -550, 300, r=0.45)
    node("Roughness", ue.MaterialExpressionLinearInterpolate, -250, 250)
    link("Rough", "Roughness", "A"); link("BareRough", "Roughness", "B"); link("Mask", "Roughness", "Alpha")
    mel.connect_material_property(nodes["BaseColor"], "", ue.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(nodes["Metallic"], "", ue.MaterialProperty.MP_METALLIC)
    mel.connect_material_property(nodes["Roughness"], "", ue.MaterialProperty.MP_ROUGHNESS)
    mel.recompile_material(mat)
    saved.append(path)
    return mat


def instance(master, name, color, rough, metal, wear=0.15):
    path = GEAR + "/" + name
    mi = ue.load_asset(path) if assets.does_asset_exist(path) else tools.create_asset(
        name, GEAR, ue.MaterialInstanceConstant, ue.MaterialInstanceConstantFactoryNew())
    mi.set_editor_property("parent", master)
    mel.set_material_instance_vector_parameter_value(mi, "Color", ue.LinearColor(color[0], color[1], color[2], 1))
    mel.set_material_instance_scalar_parameter_value(mi, "Roughness", rough)
    mel.set_material_instance_scalar_parameter_value(mi, "Metallic", metal)
    mel.set_material_instance_scalar_parameter_value(mi, "Wear", wear)
    saved.append(path)
    return mi


def rename(old, new):
    """기존 BP 이름을 바꾼다. 이미 바뀌었으면 그대로. 참조는 끝에 리다이렉터를 정리해 고친다."""
    if assets.does_asset_exist(FOLDER + "/" + new):
        return ue.load_asset(FOLDER + "/" + new)
    assets.rename_asset(FOLDER + "/" + old, FOLDER + "/" + new)
    return ue.load_asset(FOLDER + "/" + new)


def defaults(bp):
    return ue.get_default_object(bp.generated_class())


def set_mesh_materials(mesh, materials):
    for index, mat in enumerate(materials):
        mesh.set_material(index, mat)


master = build_master()
olive = instance(master, "MI_Gear_Olive", (0.055, 0.065, 0.035), 0.7, 0.3, 0.06)
steel = instance(master, "MI_Gear_DarkSteel", (0.05, 0.05, 0.05), 0.5, 0.8, 0.25)
glass = instance(master, "MI_Gear_Glass", (0.01, 0.015, 0.02), 0.08, 0.0, 0.0)
red = instance(master, "MI_Gear_MedRed", (0.42, 0.03, 0.02), 0.55, 0.0, 0.05)
white = instance(master, "MI_Gear_White", (0.75, 0.75, 0.72), 0.5, 0.0, 0.05)
black = instance(master, "MI_Gear_Black", (0.015, 0.015, 0.015), 0.6, 0.1, 0.05)
amber = instance(master, "MI_Gear_Screen", (0.05, 0.3, 0.12), 0.1, 0.0, 0.0)

panel = import_mesh("SM_BarricadePanel")
set_mesh_materials(panel, [olive, steel, glass])
medkit = import_mesh("SM_MedKit")
set_mesh_materials(medkit, [red, white, black])
defib = import_mesh("SM_Defibrillator")
set_mesh_materials(defib, [steel, amber, black])
canister = import_mesh("SM_WireCanister")
set_mesh_materials(canister, [olive, black])

# C 바리게이트
wall = rename("BP_IceWall", "BP_Barricade")
cdo = defaults(wall)
cdo.set_editor_property("segment_look_mesh", panel)
cdo.set_editor_property("base_dressing_mesh", ue.load_asset("/Game/MilitaryTrench/Assets/3D/Mil_Trench_Barrier_Sandbag_Canvas_01/StaticMeshes/SM_Mil_Trench_Barrier_Sandbag_Canvas_01"))
cdo.set_editor_property("shard_mesh", None)
cdo.set_editor_property("break_effect", ue.load_asset("/Game/Realistic_Starter_VFX_Pack_Vol2/Particles/Destruction/P_Destruction_Metal"))
cdo.get_editor_property("mesh").set_material(0, olive)
rename("BP_Ability_IceWall", "BP_Ability_Barricade")

# Q 철조망
zone = rename("BP_SlowZone_ColdOrb", "BP_SlowZone_RazorWire")
cdo = defaults(zone)
# 2.6m 코일. 팩 재질 그대로면 밝은 모래에 묻혀 안 보여, 어둡게 한 능력 전용 인스턴스를 덮는다(맵 장식은 그대로)
WIRE = "/Game/MilitaryTrench/Assets/3D/Mil_Trench_Wire_Barbed_Set/"
wire_path = GEAR + "/MI_Gear_RazorWire"
wire_mi = ue.load_asset(wire_path) if assets.does_asset_exist(wire_path) else tools.create_asset(
    "MI_Gear_RazorWire", GEAR, ue.MaterialInstanceConstant, ue.MaterialInstanceConstantFactoryNew())
wire_mi.set_editor_property("parent", ue.load_asset(WIRE + "Materials/MI_Mil_Trench_Wire_Barbed_Set"))
mel.set_material_instance_scalar_parameter_value(wire_mi, "Brightness", 0.3)
saved.append(wire_path)
cdo.set_editor_property("dressing_mesh", ue.load_asset(WIRE + "StaticMeshes/SM_Mil_Trench_Wire_Barbed_Set_E"))
cdo.set_editor_property("dressing_count", 5)
cdo.set_editor_property("dressing_scale", 1.25)
cdo.set_editor_property("dressing_material", wire_mi)
cdo.get_editor_property("effect").set_editor_property("asset", None)
decal = cdo.get_editor_property("decal")
decal_material = decal.get_editor_property("decal_material")
if decal_material:
    base = decal_material.get_base_material()
    # 거칠기 · 반사 입력이 비면 기본값(0.5)으로 하늘이 비쳐 바닥이 청록색으로 번들거린다
    if not mel.get_material_property_input_node(base, ue.MaterialProperty.MP_ROUGHNESS):
        for prop, value, y in ((ue.MaterialProperty.MP_ROUGHNESS, 1.0, 300), (ue.MaterialProperty.MP_SPECULAR, 0.0, 400)):
            const = mel.create_material_expression(base, ue.MaterialExpressionConstant, -300, y)
            const.set_editor_property("r", value)
            mel.connect_material_property(const, "", prop)
        mel.recompile_material(base)
        saved.append(base.get_path_name().split(".")[0])
    path = FOLDER + "/MI_SlowZoneDecal_RazorWire"
    mi = ue.load_asset(path) if assets.does_asset_exist(path) else tools.create_asset(
        "MI_SlowZoneDecal_RazorWire", FOLDER, ue.MaterialInstanceConstant, ue.MaterialInstanceConstantFactoryNew())
    mi.set_editor_property("parent", base)
    mel.set_material_instance_vector_parameter_value(mi, "Color", ue.LinearColor(0.22, 0.09, 0.03, 1))
    decal.set_editor_property("decal_material", mi)
    saved.append(path)
projectile = rename("BP_ColdOrbProjectile", "BP_RazorWireProjectile")
cdo = defaults(projectile)
projectile_mesh = cdo.get_editor_property("mesh")
projectile_mesh.set_static_mesh(canister)
projectile_mesh.set_editor_property("relative_scale3d", ue.Vector(1, 1, 1))
projectile_mesh.set_material(0, olive)
projectile_mesh.set_material(1, black)
cdo.get_editor_property("trail").set_editor_property("template", None)
rename("BP_Ability_ColdOrb", "BP_Ability_RazorWire")

# E 구급상자 · X 제세동기: 손에 드는 장치
# 손이 쥐는 자세(펴는 자세면 장치가 숨는다). 위치는 무기 메시 공간(+Y 앞), 긴 축을 앞으로 돌려 손 앞에 쥔다
for old, new, mesh, location in (("BP_Ability_Mend", "BP_Ability_MedKit", medkit, ue.Vector(-2, 20, -9)),
                                 ("BP_Ability_Revive", "BP_Ability_Defibrillator", defib, ue.Vector(-2, 20, -7))):
    bp = rename(old, new)
    cdo = defaults(bp)
    hands = cdo.get_editor_property("first_person_hands")
    hands.set_editor_property("open_hands", False)
    cdo.set_editor_property("first_person_hands", hands)
    for component in ("first_person_device_mesh", "third_person_device_mesh"):
        part = cdo.get_editor_property(component)
        part.set_static_mesh(mesh)
        for index in range(mesh.get_num_sections(0)):
            part.set_material(index, None)
        part.set_editor_property("relative_location", location)
        part.set_editor_property("relative_rotation", ue.Rotator(0, 0, 90))
        part.set_editor_property("relative_scale3d", ue.Vector(0.6, 0.6, 0.6))

for name in ("BP_Barricade", "BP_Ability_Barricade", "BP_SlowZone_RazorWire", "BP_RazorWireProjectile", "BP_Ability_RazorWire",
             "BP_Ability_MedKit", "BP_Ability_Defibrillator"):
    bp = ue.load_asset(FOLDER + "/" + name)
    ue.BlueprintEditorLibrary.compile_blueprint(bp)
    saved.append(FOLDER + "/" + name)

# 이름을 바꾸며 남은 리다이렉터를 정리해 참조(요원 데이터 등)가 새 이름을 가리키게 한다
redirectors = [a.get_asset() for a in ue.AssetRegistryHelpers.get_asset_registry().get_assets_by_path("/Game", recursive=True)
               if a.asset_class_path.asset_name == "ObjectRedirector"]
if redirectors:
    tools.fixup_referencers(redirectors)
for path in saved:
    assets.save_asset(path, only_if_is_dirty=False)
ue.log("Warden assets built: " + ", ".join(p.split("/")[-1] for p in saved))

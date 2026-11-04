"""볼트를 현대 장비로 바꾼다(에디터 콘솔 `py "<이 파일>"`). 다시 돌려도 된다.

  번개 발판 → 가스 발판      BP_Ability_GasPad → BP_GasPad: SM_GasPad 판, 튕길 때 바닥 흙먼지가 뿜어짐(P_Explosion_Smoke)
  번개 섬광 → 섬광탄         BP_Ability_Flashbang · BP_FlashbangProjectile: 번개 없음(BP_LightningFlashBolt 삭제), 손 · 탄 모양 SM_Flashbang
  섬전 질주 → 돌파 대시      BP_Ability_BreachDash → BP_DashTrail: 흔적은 바닥의 붉은 감지선(BP_SensorLine, 곧은 선)
  전류 폭주 → 아드레날린     BP_Ability_Adrenaline: 즉시 사용이라 손에 드는 모양 없음, 몸 번개 없음(코드에서 뺌)

메시는 make_volt_meshes.py가 만든 OBJ(SM_GasPad · SM_Flashbang), 재질은 워든이 만든 M_TacticalGear 인스턴스. 아이콘은 ../SkillIcons/make_icons.py.
이름(번역 키)은 MCP set_properties로 따로 넣는다.
"""
import os
import unreal as ue

HERE = os.path.dirname(os.path.abspath(__file__))
FOLDER = "/Game/Blueprints/Abilities"
GEAR = "/Game/Materials/Gear"
ICONS = "/Game/UI/SkillIcons"
# P_Steam_A는 크기를 키워도 거의 안 보여서 흙먼지 구름을 쓴다
DUST = "/Game/Realistic_Starter_VFX_Pack_Vol2/Particles/Explosion/P_Explosion_Smoke"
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
    saved.append(FOLDER + "/" + name)
    return ue.load_asset(FOLDER + "/" + name)


def import_icon(name):
    task = ue.AssetImportTask()
    task.filename = os.path.join(os.path.dirname(HERE), "SkillIcons", name + ".png")
    task.destination_path = ICONS
    task.destination_name = name
    task.automated = True
    task.replace_existing = True
    tools.import_asset_tasks([task])
    texture = ue.load_asset(ICONS + "/" + name)
    texture.set_editor_property("lod_group", ue.TextureGroup.TEXTUREGROUP_UI)
    texture.set_editor_property("compression_settings", ue.TextureCompressionSettings.TC_EDITOR_ICON)
    texture.set_editor_property("mip_gen_settings", ue.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    saved.append(ICONS + "/" + name)
    return texture


def instance(parent, name, vectors, scalars):
    path = GEAR + "/" + name
    mi = ue.load_asset(path) if assets.does_asset_exist(path) else tools.create_asset(
        name, GEAR, ue.MaterialInstanceConstant, ue.MaterialInstanceConstantFactoryNew())
    mi.set_editor_property("parent", parent)
    for key, c in vectors.items():
        mel.set_material_instance_vector_parameter_value(mi, key, ue.LinearColor(c[0], c[1], c[2], 1))
    for key, v in scalars.items():
        mel.set_material_instance_scalar_parameter_value(mi, key, v)
    saved.append(path)
    return mi


def rename(old, new):
    """기존 BP 이름을 바꾼다. 이미 바뀌었으면 그대로. 참조는 끝에 리다이렉터를 정리해 고친다."""
    if not assets.does_asset_exist(FOLDER + "/" + new):
        assets.rename_asset(FOLDER + "/" + old, FOLDER + "/" + new)
    saved.append(FOLDER + "/" + new)
    return ue.load_asset(FOLDER + "/" + new)


def child_blueprint(name, parent_class):
    path = FOLDER + "/" + name
    if not assets.does_asset_exist(path):
        factory = ue.BlueprintFactory()
        factory.set_editor_property("parent_class", parent_class)
        tools.create_asset(name, FOLDER, ue.Blueprint, factory)
    saved.append(path)
    return ue.load_asset(path)


def defaults(bp):
    return ue.get_default_object(bp.generated_class())


def hold(cdo, mesh, location, scale, rotation):
    """손이 쥐는 자세로 장치를 든다. 위치는 무기 메시 공간(+Y 앞). Rotator는 (roll, pitch, yaw) 순."""
    hands = cdo.get_editor_property("first_person_hands")
    hands.set_editor_property("open_hands", False)
    cdo.set_editor_property("first_person_hands", hands)
    for component in ("first_person_device_mesh", "third_person_device_mesh"):
        part = cdo.get_editor_property(component)
        part.set_static_mesh(mesh)
        for index in range(mesh.get_num_sections(0)):
            part.set_material(index, None)
        part.set_editor_property("relative_location", location)
        part.set_editor_property("relative_rotation", rotation)
        part.set_editor_property("relative_scale3d", ue.Vector(scale, scale, scale))


def grenade_look(weapon_cdo, projectile_cdo, mesh):
    """손에 든 수류탄과 날아가는 탄을 같은 메시로(실제 크기). 위치는 원래 수류탄 값 그대로."""
    parts = [weapon_cdo.get_editor_property("first_person_grenade_mesh"), weapon_cdo.get_editor_property("third_person_grenade_mesh"),
             projectile_cdo.get_editor_property("mesh")]
    for part in parts:
        part.set_static_mesh(mesh)
        for index in range(mesh.get_num_sections(0)):
            part.set_material(index, None)
    # 1인칭 손은 카메라에 가까워 실제 크기면 커 보인다
    parts[0].set_editor_property("relative_scale3d", ue.Vector(0.75, 0.75, 0.75))


master = ue.load_asset(GEAR + "/M_TacticalGear")
glow = ue.load_asset(FOLDER + "/M_Lightning")
steel = ue.load_asset(GEAR + "/MI_Gear_DarkSteel")
black = ue.load_asset(GEAR + "/MI_Gear_Black")
hazard = instance(master, "MI_Gear_Hazard", {"Color": (0.55, 0.38, 0.02)}, {"Roughness": 0.6, "Metallic": 0.0, "Wear": 0.3})
amber = instance(glow, "MI_Glow_Amber", {"Color": (1.0, 0.45, 0.05)}, {"Intensity": 6.0})
laser = instance(glow, "MI_Glow_SensorRed", {"Color": (1.0, 0.06, 0.03)}, {"Intensity": 12.0})

pad_mesh = import_mesh("SM_GasPad")
for index, mat in enumerate((steel, black, amber, hazard)):
    pad_mesh.set_material(index, mat)
flash_mesh = import_mesh("SM_Flashbang")
for index, mat in enumerate((steel, black, ue.load_asset(GEAR + "/MI_Gear_White"))):
    flash_mesh.set_material(index, mat)

icons = {name: import_icon("T_SkillIcon_Volt_" + name) for name in ("GasPad", "Flashbang", "BreachDash", "Adrenaline")}

# C 가스 발판
pad = child_blueprint("BP_GasPad", ue.WDLaunchPad)
cdo = defaults(pad)
plate = cdo.get_editor_property("plate")
plate.set_static_mesh(pad_mesh)
for index in range(4):
    plate.set_material(index, None)
plate.set_editor_property("relative_location", ue.Vector(0, 0, 0))
plate.set_editor_property("relative_scale3d", ue.Vector(1, 1, 1))
plate.set_editor_property("cast_shadow", True)
# 바닥 데칼(자갈 무늬)이 판 위에 비치지 않게
plate.set_editor_property("receives_decals", False)
cdo.set_editor_property("launch_effect", ue.load_asset(DUST))
cdo.set_editor_property("launch_effect_scale", 0.7)
device = rename("BP_Ability_LightningPad", "BP_Ability_GasPad")
cdo = defaults(device)
cdo.set_editor_property("pad_class", pad.generated_class())
cdo.set_editor_property("icon", icons["GasPad"])
# 주먹이 판 가장자리를 쥐고 앞면이 보이게 기울인다
hold(cdo, pad_mesh, ue.Vector(-1, 24, -6), 0.16, ue.Rotator(-60, 0, 0))

# Q 섬광탄
flash_projectile = rename("BP_LightningFlashProjectile", "BP_FlashbangProjectile")
flash = rename("BP_Ability_LightningFlash", "BP_Ability_Flashbang")
defaults(flash).set_editor_property("icon", icons["Flashbang"])
grenade_look(defaults(flash), defaults(flash_projectile), flash_mesh)

# E 돌파 대시: 곧은 붉은 감지선
line = child_blueprint("BP_SensorLine", ue.WDLightningBolt)
cdo = defaults(line)
cdo.set_editor_property("jitter", 0.0)
cdo.set_editor_property("segment_length", 200.0)
cdo.set_editor_property("thickness", 1.2)
cdo.set_editor_property("color", ue.LinearColor(1.0, 0.06, 0.03, 1))
cdo.set_editor_property("glow_intensity", 12.0)
cdo.set_editor_property("light_intensity", 0.0)
trail = child_blueprint("BP_DashTrail", ue.WDRevealTrail)
defaults(trail).set_editor_property("bolt_class", line.generated_class())
dash = rename("BP_Ability_Thruster", "BP_Ability_BreachDash")
cdo = defaults(dash)
cdo.set_editor_property("trail_class", trail.generated_class())
cdo.set_editor_property("icon", icons["BreachDash"])

# X 아드레날린
shot = rename("BP_Ability_Surge", "BP_Ability_Adrenaline")
cdo = defaults(shot)
cdo.set_editor_property("icon", icons["Adrenaline"])
# 예전에 넣었던 주사기 모양을 네이티브 기본값으로 되돌린다
native = ue.get_default_object(ue.WDSurgeDevice)
for component in ("first_person_device_mesh", "third_person_device_mesh"):
    part, base = cdo.get_editor_property(component), native.get_editor_property(component)
    part.set_static_mesh(base.get_editor_property("static_mesh"))
    for key in ("relative_location", "relative_rotation", "relative_scale3d"):
        part.set_editor_property(key, base.get_editor_property(key))

for name in ("BP_GasPad", "BP_Ability_GasPad", "BP_FlashbangProjectile", "BP_Ability_Flashbang", "BP_SensorLine", "BP_DashTrail",
             "BP_Ability_BreachDash", "BP_Ability_Adrenaline"):
    ue.BlueprintEditorLibrary.compile_blueprint(ue.load_asset(FOLDER + "/" + name))

# 이름을 바꾸며 남은 리다이렉터를 정리해 참조(요원 데이터 · 상점 목록 등)가 새 이름을 가리키게 한다
redirectors = [a.get_asset() for a in ue.AssetRegistryHelpers.get_asset_registry().get_assets_by_path("/Game", recursive=True)
               if a.asset_class_path.asset_name == "ObjectRedirector"]
if redirectors:
    tools.fixup_referencers(redirectors)
for path in saved:
    assets.save_asset(path, only_if_is_dirty=False)

# 옛 번개 에셋: 아무도 안 쓰면 지운다
for old in (FOLDER + "/BP_LightningFlashBolt", FOLDER + "/SM_AutoInjector", GEAR + "/MI_Gear_SafetyOrange", ICONS + "/T_SkillIcon_Volt_LightningPad", ICONS + "/T_SkillIcon_Volt_LightningFlash",
            ICONS + "/T_SkillIcon_Volt_ThunderDash", ICONS + "/T_SkillIcon_Volt_Surge"):
    if assets.does_asset_exist(old):
        users = [u for u in assets.find_package_referencers_for_asset(old, False) if u != old]
        if users:
            ue.log_warning("Volt: %s still used by %s" % (old, users))
        else:
            assets.delete_asset(old)
ue.log("Volt assets built: " + ", ".join(p.split("/")[-1] for p in saved))

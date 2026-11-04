"""아틀라스를 현대 장비로 바꾼다(에디터 콘솔 `py "<이 파일>"`). 다시 돌려도 된다.

  안개 걸음 → 연막 잠행      BP_Ability_SmokeStealth: 즉시 사용, 자기 연막 안에서 빠르고 발소리 없음(AWDSmokeStealthDevice)
  가림 구체 → 최루탄         BP_Ability_TearGas · BP_TearGasProjectile: 손 · 탄 모양 SM_TearGasCanister, 남는 가스(NS_SmokeGrenade 축소)
  안개 구체 → 연막 투하      BP_Ability_SmokeDrop: 지도에서 고른 곳에 연막(동작 그대로)
  짙은 안개 → 전파 방해기    BP_Ability_Jammer → BP_JamZone: 가운데 SM_Jammer, 경계는 붉은 띠가 흐르는 반투명 원기둥(M_JamZone)

메시는 make_atlas_meshes.py가 만든 OBJ, 재질은 워든 · 볼트가 만든 M_TacticalGear · M_Lightning 인스턴스. 아이콘은 ../SkillIcons/make_icons.py.
이름(번역 키)은 MCP set_properties로 따로 넣는다.
"""
import os
import unreal as ue

HERE = os.path.dirname(os.path.abspath(__file__))
FOLDER = "/Game/Blueprints/Abilities"
GEAR = "/Game/Materials/Gear"
ICONS = "/Game/UI/SkillIcons"
ABILITY_MATERIALS = "/Game/Materials/Abilities"
GAS = "/Game/FX/NS_SmokeGrenade"
assets = ue.EditorAssetLibrary
tools = ue.AssetToolsHelpers.get_asset_tools()
mel = ue.MaterialEditingLibrary
saved = []


def import_mesh(name, materials):
    task = ue.AssetImportTask()
    task.filename = os.path.join(HERE, name + ".obj")
    task.destination_path = FOLDER
    task.destination_name = name
    task.automated = True
    task.replace_existing = True
    task.save = True
    tools.import_asset_tasks([task])
    mesh = ue.load_asset(FOLDER + "/" + name)
    for index, mat in enumerate(materials):
        mesh.set_material(index, mat)
    saved.append(FOLDER + "/" + name)
    return mesh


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


def rename(old, new):
    """기존 BP 이름을 바꾼다. 이미 바뀌었으면 그대로. 참조는 끝에 리다이렉터를 정리해 고친다."""
    if not assets.does_asset_exist(FOLDER + "/" + new):
        assets.rename_asset(FOLDER + "/" + old, FOLDER + "/" + new)
    saved.append(FOLDER + "/" + new)
    return ue.load_asset(FOLDER + "/" + new)


def defaults(bp):
    return ue.get_default_object(bp.generated_class())


def native_device_meshes(cdo, native_class):
    """복제해 온 BP에 남은 손 모양을 네이티브 기본값으로 되돌린다(즉시 사용 장치는 손에 들지 않음)."""
    native = ue.get_default_object(native_class)
    for component in ("first_person_device_mesh", "third_person_device_mesh"):
        part, base = cdo.get_editor_property(component), native.get_editor_property(component)
        part.set_static_mesh(base.get_editor_property("static_mesh"))
        for key in ("relative_location", "relative_rotation", "relative_scale3d"):
            part.set_editor_property(key, base.get_editor_property(key))


def hold(cdo, mesh, location, scale, rotation):
    """손이 쥐는 자세로 장치를 든다. 위치는 무기 메시 공간(+Y 앞)."""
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


def connect(a, a_out, b, b_in):
    # 연결 실패는 조용히 넘어가므로 확인한다(AIWorkNotes)
    if not mel.connect_material_expressions(a, a_out, b, b_in):
        ue.log_error("Atlas: material connect failed %s.%s -> %s.%s" % (a.get_name(), a_out, b.get_name(), b_in))


def jam_material():
    """반투명 · 양면 · 언릿. 옅은 붉은 막 위로 가로 띠가 위로 흐르고, 가장자리(프레넬)는 진하고, 벽 · 바닥 닿는 곳은 옅다."""
    path = ABILITY_MATERIALS + "/M_JamZone"
    if assets.does_asset_exist(path):
        material = ue.load_asset(path)
        mel.delete_all_material_expressions(material)
    else:
        material = tools.create_asset("M_JamZone", ABILITY_MATERIALS, ue.Material, ue.MaterialFactoryNew())
    material.set_editor_property("blend_mode", ue.BlendMode.BLEND_TRANSLUCENT)
    material.set_editor_property("shading_model", ue.MaterialShadingModel.MSM_UNLIT)
    material.set_editor_property("two_sided", True)

    def node(cls, x, y):
        return mel.create_material_expression(material, cls, x, y)

    colour = node(ue.MaterialExpressionConstant3Vector, -400, -200)
    colour.set_editor_property("constant", ue.LinearColor(0.9, 0.12, 0.06, 1.0))
    mel.connect_material_property(colour, "", ue.MaterialProperty.MP_EMISSIVE_COLOR)

    # 띠: sin(높이 / 40cm + 시간) → 0~1 → 6제곱으로 가늘게
    world = node(ue.MaterialExpressionWorldPosition, -1600, 200)
    height = node(ue.MaterialExpressionComponentMask, -1450, 200)
    height.set_editor_property("r", False)
    height.set_editor_property("g", False)
    height.set_editor_property("b", True)
    connect(world, "", height, "")
    spacing = node(ue.MaterialExpressionDivide, -1300, 200)
    spacing.set_editor_property("const_b", 40.0)
    connect(height, "", spacing, "A")
    time = node(ue.MaterialExpressionTime, -1450, 350)
    speed = node(ue.MaterialExpressionMultiply, -1300, 350)
    speed.set_editor_property("const_b", -1.5)
    connect(time, "", speed, "A")
    phase = node(ue.MaterialExpressionAdd, -1150, 250)
    connect(spacing, "", phase, "A")
    connect(speed, "", phase, "B")
    wave = node(ue.MaterialExpressionSine, -1000, 250)
    connect(phase, "", wave, "")
    half = node(ue.MaterialExpressionMultiply, -850, 250)
    half.set_editor_property("const_b", 0.5)
    connect(wave, "", half, "A")
    lift = node(ue.MaterialExpressionAdd, -700, 250)
    lift.set_editor_property("const_b", 0.5)
    connect(half, "", lift, "A")
    thin = node(ue.MaterialExpressionPower, -550, 250)
    thin.set_editor_property("const_exponent", 6.0)
    connect(lift, "", thin, "Base")
    band = node(ue.MaterialExpressionMultiply, -400, 250)
    band.set_editor_property("const_b", 0.12)
    connect(thin, "", band, "A")

    rim = node(ue.MaterialExpressionFresnel, -550, 450)
    rim.set_editor_property("exponent", 3.0)
    rim_strength = node(ue.MaterialExpressionMultiply, -400, 450)
    rim_strength.set_editor_property("const_b", 0.25)
    connect(rim, "", rim_strength, "A")

    base = node(ue.MaterialExpressionAdd, -250, 300)
    connect(band, "", base, "A")
    connect(rim_strength, "", base, "B")
    film = node(ue.MaterialExpressionAdd, -100, 300)
    film.set_editor_property("const_b", 0.03)
    connect(base, "", film, "A")
    fade = node(ue.MaterialExpressionDepthFade, 50, 300)
    fade.set_editor_property("fade_distance_default", 150.0)
    connect(film, "", fade, "Opacity")
    mel.connect_material_property(fade, "", ue.MaterialProperty.MP_OPACITY)
    mel.recompile_material(material)
    saved.append(path)
    return material


steel = ue.load_asset(GEAR + "/MI_Gear_DarkSteel")
olive = ue.load_asset(GEAR + "/MI_Gear_Olive")
black = ue.load_asset(GEAR + "/MI_Gear_Black")
hazard = ue.load_asset(GEAR + "/MI_Gear_Hazard")
red = ue.load_asset(GEAR + "/MI_Glow_SensorRed")

jammer_mesh = import_mesh("SM_Jammer", (olive, black, red))
canister_mesh = import_mesh("SM_TearGasCanister", (olive, black, hazard))
icons = {name: import_icon("T_SkillIcon_Atlas_" + name) for name in ("SmokeStealth", "TearGas", "SmokeDrop", "Jammer")}

# C 연막 잠행: 즉시 사용. 옛 안개 걸음 BP의 시전 1초 · 손 모양을 지운다
stealth = rename("BP_Ability_FogStep", "BP_Ability_SmokeStealth")
cdo = defaults(stealth)
cdo.set_editor_property("icon", icons["SmokeStealth"])
cdo.set_editor_property("use_at_once", True)
cdo.set_editor_property("cast_time", 0.0)
cdo.set_editor_property("cast_move_speed_scale", 1.0)
native_device_meshes(cdo, ue.WDSmokeStealthDevice)

# Q 최루탄: 날아가는 통, 터진 자리에 남는 가스
projectile = rename("BP_NearsightProjectile", "BP_TearGasProjectile")
cdo = defaults(projectile)
cdo.set_editor_property("gas_effect", ue.load_asset(GAS))
cdo.set_editor_property("gas_effect_scale", 0.55)
cdo.set_editor_property("detonation_effect", None)
tear = rename("BP_Ability_BlindOrb", "BP_Ability_TearGas")
cdo = defaults(tear)
cdo.set_editor_property("icon", icons["TearGas"])
cdo.set_editor_property("projectile_class", projectile.generated_class())
grenade_look(cdo, defaults(projectile), canister_mesh)

# E 연막 투하
drop = rename("BP_Ability_FogOrb", "BP_Ability_SmokeDrop")
defaults(drop).set_editor_property("icon", icons["SmokeDrop"])

# X 전파 방해기: 가운데 장비 + 붉은 경계
zone = rename("BP_FogZone", "BP_JamZone")
cdo = defaults(zone)
cdo.get_editor_property("volume").set_material(0, jam_material())
device = cdo.get_editor_property("device_mesh")
device.set_static_mesh(jammer_mesh)
device.set_editor_property("relative_scale3d", ue.Vector(1.3, 1.3, 1.3))
jammer = rename("BP_Ability_DenseFog", "BP_Ability_Jammer")
cdo = defaults(jammer)
cdo.set_editor_property("icon", icons["Jammer"])
cdo.set_editor_property("zone_class", zone.generated_class())
# 상자 손잡이를 쥐고 앞으로 내민다
hold(cdo, jammer_mesh, ue.Vector(-2, 22, -12), 0.4, ue.Rotator(roll=0, pitch=0, yaw=90))

for name in ("BP_Ability_SmokeStealth", "BP_TearGasProjectile", "BP_Ability_TearGas", "BP_Ability_SmokeDrop", "BP_JamZone", "BP_Ability_Jammer"):
    ue.BlueprintEditorLibrary.compile_blueprint(ue.load_asset(FOLDER + "/" + name))

# 이름을 바꾸며 남은 리다이렉터를 정리해 참조(요원 데이터 · 상점 목록 등)가 새 이름을 가리키게 한다
redirectors = [a.get_asset() for a in ue.AssetRegistryHelpers.get_asset_registry().get_assets_by_path("/Game", recursive=True)
               if a.asset_class_path.asset_name == "ObjectRedirector"]
if redirectors:
    tools.fixup_referencers(redirectors)
saved.append("/Game/Data/Agents/DA_Agent_Strategist")
for path in saved:
    assets.save_asset(path, only_if_is_dirty=False)

# 옛 안개 에셋: 아무도 안 쓰면 지운다(git이 추적하는 파일은 디스크에 남을 수 있어 git rm으로 확인)
for old in (ABILITY_MATERIALS + "/M_FogZone", ICONS + "/T_SkillIcon_Atlas_FogStep", ICONS + "/T_SkillIcon_Atlas_BlindOrb",
            ICONS + "/T_SkillIcon_Atlas_FogOrb", ICONS + "/T_SkillIcon_Atlas_DenseFog"):
    if assets.does_asset_exist(old):
        users = [u for u in assets.find_package_referencers_for_asset(old, False) if u != old]
        if users:
            ue.log_warning("Atlas: %s still used by %s" % (old, users))
        else:
            assets.delete_asset(old)
ue.log("Atlas assets built: " + ", ".join(p.split("/")[-1] for p in saved))

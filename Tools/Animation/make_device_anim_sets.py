"""손에 드는 장치 능력의 3인칭 자세 세트를 만들고 능력 BP에 넣는다(에디터 · 커맨드릿). 다시 돌려도 된다.

세트가 없으면 맨손 이동 위에 절차적으로 쥔 모양이라 장치가 허리춤에서 흔들린다. 장치는 권총처럼 몸 앞에 들고
(권총 대기 · 이동 · 앉기 · 꺼내기), 쓰는 동작만 장치마다 다르다:
  DA_ThirdPersonAnims_Device        누르기(권총 발사의 작은 밀기)  구급상자 · 연막 투하(지도에서 고름)
  DA_ThirdPersonAnims_DeviceToss    아래로 던져 놓기(수류탄 던지기)  바리게이트 · 가스 발판 · 방해기
  DA_ThirdPersonAnims_DeviceThrust  앞으로 내밀기(권총 치기)        제세동기 충격
즉시 사용 장치(손에 안 듦)와 던지는 능력(수류탄 세트)은 건드리지 않는다.
"""
import unreal as ue

FOLDER = "/Game/Data/Animations"
ACTIONS = "/Game/Characters/Heroes/Mannequin/Animations/Actions/"
ABILITIES = "/Game/Blueprints/Abilities/"
assets = ue.EditorAssetLibrary

# 세트 이름 → (사용 클립, 클립이 손을 움직이는지)
SETS = {
    "Device": ("MM_Pistol_Fire", False),
    "DeviceToss": ("MM_Rifle_GrenadeToss", True),
    "DeviceThrust": ("MM_Pistol_Melee", True),
}
USERS = {
    "BP_Ability_MedKit": "Device",
    "BP_Ability_SmokeDrop": "Device",
    "BP_Ability_Barricade": "DeviceToss",
    "BP_Ability_GasPad": "DeviceToss",
    "BP_Ability_Jammer": "DeviceToss",
    "BP_Ability_Defibrillator": "DeviceThrust",
}

made = {}
for name, (fire, moves_hands) in SETS.items():
    path = "%s/DA_ThirdPersonAnims_%s" % (FOLDER, name)
    if not assets.does_asset_exist(path):
        assets.duplicate_asset(FOLDER + "/DA_ThirdPersonAnims_Pistol", path)
    anim_set = ue.load_asset(path)
    anim_set.set_editor_property("fire", ue.load_asset(ACTIONS + fire))
    anim_set.set_editor_property("fire_moves_hands", moves_hands)
    # 장치는 재장전이 없다
    anim_set.set_editor_property("reload", None)
    assets.save_asset(path, only_if_is_dirty=False)
    made[name] = anim_set

for bp_name, set_name in USERS.items():
    bp = ue.load_asset(ABILITIES + bp_name)
    ue.get_default_object(bp.generated_class()).set_editor_property("third_person_anims", made[set_name])
    ue.BlueprintEditorLibrary.compile_blueprint(bp)
    assets.save_asset(ABILITIES + bp_name, only_if_is_dirty=False)
    ue.log("Device anims %s -> %s" % (bp_name, set_name))
ue.log("Device anim sets done")

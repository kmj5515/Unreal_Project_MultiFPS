"""능력 장비를 1인칭에서 드는 모양과 철조망이 깔리는 모양을 BP에 넣는다. 에디터 콘솔에서(PIE 끈 상태): py "<이 파일>" (다시 돌리면 덮어씀).

- 구급상자 · 철조망 통: 폭탄처럼 두 손바닥을 펴고 그 사이에 받쳐 든다
  (AWDWeapon::bShowHeldMeshInOpenHands — 손에 든 메시가 팔 메시의 두 손 가운데에 붙음).
  팔 메시 공간: +X 몸 왼쪽, +Y 앞, +Z 위.
  상자(SM_MedKit)는 폭 31 · 두께 13 · 높이 27.5cm, 원점이 밑면 가운데.
  철조망 통(SM_WireCanister)은 길이 14cm가 +X, 지름 7.4cm, 원점이 가운데(위 띠 손잡이 때문에 +Z가 1.3cm 더 김).
- 최루탄 · 섬광탄: 손바닥에 감싸 쥐게 손가락 · 엄지를 더 굽힌다(FWDFirstPersonHandPose::GripFingerCurl · GripThumbCurl).
- 철조망 지역: 코일을 고리로 둘러친다(AWDSlowZone::DressingLayout = Rings).
"""
import unreal as ue

ABILITIES = "/Game/Blueprints/Abilities/"

# 손 그립 소켓이 물건 옆면 바깥에 오는 거리(손바닥 두께)
PALM = 1.5
# 화면 아래 HUD(체력 · 능력 줄) 위로 물건이 보이는 손 높이 · 앞 거리
HANDS_FORWARD = 46.0
HANDS_HEIGHT = 157.0

# 상자 크기는 이 배율로 줄여 든다(화면을 덜 가리게)
MEDKIT_SCALE = 0.5
MEDKIT_HALF_WIDTH = 15.5 * MEDKIT_SCALE
MEDKIT_HEIGHT = 27.5 * MEDKIT_SCALE

# 통은 두 손바닥 사이가 너무 좁지 않게 키운다
WIRE_CANISTER = "/Game/Blueprints/Abilities/SM_WireCanister"
WIRE_SCALE = 1.2
WIRE_HALF_LENGTH = 7.0 * WIRE_SCALE
# 띠 손잡이로 위가 더 긴 만큼 내려 손 높이가 통 가운데에 오게
WIRE_DROP = 0.65 * WIRE_SCALE

THROWABLES = ["BP_Ability_TearGas", "BP_Ability_Flashbang"]
THROW_GRIP_CURL = 75.0
THROW_THUMB_CURL = 55.0


def cdo(name):
    bp = ue.load_asset(ABILITIES + name)
    return bp, ue.get_default_object(bp.generated_class())


def save(bp):
    ue.BlueprintEditorLibrary.compile_blueprint(bp)
    ue.EditorAssetLibrary.save_asset(bp.get_path_name(), only_if_is_dirty=False)


def hold_between_palms(c, half_width, finger_curl, offset, scale):
    hands = c.get_editor_property("first_person_hands")
    hands.set_editor_property("open_hands", True)
    hands.set_editor_property("mirror_left_hand", True)
    hands.set_editor_property("right_hand_location", ue.Vector(-(half_width + PALM), HANDS_FORWARD, HANDS_HEIGHT))
    hands.set_editor_property("right_hand_rotation", ue.Rotator(0.0, 0.0, 0.0))
    hands.set_editor_property("finger_curl", finger_curl)
    c.set_editor_property("first_person_hands", hands)
    c.set_editor_property("show_held_mesh_in_open_hands", True)
    c.set_editor_property("open_hands_held_offset", offset)
    c.set_editor_property("open_hands_held_rotation", ue.Rotator(0.0, 0.0, 0.0))
    c.set_editor_property("open_hands_held_scale", scale)


bp, c = cdo("BP_Ability_MedKit")
# 손 높이가 상자 한가운데에 오게 밑면을 내린다
hold_between_palms(c, MEDKIT_HALF_WIDTH, 30.0, ue.Vector(0.0, 2.0, -MEDKIT_HEIGHT * 0.5), MEDKIT_SCALE)
save(bp)

bp, c = cdo("BP_Ability_RazorWire")
hold_between_palms(c, WIRE_HALF_LENGTH, 25.0, ue.Vector(0.0, 0.0, -WIRE_DROP), WIRE_SCALE)
c.set_editor_property("two_handed_hold", False)
c.set_editor_property("left_hand_grip_location", ue.Vector(0.0, 0.0, 0.0))
held = c.get_editor_property("first_person_grenade_mesh")
held.set_editor_property("static_mesh", ue.load_asset(WIRE_CANISTER))
held.set_editor_property("relative_rotation", ue.Rotator(0.0, 0.0, 0.0))
held.set_editor_property("relative_location", ue.Vector(0.0, 0.0, 0.0))
held.set_editor_property("relative_scale3d", ue.Vector(1.0, 1.0, 1.0))
third = c.get_editor_property("third_person_grenade_mesh")
third.set_editor_property("static_mesh", ue.load_asset(WIRE_CANISTER))
third.set_editor_property("relative_rotation", ue.Rotator(0.0, 0.0, 0.0))
third.set_editor_property("relative_location", ue.Vector(0.0, 0.0, 0.0))
third.set_editor_property("relative_scale3d", ue.Vector(1.0, 1.0, 1.0))
save(bp)

for name in THROWABLES:
    bp, c = cdo(name)
    hands = c.get_editor_property("first_person_hands")
    hands.set_editor_property("grip_finger_curl", THROW_GRIP_CURL)
    hands.set_editor_property("grip_thumb_curl", THROW_THUMB_CURL)
    c.set_editor_property("first_person_hands", hands)
    save(bp)

# 철조망 코일(높이 38 · 폭 41cm)을 굵게 키우고 반대로 감긴 코일을 겹쳐(이중 코일) 멀리서도 보이게. 길이도 같이 늘어 고리당 토막 수가 줄므로
# 안쪽 고리는 4토막 이상(삼각형 아님)이 되게 반지름을 넓힌다
WIRE_COIL_SCALE = 1.4
WIRE_RINGS = [0.92, 0.62, 0.36]
# 녹슨 갈색 철사는 모래 · 흙 바닥과 색이 같아 묻힌다. 채도를 빼 회색 강철로, 덜 거칠게 해 빛을 받아 반짝이게
WIRE_MATERIAL = {"Brightness": 1.6, "Saturation": 0.15, "Contrast": 1.2, "Specular": 0.9, "Max Roughness": 0.55}
# 바깥 고리 이음마다 세우는 말뚝: 바닥에 깔린 코일보다 높이 서서 멀리서도 울타리로 보인다
WIRE_POST = "/Game/MilitaryTrench/Assets/3D/Mil_Trench_Equipment_Stake_Metal_Rusted_01/StaticMeshes/SM_Mil_Trench_Equipment_Stake_Metal_Rusted_01"
WIRE_POST_HEIGHT = 80.0

bp, c = cdo("BP_SlowZone_RazorWire")
c.set_editor_property("dressing_layout", ue.WDSlowZoneDressing.RINGS)
c.set_editor_property("dressing_scale", WIRE_COIL_SCALE)
c.set_editor_property("dressing_rings", WIRE_RINGS)
c.set_editor_property("dressing_double_coil", True)
c.set_editor_property("dressing_post_mesh", ue.load_asset(WIRE_POST))
c.set_editor_property("dressing_post_height", WIRE_POST_HEIGHT)
save(bp)
wire_mat = c.get_editor_property("dressing_material")
for name, value in WIRE_MATERIAL.items():
    ue.MaterialEditingLibrary.set_material_instance_scalar_parameter_value(wire_mat, name, value)
ue.EditorAssetLibrary.save_asset(wire_mat.get_path_name(), only_if_is_dirty=False)
ue.log("Device holds set")

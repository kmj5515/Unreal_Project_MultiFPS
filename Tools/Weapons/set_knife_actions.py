"""칼의 1인칭 쥐는 모양 · 동작(꺼내기 · 베기 · 강공격 찌르기 · 살펴보기)과 우클릭 강공격 스탯, 3인칭 강공격 클립.
에디터 콘솔에서: py "<이 파일>"  (다시 돌리면 덮어씀)
동작 키는 1인칭 리그 공간: 위치 (앞, 오른쪽, 위) cm, 회전 (피치 위+, 요 오른쪽+, 롤 오른쪽 아래+) deg.
리그에는 팔도 달려 있어 회전하면 팔째 돈다: 휘두르기는 어깨(SHOULDER) 중심으로 조금만.
칼 면을 기울이거나 뒤집는 롤은 손 회전(쥔 손 중심으로 칼만, 팔은 IK로 따라오고 팔뚝이 비틀어 받음)에 둔다.
"""
import unreal as ue

KNIFE = "/Game/Blueprints/Weapons/BP_Weapon_Knife"
ANIMS = "/Game/Data/Animations/DA_ThirdPersonAnims_Knife"
ONE = ue.Vector(1, 1, 1)
ZERO_V = ue.Vector(0, 0, 0)

# 1인칭 리그 공간의 오른쪽 어깨 근처(눈이 원점)
SHOULDER = (-5, 20, -28)

# 쥐는 모양: 손은 총 쥘 때처럼 주먹(날이 엄지 쪽 위로)이고, 팔뚝째 HAND_ROLL만큼 돌려 팔뚝 비틀림이 총 쥘 때와 비슷하게
# (권총 약 -50도, 이 값에서 칼 약 -25도. -35였을 땐 -130도라 손목 · 팔이 돌아가 보였음),
# 칼만 주먹 안에서 BLADE_LEAN만큼 앞으로 숙인다. 손째 크게 숙이면 손목이 꺾여 보인다
HAND_ROLL = 45.0
BLADE_LEAN = -25.0
GRIP_BASE = ue.Transform(ue.Vector(0, 0, 3), ue.Rotator(roll=180, pitch=0, yaw=-90), ONE)
MESH_BASE = ue.Transform(ue.Vector(40, 14, -16), ue.Rotator(roll=180, pitch=0, yaw=0), ONE)
# 칼 메시는 +X가 날 쪽 긴 축이다. GRIP_BASE만으로는 손바닥이 몸 바깥을 보고 손목이 손잡이 앞에 붙어(손목 180도 꺾임)
# 손만 손잡이 긴 축 둘레로 반 바퀴 돌려 손바닥이 안쪽, 손목이 손잡이 뒤에 오게 한다(칼은 그대로)
GRIP_FLIP_POINT = (0, 0, 3)
GRIP_FLIP = ue.Rotator(roll=180, pitch=0, yaw=0)


def around(point, rotator):
    """point(리그 공간)를 중심으로 도는 변환. UE 파이썬 벡터 연산자는 원본을 바꿀 수 있어 성분으로 만든다"""
    px, py, pz = point.x, point.y, point.z
    return (ue.Transform(ue.Vector(-px, -py, -pz), ue.Rotator(), ONE)
            .multiply(ue.Transform(ZERO_V, rotator, ONE))
            .multiply(ue.Transform(ue.Vector(px, py, pz), ue.Rotator(), ONE)))


def first_person_hold():
    """(1인칭 메시 상대 변환, 1인칭 그립). 손 = 그립 × 메시라 원하는 손 자리에서 그립을 거꾸로 구한다"""
    grip_point = MESH_BASE.transform_location(GRIP_BASE.translation)
    roll = around(grip_point, ue.Rotator(roll=HAND_ROLL, pitch=0, yaw=0))
    lean = around(grip_point, ue.Rotator(roll=0, pitch=BLADE_LEAN, yaw=0))
    grip = GRIP_BASE.multiply(around(ue.Vector(*GRIP_FLIP_POINT), GRIP_FLIP))
    hand = grip.multiply(MESH_BASE).multiply(roll)
    mesh = MESH_BASE.multiply(lean).multiply(roll)
    return mesh, hand.multiply(mesh.inverse())


def rotator(r):
    return ue.Rotator(pitch=r[0], yaw=r[1], roll=r[2])


def motion(pivot, *keys):
    """keys: (초, (앞, 오른쪽, 위), 리그 (피치, 요, 롤)[, 손 (피치, 요, 롤)])"""
    result = ue.WDFirstPersonMotion()
    result.set_editor_property("pivot", ue.Vector(*pivot))
    result.set_editor_property("keys", [
        ue.WDMotionKey(time=k[0], offset=ue.Vector(*k[1]), rotation=rotator(k[2]),
                       hand_rotation=rotator(k[3] if len(k) > 3 else (0, 0, 0)))
        for k in keys])
    return result


ZERO = ((0, 0, 0), (0, 0, 0))

# 아래에서 팔째 들어 올려 살짝 넘쳤다가 자리 잡음
DRAW = motion(SHOULDER,
              (0.0, (0, 0, -6), (-55, 15, 0), (0, 0, 25)),
              (0.25, (0, 0, 0.5), (5, -3, 0), (0, 0, -5)),
              (0.4, (0, 0, 0), (-1, 1, 0), (0, 0, 1)),
              (0.5, *ZERO))
# 오른쪽 위로 들었다가 왼쪽 아래로 그음(매번 같은 방향). 0.17초쯤이 칼날이 화면 가운데를 지날 때
SLASH = motion(SHOULDER,
               (0.0, *ZERO),
               (0.07, (-2, 0, 2), (15, 18, 0), (0, 0, -20)),
               (0.17, (3, 0, -2), (-15, -32, 0), (0, 0, -30)),
               (0.5, *ZERO))
# 짧게 당겼다가 앞으로 찌르고 잠시 머묾(팔이 닿는 만큼만)
HEAVY_STAB = motion(SHOULDER,
                    (0.0, *ZERO),
                    (0.08, (-7, 0, 2), (6, -3, 0)),
                    (0.18, (12, -4, 1), (-4, -6, 0)),
                    (0.4, (11, -4, 1), (-3, -6, 0)),
                    (0.9, *ZERO))
# 칼을 오른쪽 자리에서 조금 들어 날 한 면, 손목(팔뚝)을 돌려 반대 면을 봄.
# 팔째 가운데로 끌어오면 팔뚝이 화면을 가로질러 1인칭 셔츠의 팔꿈치 쪽이 늘어나 보인다
INSPECT = motion(SHOULDER,
                 (0.0, *ZERO),
                 (0.45, (0, 0, 6), (10, -5, 0), (0, 0, -60)),
                 (1.3, (0, 0, 6), (12, -6, 0), (0, 0, -65)),
                 (1.8, (0, 0, 6), (10, -4, 0), (0, 0, 50)),
                 (2.7, (0, 0, 6), (10, -3, 0), (0, 0, 55)),
                 (3.2, *ZERO))

blueprint = ue.load_asset(KNIFE)
knife = ue.get_default_object(blueprint.generated_class())
mesh, grip = first_person_hold()
knife.set_editor_property("separate_first_person_grip", True)
knife.set_editor_property("first_person_grip", grip)
for comp in knife.get_components_by_class(ue.SkeletalMeshComponent):
    if comp.get_name() == "FirstPersonMesh":
        comp.set_editor_property("relative_location", mesh.translation)
        comp.set_editor_property("relative_rotation", mesh.rotation.rotator())
knife.set_editor_property("draw_motion", DRAW)
knife.set_editor_property("fire_motions", [SLASH])
knife.set_editor_property("alt_fire_motion", HEAVY_STAB)
knife.set_editor_property("inspect_motion", INSPECT)
knife.set_editor_property("alt_fire_ability", ue.WDGameplayAbility_FireWeaponAlt)
knife.set_editor_property("alt_attack", ue.WDAltAttack(damage_scale=75.0 / 55.0, range_scale=0.9, recovery=1.0))
# 컴파일해야 새로 스폰한 칼에 들어간다(BP는 컴파일 때 네이티브 기본값과 다른 칸만 복사)
ue.BlueprintEditorLibrary.compile_blueprint(blueprint)
ue.EditorAssetLibrary.save_asset(KNIFE, only_if_is_dirty=False)

anims = ue.load_asset(ANIMS)
anims.set_editor_property("alt_fire", anims.get_editor_property("fire"))
anims.set_editor_property("alt_fire_play_rate", 0.7)
ue.EditorAssetLibrary.save_asset(ANIMS, only_if_is_dirty=False)
r = mesh.rotation.rotator()
ue.log("KNIFEACTIONS done mesh=(%.1f, %.1f, %.1f) rot=(r%.1f p%.1f y%.1f)" % (
    mesh.translation.x, mesh.translation.y, mesh.translation.z, r.roll, r.pitch, r.yaw))

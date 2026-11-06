"""칼의 1인칭 쥐는 모양 · 동작(꺼내기 · 베기 · 강공격 찌르기 · 살펴보기)과 우클릭 강공격 스탯, 3인칭 강공격 클립.
에디터 콘솔에서: py "<이 파일>"  (다시 돌리면 덮어씀)
동작 키는 1인칭 리그 공간: 위치 (앞, 오른쪽, 위) cm, 회전 (피치 위+, 요 오른쪽+, 롤 오른쪽 아래+) deg.
리그에는 팔도 달려 있어 회전하면 팔째 돈다: 휘두르기는 어깨(SHOULDER) 중심으로 조금만.
칼 면을 기울이거나 뒤집는 롤은 손 회전(쥔 손 중심으로 칼만, 팔은 IK로 따라오고 팔뚝이 비틀어 받음)에 둔다.
"""
import math

import unreal as ue

KNIFE = "/Game/Blueprints/Weapons/BP_Weapon_Knife"
ANIMS = "/Game/Data/Animations/DA_ThirdPersonAnims_Knife"
ONE = ue.Vector(1, 1, 1)
ZERO_V = ue.Vector(0, 0, 0)

# 1인칭 리그 공간의 오른쪽 어깨 근처(눈이 원점)
SHOULDER = (-5, 20, -28)

# 쥐는 모양: 손(1인칭 그립 원점)은 권총과 같은 방향 · 비슷한 자리라 팔꿈치 · 손목이 권총처럼 굽는다
# (손 프레임 = 리그 yaw -90: +Y 앞, +Z 위. 전엔 손 +Y가 뒤를 봐 손목이 160~170도 꺾이고 팔이 다 펴졌음).
# HAND_ROLL: 팔뚝째 돌려 날이 화면 가운데로 기울게. 칼은 주먹 위로 서서 BLADE_LEAN만큼 앞으로 숙고, 벼린 날이 앞 아래
HAND_LOC = (32, 12, -20)
HAND_ROLL = -30.0
BLADE_LEAN = 40.0
# 칼 메시(SK_M9_Knife): -Z가 날 끝(z -24~+7), -X가 벼린 날(+X는 톱날 등), Y가 두께. 손잡이 가운데(3인칭 그립과 같은 점)
GRIP_POINT = (-2.9, 0, 0.8)


def first_person_hold():
    """(1인칭 메시 상대 변환, 1인칭 그립). 손 = 그립 × 메시라 그립은 손 프레임에서 본 메시의 역"""
    hand = (ue.Transform(ZERO_V, ue.Rotator(roll=0, pitch=0, yaw=-90), ONE)
            .multiply(ue.Transform(ZERO_V, ue.Rotator(roll=HAND_ROLL, pitch=0, yaw=0), ONE))
            .multiply(ue.Transform(ue.Vector(*HAND_LOC), ue.Rotator(), ONE)))
    lean = math.radians(BLADE_LEAN)
    blade = ue.Vector(0, math.sin(lean), math.cos(lean))
    edge = ue.Vector(0, math.cos(lean), -math.sin(lean))
    # 메시 -X = 벼린 날, -Z = 날 끝
    rotation = ue.MathLibrary.make_rot_from_xz(ue.Vector(-edge.x, -edge.y, -edge.z), ue.Vector(-blade.x, -blade.y, -blade.z))
    grip_point = ue.Transform(ZERO_V, rotation, ONE).transform_location(ue.Vector(*GRIP_POINT))
    mesh_in_hand = ue.Transform(ue.Vector(-grip_point.x, -grip_point.y, -grip_point.z), rotation, ONE)
    return mesh_in_hand.multiply(hand), mesh_in_hand.inverse()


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

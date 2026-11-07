"""저격총 볼트 액션: 노리쇠 손잡이를 노리쇠 뼈에 붙이고(Sniper_Rifle_A 스킨 가중치), 노리쇠 애니메이션(A_SniperRifle_Bolt)을
만들어 BP_Weapon_SniperRifle의 Bolt 값 · BoltMotion · FireAnimation에 넣는다.
에디터 콘솔에서: py "<이 파일>"  (다시 돌리면 덮어씀). 소리는 SourceArt/Sounds(make_sounds.py → build_sounds.py)를 먼저.

팩 클립(Fire_SniperRifle_W)은 반자동처럼 노리쇠가 혼자 튕기므로 쓰지 않는다. 쏜 뒤 DELAY 동안 가만히 있다가
CYCLE 동안 노리쇠(Slide_Bone)를 들고 → 당기고 → 밀고 → 내린다. 1인칭 오른손은 AWDWeapon::GetBoltHandAlpha가
처음 REACH 동안 손잡이에서 노리쇠 손잡이(BoltHand)로 옮기고 끝 RELEASE 동안 돌려놓는다 — 아래 단계는 그 사이에 둔다.
메시 공간: +Y 앞(총구), +Z 위, -X 오른쪽. 그립(손잡이) 원점. Slide_Bone 로컬 X = 총열 방향(노리쇠가 이 축으로 미끄러짐).
"""
import unreal as ue

SNIPER = "/Game/Blueprints/Weapons/BP_Weapon_SniperRifle"
MESH = "/Game/MilitaryWeapSilver/Weapons/Sniper_Rifle_A"
SOURCE ="/Game/MilitaryWeapSilver/Weapons/Animations/Fire_SniperRifle_W"
ANIM = "/Game/Data/Animations/A_SniperRifle_Bolt"
SOUNDS = "/Game/Audio/Weapons/"
BONE = "Slide_Bone"
FPS = 30

DELAY = 0.2
CYCLE = 0.9
REACH = 0.2
RELEASE = 0.22
# CYCLE 비율 (시작, 끝). 소리(make_sounds.py sniper_bolt_open/close)도 이 길이에 맞춰 만들었다
LIFT = (0.2, 0.32)
BACK = (0.32, 0.5)
FORWARD = (0.5, 0.66)
DOWN = (0.66, 0.78)
LIFT_ANGLE = 55.0
# 로컬 -X(뒤)로 cm. 손잡이가 몸통 뒤끝을 넘지 않을 만큼
TRAVEL = 7.5

# 노리쇠 손잡이(대 + 끝 둥근 손잡이)는 메시에서 따로 떨어진 조각들인데 Grip_Bone에 붙어 있어 노리쇠를 따라오지 않는다.
# 이 상자 안에만 있고 바깥쪽(x < HANDLE_REACH)까지 뻗은 조각을 Slide_Bone으로 옮긴다(메시 공간 cm, -X가 오른쪽)
HANDLE_BOX = ((-7.0, -1.4), (0.9, 4.4), (10.0, 13.6))
HANDLE_REACH = -4.0
# 둥근 손잡이를 쥔 손: 그립 점(주먹 가운데)을 손잡이에서 이만큼(메시 공간 cm) — 아래 · 바깥으로 내려 손잡이를 주먹 위쪽
# 엄지 · 검지로 집게 한다(그대로 두면 주먹이 스코프 접안부를 뚫음). 회전은 그립 대비 (피치, 요, 롤)
HAND_OFFSET = (-1.0, 0.0, -2.5)
HAND_ROTATION = (0.0, 0.0, 0.0)

ONE = ue.Vector(1, 1, 1)

# 1인칭 동작(쏜 순간부터, 반동 킥에 더해짐). 노리쇠가 화면 오른쪽 아래 밖이라 손이 노리쇠로 가는 동안 총을
# 왼쪽으로 기울이고(오른쪽 면이 위로) 끌어올려 보이게 한다. 당길 때는 앞으로 밀어 손이 얼굴(카메라)에 닿지 않게. 키: (초, (앞, 오른쪽, 위) cm, 리그 (피치 위+, 요 오른쪽+, 롤 오른쪽 아래+))
# 피벗 0 = 쥔 손 근처 중심
BOLT_MOTION = [
    (0.0, (0, 0, 0), (0, 0, 0)),
    (0.2, (0, 0, 0), (0, 0, 0)),
    (0.38, (1, -3, 1.5), (2, -4, -14)),
    (0.6, (3, -3, 0.5), (2, -4, -16)),
    (0.85, (1, -3, 1.5), (2, -4, -14)),
    (DELAY + CYCLE, (0, 0, 0), (0, 0, 0)),
]


def smooth(x):
    x = min(max(x, 0.0), 1.0)
    return x * x * (3 - 2 * x)


def phase(p, span):
    return smooth((p - span[0]) / (span[1] - span[0]))


def bolt_pose(t, sign):
    """(이동 cm, 롤 deg) — 노리쇠 로컬. 들어 올린 채로 당기고 밀어야 해서 롤은 LIFT~DOWN 사이 유지."""
    p = (t - DELAY) / CYCLE
    roll = LIFT_ANGLE * sign * (phase(p, LIFT) - phase(p, DOWN))
    travel = -TRAVEL * (phase(p, BACK) - phase(p, FORWARD))
    return travel, roll


def rig_bolt_handle():
    """손잡이 조각의 정점을 Slide_Bone에 100% 붙이고(이미 붙어 있으면 그대로) 둥근 손잡이 가운데(메시 공간)를 돌려준다.
    정점 번호는 GeometryScript 복사본과 SkinWeightModifier가 같다(둘 다 메시 설명의 정점 순서)."""
    mesh = ue.load_asset(MESH)
    copied = ue.GeometryScript_AssetUtils.copy_mesh_from_skeletal_mesh(
        mesh, ue.DynamicMesh(), ue.GeometryScriptCopyMeshFromAssetOptions(), ue.GeometryScriptMeshReadLOD())[0]
    queries = ue.GeometryScript_MeshQueries
    positions = []
    for i in range(queries.get_vertex_count(copied)):
        position = queries.get_vertex_position(copied, i)
        positions.append(position[0] if isinstance(position, tuple) else position)
    neighbors = [[] for _ in positions]
    for t in range(queries.get_num_triangle_i_ds(copied)):
        tri, valid = queries.get_triangle_indices(copied, t)
        if valid:
            for a, b in ((tri.x, tri.y), (tri.y, tri.z), (tri.z, tri.x)):
                neighbors[a].append(b)
                neighbors[b].append(a)

    def inside(p):
        return all(lo < v < hi for v, (lo, hi) in zip((p.x, p.y, p.z), HANDLE_BOX))

    handle, knob, seen = [], [], set()
    for start in range(len(positions)):
        if start in seen:
            continue
        piece, stack = [], [start]
        seen.add(start)
        while stack:
            v = stack.pop()
            piece.append(v)
            for u in neighbors[v]:
                if u not in seen:
                    seen.add(u)
                    stack.append(u)
        if all(inside(positions[v]) for v in piece) and min(positions[v].x for v in piece) < HANDLE_REACH:
            handle += piece
            # 끝까지 바깥에 있는 조각 = 둥근 손잡이(대는 몸통 옆면까지 들어온다)
            if max(positions[v].x for v in piece) < HANDLE_REACH:
                knob += piece
    assert handle and knob, "bolt handle not found"

    modifier = ue.SkinWeightModifier()
    modifier.set_skeletal_mesh(mesh)
    assert modifier.get_num_vertices() == len(positions), "vertex order differs"
    moved = [v for v in handle if {str(k): w for k, w in modifier.get_vertex_weights(v).items()}.get(BONE, 0.0) < 1.0]
    for v in moved:
        modifier.set_vertex_weights(v, {BONE: 1.0}, True)
    if moved:
        modifier.commit_weights_to_skeletal_mesh()
        ue.EditorAssetLibrary.save_asset(MESH, only_if_is_dirty=False)

    def middle(axis):
        values = [getattr(positions[v], axis) for v in knob]
        return (min(values) + max(values)) / 2
    ue.log("SNIPERBOLT handle verts=%d moved=%d" % (len(handle), len(moved)))
    return ue.Vector(middle("x"), middle("y"), middle("z"))


def lift_sign(slide_cs, knob):
    """+롤이 손잡이를 위로 올리는지 메시 공간에서 확인(축 방향 · 좌우손 좌표계 혼동 방지)."""
    local = slide_cs.inverse_transform_location(knob)
    turned = ue.Rotator(roll=LIFT_ANGLE, pitch=0, yaw=0).quaternion().rotate_vector(local)
    return 1.0 if slide_cs.transform_location(turned).z > knob.z else -1.0


def build_anim(slide_rest, sign):
    assets = ue.EditorAssetLibrary
    if not assets.does_asset_exist(ANIM):
        assets.duplicate_asset(SOURCE, ANIM)
    seq = ue.load_asset(ANIM)
    controller = seq.get_editor_property("controller")
    frames = int(round((DELAY + CYCLE) * FPS))
    controller.open_bracket(ue.Text("Sniper bolt"))
    controller.remove_all_bone_tracks()
    controller.set_frame_rate(ue.FrameRate(FPS, 1))
    controller.set_number_of_frames(ue.FrameNumber(frames))
    controller.add_bone_track(BONE)
    positions, rotations, scales = [], [], []
    for i in range(frames + 1):
        travel, roll = bolt_pose(i / FPS, sign)
        positions.append(ue.Vector(slide_rest.translation.x + travel, slide_rest.translation.y, slide_rest.translation.z))
        rotations.append(ue.Rotator(roll=roll, pitch=0, yaw=0).quaternion() * slide_rest.rotation)
        scales.append(ONE)
    controller.set_bone_track_keys(BONE, positions, rotations, scales)
    controller.close_bracket()

    ue.AnimationLibrary.remove_all_animation_notify_tracks(seq)
    ue.AnimationLibrary.add_animation_notify_track(seq, "Bolt")
    for at, sound in ((LIFT[0], "S_Sniper_Bolt_Open"), (FORWARD[0], "S_Sniper_Bolt_Close")):
        notify = ue.AnimationLibrary.add_animation_notify_event(seq, "Bolt", DELAY + at * CYCLE, ue.AnimNotify_PlaySound)
        notify.set_editor_property("sound", ue.load_asset(SOUNDS + sound))
        # 1인칭 · 3인칭 모두 총에 붙어 따라간다
        notify.set_editor_property("follow", True)
    assets.save_asset(ANIM, only_if_is_dirty=False)
    return seq


blueprint = ue.load_asset(SNIPER)
sniper = ue.get_default_object(blueprint.generated_class())
source = ue.load_asset(SOURCE)
options = ue.AnimPoseEvaluationOptions()
pose = ue.AnimPoseExtensions.get_anim_pose_at_time(source, 0.0, options)
slide_rest = ue.AnimPoseExtensions.get_bone_pose(pose, BONE, ue.AnimPoseSpaces.LOCAL)
slide_cs = ue.AnimPoseExtensions.get_bone_pose(pose, BONE, ue.AnimPoseSpaces.WORLD)
knob = rig_bolt_handle()
sign = lift_sign(slide_cs, knob)
anim = build_anim(slide_rest, sign)

# 노리쇠를 쥔 손 = 손잡이를 쥘 때 방향 그대로 둥근 손잡이로 옮긴 것(+ HAND_ROTATION), 노리쇠 뼈 공간으로
grip = sniper.get_editor_property("grip")
rotation = ue.Rotator(pitch=HAND_ROTATION[0], yaw=HAND_ROTATION[1], roll=HAND_ROTATION[2]).quaternion() * grip.rotation
hand_cs = ue.Transform(knob + ue.Vector(*HAND_OFFSET), rotation.rotator(), ONE)
bolt_hand = hand_cs.multiply(slide_cs.inverse())

sniper.set_editor_property("bolt_cycle_time", CYCLE)
sniper.set_editor_property("bolt_start_delay", DELAY)
sniper.set_editor_property("bolt_reach_fraction", REACH)
sniper.set_editor_property("bolt_release_fraction", RELEASE)
sniper.set_editor_property("bolt_bone", BONE)
sniper.set_editor_property("bolt_hand", bolt_hand)
sniper.set_editor_property("fire_animation", anim)
motion = ue.WDFirstPersonMotion()
motion.set_editor_property("keys", [
    ue.WDMotionKey(time=k[0], offset=ue.Vector(*k[1]), rotation=ue.Rotator(pitch=k[2][0], yaw=k[2][1], roll=k[2][2]))
    for k in BOLT_MOTION])
sniper.set_editor_property("bolt_motion", motion)
# 컴파일해야 새로 스폰한 총에 들어간다(BP는 컴파일 때 네이티브 기본값과 다른 칸만 복사)
ue.BlueprintEditorLibrary.compile_blueprint(blueprint)
ue.EditorAssetLibrary.save_asset(SNIPER, only_if_is_dirty=False)
t = bolt_hand.translation
ue.log("SNIPERBOLT done sign=%+.0f slide_cs=%s bolt_hand=(%.1f, %.1f, %.1f) frames=%d" % (
    sign, slide_cs.translation, t.x, t.y, t.z, ue.AnimationLibrary.get_num_frames(anim)))

"""3인칭 이동 클립 중 발 디딤 싱크 마커(L/R)가 없는 것에 마커를 넣는다(WDGait가 클립끼리 발을 맞추는 기준).
에디터 콘솔에서: py "<이 파일>"  (마커가 이미 있는 클립은 건드리지 않음)
Lyra 클립 기준과 같게: L = 왼발이 땅에 붙은 채 오른발이 그 옆을 지나는 순간(두 발 앞뒤 차가 0을 지나고 왼발이 낮음), R은 반대.
"""
import unreal as ue

AL = ue.AnimationLibrary
ANIM_SETS = "/Game/Data/Animations"
CHARACTER = "/Game/Blueprints/Characters/BP_Character"
TRACK = "FootSync"
STEPS = 120
CHAIN = ("root", "pelvis", "thigh_{}", "calf_{}", "foot_{}")


def foot(clip, time, side):
    transform = ue.Transform()
    for bone in CHAIN:
        transform = AL.get_bone_pose_for_time(clip, bone.format(side), time, False).multiply(transform)
    return transform.translation


def travel_direction(clip, length):
    a = AL.get_bone_pose_for_time(clip, "root", 0.0, False).translation
    b = AL.get_bone_pose_for_time(clip, "root", length, False).translation
    x, y = b.x - a.x, b.y - a.y
    size = (x * x + y * y) ** 0.5
    return (x / size, y / size) if size > 1.0 else None


def plants(clip):
    """[(마커 이름, 시간)]. 앞뒤 차(왼발 - 오른발, 이동 방향)가 부호를 바꾸는 순간마다 낮은 쪽 발."""
    length = AL.get_sequence_length(clip)
    direction = travel_direction(clip, length)
    if not direction:
        return []
    samples = []
    for i in range(STEPS + 1):
        t = length * i / STEPS
        left, right = foot(clip, t, "l"), foot(clip, t, "r")
        samples.append((t, (left.x - right.x) * direction[0] + (left.y - right.y) * direction[1], left.z - right.z))
    result = []
    for (t0, d0, _), (t1, d1, z1) in zip(samples, samples[1:]):
        if d0 == d1 or (d0 > 0) == (d1 > 0):
            continue
        t = t0 + (t1 - t0) * d0 / (d0 - d1)
        if t < length:
            result.append(("L" if z1 < 0 else "R", round(t, 3)))
    return result


def clips():
    found = {}
    for path in ue.EditorAssetLibrary.list_assets(ANIM_SETS, recursive=False):
        anim_set = ue.load_asset(path)
        if not isinstance(anim_set, ue.WDThirdPersonAnimSet):
            continue
        for gait in ("walk", "run", "crouch_walk"):
            directional = anim_set.get_editor_property(gait)
            for direction in ("forward", "backward", "left", "right"):
                clip = directional.get_editor_property(direction)
                if clip:
                    found[clip.get_path_name()] = clip
    character = ue.get_default_object(ue.load_asset(CHARACTER).generated_class())
    for name in ("walk_clip", "run_clip"):
        clip = character.get_editor_property(name)
        if clip:
            found[clip.get_path_name()] = clip
    return found.values()


for clip in clips():
    if len(AL.get_animation_sync_markers(clip)) > 0:
        continue
    markers = plants(clip)
    if not markers:
        ue.log_warning("FOOTSYNC %s: 루트 이동이 없어 건너뜀" % clip.get_name())
        continue
    if TRACK not in [str(name) for name in AL.get_animation_notify_track_names(clip)]:
        AL.add_animation_notify_track(clip, TRACK)
    for name, time in markers:
        AL.add_animation_sync_marker(clip, name, time, TRACK)
    ue.EditorAssetLibrary.save_loaded_asset(clip, only_if_is_dirty=False)
    ue.log("FOOTSYNC %s %s" % (clip.get_name(), markers))
ue.log("FOOTSYNC done")

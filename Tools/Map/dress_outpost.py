# 에디터 안에서 실행: L_Outpost를 연 채로 에디터 Cmd에 py "<이 파일>". build_outpost.py도 끝에 부른다.
# 그레이박스는 크기 · 위치를 그대로 두고(게임에 영향) 겉만 꾸민다: 표면 재질(make_outpost_materials.py), 벽을 따라
# MilitaryTrench 소품, 바닥 잔해, 바깥 벽 철조망, 조명 · 후처리. 소품 앞에는 OPEN_WIDTH 이상 비워 통로를 막지 않는다.
# 같은 SEED면 같은 결과다. 다시 실행하면 이전 Dressing 폴더를 지우고 새로 놓는다.
import math
import os
import random
import sys

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from outpost_layout import BLOCKS, COVER, HALF_X, HALF_Y, SITES

MATERIALS = "/Game/Materials/Environment/MI_Outpost_"
FOLDER = "Dressing"
SEED = 7

# cm. 소품 앞 빈 폭, 스폰 · 사이트 중앙에서 비우는 반경, 소품끼리 · 벽과의 틈
OPEN_WIDTH = 700.0
SPAWN_CLEAR = 400.0
SITE_CLEAR = 500.0
PROP_GAP = 30.0
WALL_GAP = 5.0

# 벽을 따라 놓는 것: (메시, 가중치). 모두 충돌 있음
WALL_PROPS = [
    ("Mil_Trench_Barrier_Sandbag_Canvas_01", 4),
    ("Mil_Trench_Barrier_Sandbag_Canvas_02", 2),
    ("Mil_Trench_Barrier_Sandbag_Canvas_Round_01", 1),
    ("Mil_Trench_Barrier_Sandbag_Canvas_Square_01", 1),
    ("Mil_Trench_Equipment_Sandbag_Canvas_Stack_01", 2),
    ("Ind_Storage_Barrel_Metal_Rust_01", 4),
    ("Mil_Trench_Storage_Crate_Wood_M_01", 2),
    ("Mil_Trench_Emplacement_Logs_Wood", 1),
    ("Mil_Trench_Equipment_Obstacle_Wood_01", 1),
    ("Mil_Trench_Tree_Burnt_01", 1),
]
# 바닥에 흩는 것. 밟고 지나가도 되게 충돌 없음
GROUND_PROPS = [
    "Mil_Trench_Debris_Pile_Rock_S",
    "Mil_Trench_Ground_Patch_Rock_S_01",
    "Mil_Trench_Equipment_Stake_Metal_Rusted_01",
    "Mil_Trench_Storage_Box_Metal_Rusted",
    "Mil_Trench_Tree_Burnt_03",
]
GROUND_COUNT = 140
# 바깥 벽 아래 철조망. 충돌 없음
FENCE_PROPS = ["Mil_Trench_Wire_Barbed_Set_A", "Mil_Trench_Wire_Barbed_Set_B", "Mil_Trench_Wire_Barbed_Set_C"]

BLOCK_COLORS = ["BlockGreen", "BlockRust", "BlockBlue"]

actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def find_meshes():
    meshes = {}
    for path in unreal.EditorAssetLibrary.list_assets("/Game/MilitaryTrench", recursive=True):
        name = path.rsplit("/", 1)[1].split(".")[0]
        if name.startswith("SM_"):
            meshes[name[3:]] = unreal.load_asset(path)
    return meshes


class Prop:
    """메시와 바닥 기준 치수. 피벗이 가운데가 아닌 메시가 있어 경계 상자 가운데를 기준으로 놓는다."""

    def __init__(self, mesh):
        bounds = mesh.get_bounding_box()
        self.mesh = mesh
        self.length = bounds.max.x - bounds.min.x
        self.depth = bounds.max.y - bounds.min.y
        self.center = ((bounds.min.x + bounds.max.x) / 2, (bounds.min.y + bounds.max.y) / 2)
        self.bottom = bounds.min.z


def rects_overlap(a, b, margin=0.0):
    return a[0] < b[1] + margin and b[0] < a[1] + margin and a[2] < b[3] + margin and b[2] < a[3] + margin


def apply_materials():
    covers = sorted(COVER)
    for actor in actors.get_all_level_actors():
        if not isinstance(actor, unreal.StaticMeshActor):
            continue
        label = actor.get_actor_label()
        folder = str(actor.get_folder_path())
        if label == "Floor":
            surface = "Ground"
        elif folder == "Geometry/Cover":
            surface = BLOCK_COLORS[covers.index(label) % len(BLOCK_COLORS)] if label in covers else BLOCK_COLORS[0]
        elif folder == "Geometry/Blocks" and label.startswith("Wall_"):
            # 사이트를 두른 낮은 벽은 흙벽, 나머지 건물 · 바깥 벽은 회벽
            surface = "Earth"
        elif folder.startswith("Geometry"):
            surface = "Plaster"
        else:
            continue
        actor.static_mesh_component.set_material(0, unreal.load_asset(MATERIALS + surface))


def clear_dressing():
    for actor in list(actors.get_all_level_actors()):
        if str(actor.get_folder_path()).startswith(FOLDER):
            actors.destroy_actor(actor)


def spawn(prop, x, y, yaw, folder, collides, scale=1.0):
    # 경계 상자 가운데가 (x, y)에 오게 피벗을 옮긴다
    radians = math.radians(yaw)
    cx, cy = prop.center[0] * scale, prop.center[1] * scale
    offset_x = cx * math.cos(radians) - cy * math.sin(radians)
    offset_y = cx * math.sin(radians) + cy * math.cos(radians)
    location = unreal.Vector(x - offset_x, y - offset_y, -prop.bottom * scale)
    actor = actors.spawn_actor_from_class(unreal.StaticMeshActor, location, unreal.Rotator(0.0, 0.0, yaw))
    component = actor.static_mesh_component
    component.set_static_mesh(prop.mesh)
    if scale != 1.0:
        actor.set_actor_scale3d(unreal.Vector(scale, scale, scale))
    if not collides:
        component.set_collision_profile_name("NoCollision")
        component.set_editor_property("can_ever_affect_navigation", False)
    actor.set_actor_label("Dress_" + prop.mesh.get_name()[3:])
    actor.set_folder_path(folder)
    return actor


def dress():
    rng = random.Random(SEED)
    meshes = find_meshes()
    props = {name: Prop(mesh) for name, mesh in meshes.items()}

    apply_materials()
    clear_dressing()

    obstacles = [(x0, x1, y0, y1) for (x0, x1, y0, y1, _) in BLOCKS.values()]
    obstacles += [(x - s / 2, x + s / 2, y - s / 2, y + s / 2) for (x, y, s, _) in COVER.values()]
    starts = [actor.get_actor_location() for actor in actors.get_all_level_actors() if isinstance(actor, unreal.PlayerStart)]
    sites = [center for center, _ in SITES.values()]
    placed = []

    def clear_of_points(x0, x1, y0, y1):
        cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
        if any(math.hypot(cx - s.x, cy - s.y) < SPAWN_CLEAR for s in starts):
            return False
        return not any(math.hypot(cx - sx, cy - sy) < SITE_CLEAR for sx, sy in sites)

    def inside_map(rect):
        return rect[0] > -HALF_X and rect[1] < HALF_X and rect[2] > -HALF_Y and rect[3] < HALF_Y

    # ---- 벽을 따라: 건물 · 벽의 네 면과 맵 바깥 벽의 안쪽 면
    sides = []
    for x0, x1, y0, y1 in [(x0, x1, y0, y1) for (x0, x1, y0, y1, _) in BLOCKS.values()]:
        sides += [((x0, y0), (1, 0), x1 - x0, (0, -1)), ((x0, y1), (1, 0), x1 - x0, (0, 1)),
                  ((x0, y0), (0, 1), y1 - y0, (-1, 0)), ((x1, y0), (0, 1), y1 - y0, (1, 0))]
    outer = [((-HALF_X, -HALF_Y), (1, 0), 2 * HALF_X, (0, 1)), ((-HALF_X, HALF_Y), (1, 0), 2 * HALF_X, (0, -1)),
             ((-HALF_X, -HALF_Y), (0, 1), 2 * HALF_Y, (1, 0)), ((HALF_X, -HALF_Y), (0, 1), 2 * HALF_Y, (-1, 0))]
    sides += outer

    names = [name for name, _ in WALL_PROPS]
    weights = [weight for _, weight in WALL_PROPS]
    for (sx, sy), (dx, dy), length, (nx, ny) in sides:
        t = rng.uniform(100.0, 400.0)
        while t < length - 100.0:
            prop = props[rng.choices(names, weights)[0]]
            if t + prop.length > length - 50.0:
                break
            along = t + prop.length / 2
            out = prop.depth / 2 + WALL_GAP
            x, y = sx + dx * along + nx * out, sy + dy * along + ny * out
            half_x = (prop.length if dx else prop.depth) / 2
            half_y = (prop.depth if dx else prop.length) / 2
            rect = (x - half_x, x + half_x, y - half_y, y + half_y)
            # 소품 앞으로 OPEN_WIDTH만큼 비어 있어야 한다
            front = prop.depth / 2 + OPEN_WIDTH
            fx, fy = x + nx * (prop.depth / 2 + front / 2), y + ny * (prop.depth / 2 + front / 2)
            probe_x = (prop.length if dx else front) / 2
            probe_y = (front if dx else prop.length) / 2
            probe = (fx - probe_x, fx + probe_x, fy - probe_y, fy + probe_y)
            ok = (inside_map(rect) and clear_of_points(*rect)
                  and not any(rects_overlap(rect, o, -1.0) for o in obstacles)
                  and not any(rects_overlap(probe, o) for o in obstacles)
                  and not any(rects_overlap(rect, p, PROP_GAP) or rects_overlap(probe, p) for p in placed))
            if ok:
                # 벽과 나란히. 뒤집기와 작은 흔들림으로 같은 모양이 반복돼 보이지 않게 한다
                yaw = math.degrees(math.atan2(dy, dx)) + rng.choice((0.0, 180.0)) + rng.uniform(-3.0, 3.0)
                spawn(prop, x, y, yaw, FOLDER + "/Walls", True)
                placed.append(rect)
                t += prop.length + rng.uniform(80.0, 500.0)
                if rng.random() < 0.35:
                    t += rng.uniform(400.0, 1200.0)
            else:
                t += 150.0

    # ---- 바깥 벽 아래 철조망
    for (sx, sy), (dx, dy), length, (nx, ny) in outer:
        t = rng.uniform(0.0, 300.0)
        while t < length - 600.0:
            prop = props[rng.choice(FENCE_PROPS)]
            along = t + prop.length / 2
            x, y = sx + dx * along + nx * 40.0, sy + dy * along + ny * 40.0
            if clear_of_points(x - 1, x + 1, y - 1, y + 1):
                spawn(prop, x, y, math.degrees(math.atan2(dy, dx)) + rng.uniform(-2.0, 2.0), FOLDER + "/Fence", False)
            t += prop.length + rng.uniform(300.0, 1500.0)

    # ---- 바닥 잔해
    count = 0
    tries = 0
    while count < GROUND_COUNT and tries < GROUND_COUNT * 20:
        tries += 1
        prop = props[rng.choice(GROUND_PROPS)]
        x, y = rng.uniform(-HALF_X + 100, HALF_X - 100), rng.uniform(-HALF_Y + 100, HALF_Y - 100)
        size = max(prop.length, prop.depth) / 2
        rect = (x - size, x + size, y - size, y + size)
        if any(rects_overlap(rect, o, 20.0) for o in obstacles) or not clear_of_points(*rect):
            continue
        spawn(prop, x, y, rng.uniform(0.0, 360.0), FOLDER + "/Ground", False, rng.uniform(0.8, 1.3))
        count += 1

    dress_lighting()
    unreal.log("Dressed L_Outpost: %d wall props, %d ground props" % (len(placed), count))


def dress_lighting():
    level_actors = actors.get_all_level_actors()
    for actor in level_actors:
        if isinstance(actor, unreal.DirectionalLight):
            # 늦은 오후 해: 낮게 비스듬히 들어와 벽 그림자가 길게 진다
            actor.set_actor_rotation(unreal.Rotator(0.0, -38.0, -35.0), False)
            actor.light_component.set_light_color(unreal.LinearColor(1.0, 0.9, 0.78, 1.0))
        elif isinstance(actor, unreal.SkyLight):
            actor.light_component.set_editor_property("real_time_capture", True)
        elif isinstance(actor, unreal.ExponentialHeightFog):
            fog = actor.component
            fog.set_editor_property("fog_density", 0.015)
            fog.set_editor_property("fog_height_falloff", 0.15)
            fog.set_editor_property("fog_inscattering_luminance", unreal.LinearColor(0.55, 0.5, 0.42, 1.0))

    if not any(isinstance(actor, unreal.VolumetricCloud) for actor in level_actors):
        cloud = actors.spawn_actor_from_class(unreal.VolumetricCloud, unreal.Vector(0, 0, 0))
        cloud.set_actor_label("Clouds")
        cloud.set_folder_path(FOLDER + "/Lighting")

    volume = actors.spawn_actor_from_class(unreal.PostProcessVolume, unreal.Vector(0, 0, 0))
    volume.set_actor_label("PostProcess")
    volume.set_folder_path(FOLDER + "/Lighting")
    volume.set_editor_property("unbound", True)
    settings = volume.get_editor_property("settings")
    for name, value in (("bloom_intensity", 0.4), ("vignette_intensity", 0.35),
                        ("color_saturation", unreal.Vector4(1.05, 1.05, 1.0, 1.0)),
                        ("color_contrast", unreal.Vector4(1.08, 1.08, 1.08, 1.0)),
                        ("white_temp", 6000.0), ("ambient_occlusion_intensity", 0.6)):
        settings.set_editor_property("override_" + name, True)
        settings.set_editor_property(name, value)
    volume.set_editor_property("settings", settings)


if __name__ == "__main__":
    dress()
    unreal.EditorLoadingAndSavingUtils.save_current_level()

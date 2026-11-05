# 에디터 안에서 실행: L_Outpost를 연 채로 에디터 Cmd에 py "<이 파일>". build_outpost.py도 끝에 부른다.
# 그레이박스는 크기 · 위치를 그대로 두고(게임에 영향) 겉만 꾸민다: 표면 재질(make_outpost_materials.py), 건물 장식
# (처마 · 굽도리 · 윗층 · 창문 · 문, 충돌 없음. 윗층은 손이 닿지 않는 높이라 충돌을 둔다), 벽을 따라 MilitaryTrench 소품,
# 바닥 잔해, 바깥 벽 철조망, 조명 · 후처리. 소품 앞에는 OPEN_WIDTH 이상 비워 통로를 막지 않는다.
# 같은 SEED면 같은 결과다. 다시 실행하면 이전 Dressing 폴더를 지우고 새로 놓는다.
import math
import os
import random
import sys

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from outpost_layout import BLOCKS, BUILDING, COVER, HALF_X, HALF_Y, SITES, platform_boxes
import dress_details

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

# 건물 장식 치수(cm). 튀어나온 정도(OUT)와 두께
ARCH_FOLDER = FOLDER + "/Architecture"
CORNICE_OUT = 15.0
CORNICE_HEIGHT = 40.0
PLINTH_OUT = 6.0
PLINTH_HEIGHT = 45.0
CAP_OUT = 10.0
CAP_HEIGHT = 25.0
TOWER_EXTRA = 900.0
# 창문: (폭, 높이), 아래 높이, 간격. 문: (폭, 높이)
WINDOW_SIZE = (120.0, 170.0)
WINDOW_Z = 380.0
WINDOW_SPACING = 450.0
DOOR_SIZE = (160.0, 260.0)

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
        elif folder == "Geometry/Platforms":
            surface = "Concrete"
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


def deco_box(label, x0, x1, y0, y1, z0, z1, surface, collides=False):
    """겉모습용 상자. 충돌이 없으면 이동 · 사격 · 내비메시에 영향이 없다."""
    actor = actors.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2))
    component = actor.static_mesh_component
    component.set_static_mesh(unreal.load_asset("/Engine/BasicShapes/Cube"))
    actor.set_actor_scale3d(unreal.Vector((x1 - x0) / 100, (y1 - y0) / 100, (z1 - z0) / 100))
    component.set_material(0, unreal.load_asset(MATERIALS + surface))
    component.set_editor_property("can_ever_affect_navigation", False)
    if not collides:
        component.set_collision_profile_name("NoCollision")
    actor.set_actor_label(label)
    actor.set_folder_path(ARCH_FOLDER)
    return actor


def facade_box(side, along0, along1, out0, out1, z0, z1, surface, label):
    """벽면 기준 좌표(벽을 따라 along, 벽에서 바깥으로 out)로 상자를 놓는다."""
    (sx, sy), (dx, dy), _, (nx, ny) = side
    xs = [sx + dx * a + nx * o for a in (along0, along1) for o in (out0, out1)]
    ys = [sy + dy * a + ny * o for a in (along0, along1) for o in (out0, out1)]
    deco_box(label, min(xs), max(xs), min(ys), max(ys), z0, z1, surface)


def dress_architecture(rng, obstacles):
    """건물: 처마 · 굽도리, 높이가 다른 윗층, 창문 · 문. 사이트 벽 · 바깥 벽은 머리돌.
    문 앞 자리(rect)와 문 위치(벽면 위 가운데 점, 바깥 법선)를 돌려준다."""
    doors = []
    door_spots = []
    for label, (x0, x1, y0, y1, height) in BLOCKS.items():
        if height < BUILDING:
            # 사이트를 두른 낮은 벽: 위에 머리돌
            deco_box(label + "_Cap", x0 - CAP_OUT, x1 + CAP_OUT, y0 - CAP_OUT, y1 + CAP_OUT, height - 5, height + CAP_HEIGHT, "Trim")
            continue
        deco_box(label + "_Plinth", x0 - PLINTH_OUT, x1 + PLINTH_OUT, y0 - PLINTH_OUT, y1 + PLINTH_OUT, 0, PLINTH_HEIGHT, "Trim")
        deco_box(label + "_Cornice", x0 - CORNICE_OUT, x1 + CORNICE_OUT, y0 - CORNICE_OUT, y1 + CORNICE_OUT, height - CORNICE_HEIGHT, height + 10, "Trim")

        # 지붕선이 한 높이로 이어지지 않게 일부 건물에 윗층을 올린다. 타워는 이름처럼 높게
        if label == "Tower":
            upper = (x0 + 250, x1 - 250, y0 + 250, y1 - 250, TOWER_EXTRA)
        elif rng.random() < 0.55:
            width, depth = x1 - x0, y1 - y0
            ux = rng.uniform(0.4, 0.75) * width
            uy = rng.uniform(0.4, 0.75) * depth
            ux0 = rng.choice((x0 + 100, x1 - 100 - ux))
            uy0 = rng.choice((y0 + 100, y1 - 100 - uy))
            upper = (ux0, ux0 + ux, uy0, uy0 + uy, rng.uniform(200.0, 450.0))
        else:
            upper = None
        if upper:
            ux0, ux1, uy0, uy1, extra = upper
            deco_box(label + "_Upper", ux0, ux1, uy0, uy1, height, height + extra, "Plaster", collides=True)
            deco_box(label + "_UpperCornice", ux0 - CORNICE_OUT, ux1 + CORNICE_OUT, uy0 - CORNICE_OUT, uy1 + CORNICE_OUT,
                     height + extra - CORNICE_HEIGHT, height + extra + 10, "Trim")

        # 길 쪽 벽면에 창문 줄과 문 하나
        for side in block_sides(x0, x1, y0, y1):
            (sx, sy), (dx, dy), length, (nx, ny) = side
            if on_map_edge(side) or faces_obstacle(side, obstacles):
                continue
            count = int((length - 200.0) // WINDOW_SPACING)
            for index in range(count):
                if rng.random() < 0.25:
                    continue
                center = (length - (count - 1) * WINDOW_SPACING) / 2 + index * WINDOW_SPACING
                half = WINDOW_SIZE[0] / 2
                bottom = WINDOW_Z
                top = WINDOW_Z + WINDOW_SIZE[1]
                tag = "%s_Window" % label
                facade_box(side, center - half - 10, center + half + 10, -5, 8, bottom - 10, top + 10, "Trim", tag + "Frame")
                facade_box(side, center - half, center + half, -5, 11, bottom, top, "Window", tag + "Glass")
                facade_box(side, center - half - 20, center + half + 20, -5, 18, bottom - 22, bottom - 10, "Trim", tag + "Sill")
            if length >= 1000.0 and rng.random() < 0.6:
                center = rng.uniform(250.0, length - 250.0)
                half = DOOR_SIZE[0] / 2
                facade_box(side, center - half - 12, center + half + 12, -5, 12, 0, DOOR_SIZE[1] + 12, "Trim", label + "_DoorFrame")
                facade_box(side, center - half, center + half, -5, 15, 0, DOOR_SIZE[1], "Door", label + "_Door")
                xs = [sx + dx * (center + s * (half + 12)) + nx * o for s in (-1, 1) for o in (0, 40)]
                ys = [sy + dy * (center + s * (half + 12)) + ny * o for s in (-1, 1) for o in (0, 40)]
                doors.append((min(xs), max(xs), min(ys), max(ys)))
                door_spots.append(((sx + dx * center, sy + dy * center), (nx, ny)))

    # 바깥 벽 위 머리돌
    for x0, x1, y0, y1 in ((-HALF_X - 100, -HALF_X, -HALF_Y - 100, HALF_Y + 100), (HALF_X, HALF_X + 100, -HALF_Y - 100, HALF_Y + 100),
                           (-HALF_X, HALF_X, -HALF_Y - 100, -HALF_Y), (-HALF_X, HALF_X, HALF_Y, HALF_Y + 100)):
        deco_box("Outer_Cap", x0 - CAP_OUT, x1 + CAP_OUT, y0 - CAP_OUT, y1 + CAP_OUT, BUILDING - 5, BUILDING + CAP_HEIGHT, "Trim")
    return doors, door_spots


def block_sides(x0, x1, y0, y1):
    """(시작점, 벽을 따라가는 방향, 길이, 바깥 법선)."""
    return [((x0, y0), (1, 0), x1 - x0, (0, -1)), ((x0, y1), (1, 0), x1 - x0, (0, 1)),
            ((x0, y0), (0, 1), y1 - y0, (-1, 0)), ((x1, y0), (0, 1), y1 - y0, (1, 0))]


def on_map_edge(side):
    (sx, sy), (dx, dy), _, (nx, ny) = side
    return (nx and abs(sx) >= HALF_X) or (ny and abs(sy) >= HALF_Y)


def faces_obstacle(side, obstacles):
    """벽면 바로 앞이 다른 건물에 붙어 있으면 장식할 면이 아니다."""
    (sx, sy), (dx, dy), length, (nx, ny) = side
    xs = [sx + dx * a + nx * o for a in (50, length - 50) for o in (5, 60)]
    ys = [sy + dy * a + ny * o for a in (50, length - 50) for o in (5, 60)]
    probe = (min(xs), max(xs), min(ys), max(ys))
    return any(rects_overlap(probe, o) for o in obstacles)


def dress():
    rng = random.Random(SEED)
    meshes = find_meshes()
    props = {name: Prop(mesh) for name, mesh in meshes.items()}

    apply_materials()
    clear_dressing()

    obstacles = [(x0, x1, y0, y1) for (x0, x1, y0, y1, _) in BLOCKS.values()]
    obstacles += [(x - s / 2, x + s / 2, y - s / 2, y + s / 2) for (x, y, s, _) in COVER.values()]
    obstacles += [(x0, x1, y0, y1) for (_, x0, x1, y0, y1, _) in platform_boxes()]
    doors, door_spots = dress_architecture(rng, obstacles)
    starts = [actor.get_actor_location() for actor in actors.get_all_level_actors() if isinstance(actor, unreal.PlayerStart)]
    sites = [center for center, _ in SITES.values()]
    # 문 앞에는 소품을 놓지 않는다
    placed = list(doors)

    def clear_of_points(x0, x1, y0, y1):
        cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
        if any(math.hypot(cx - s.x, cy - s.y) < SPAWN_CLEAR for s in starts):
            return False
        return not any(math.hypot(cx - sx, cy - sy) < SITE_CLEAR for sx, sy in sites)

    def inside_map(rect):
        return rect[0] > -HALF_X and rect[1] < HALF_X and rect[2] > -HALF_Y and rect[3] < HALF_Y

    # ---- 벽을 따라: 건물 · 벽의 네 면과 맵 바깥 벽의 안쪽 면
    sides = []
    for x0, x1, y0, y1, _ in BLOCKS.values():
        sides += block_sides(x0, x1, y0, y1)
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
    dress_details.dress_details(obstacles, door_spots)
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

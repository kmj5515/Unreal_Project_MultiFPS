# L_Outpost 지붕 위 소품: 물탱크 · 실외기 · 안테나 · 접시. 지붕선이 밋밋한 상자로만 끝나지 않게 하늘을 배경으로 실루엣을 준다.
# 엔진 기본 도형(Cube · Cylinder, 100cm)에 MI_Outpost_* 재질. 사람이 못 올라가는 높이라 모두 충돌 없음.
# dress_outpost.dress()가 부르고(윗층 배치 뒤), 에디터 Cmd에 py "<이 파일>"로 따로 돌리면 이 폴더만 다시 놓는다(저장은 직접, 그다음 굽기).
import math
import os
import random
import sys

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from outpost_layout import BLOCKS, BUILDING  # noqa: E402

FOLDER = "Dressing/Rooftops"
MATERIALS = "/Game/Materials/Environment/MI_Outpost_"
SEED = 21
# cm. 처마 안쪽 여유, 소품끼리 · 윗층과의 틈
EDGE = 160.0
GAP = 80.0
# 건물마다 놓는 개수(면적 비례, 최소 · 최대)
PER_AREA = 1.0 / 400000.0
MIN_COUNT, MAX_COUNT = 1, 4
TOWER_MAST = 1100.0

CUBE = "/Engine/BasicShapes/Cube"
CYLINDER = "/Engine/BasicShapes/Cylinder"

actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def part(mesh, center, size, material, yaw=0.0, pitch=0.0):
    """기본 도형 하나. center는 가운데, size는 (x, y, z) cm(회전 전 축 기준)."""
    actor = actors.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(*center), unreal.Rotator(pitch=pitch, yaw=yaw, roll=0.0))
    component = actor.static_mesh_component
    component.set_static_mesh(unreal.load_asset(mesh))
    component.set_material(0, unreal.load_asset(MATERIALS + material))
    component.set_collision_profile_name("NoCollision")
    component.set_editor_property("can_ever_affect_navigation", False)
    actor.set_actor_scale3d(unreal.Vector(size[0] / 100.0, size[1] / 100.0, size[2] / 100.0))
    actor.set_folder_path(FOLDER)
    return actor


def rotate(yaw, dx, dy):
    r = math.radians(yaw)
    return dx * math.cos(r) - dy * math.sin(r), dx * math.sin(r) + dy * math.cos(r)


def water_tank(x, y, z, yaw, rng):
    # 다리 네 개 위 판, 그 위 원통 탱크(녹슨 철)
    legs = 120.0
    for sx in (-1, 1):
        for sy in (-1, 1):
            dx, dy = rotate(yaw, sx * 65.0, sy * 65.0)
            part(CUBE, (x + dx, y + dy, z + legs / 2), (10, 10, legs), "Trim", yaw)
    part(CUBE, (x, y, z + legs + 5), (170, 170, 10), "Trim", yaw)
    height = rng.uniform(160.0, 210.0)
    part(CYLINDER, (x, y, z + legs + 10 + height / 2), (150, 150, height), rng.choice(("BlockRust", "BlockBlue")))
    part(CYLINDER, (x, y, z + legs + 10 + height + 5), (45, 45, 10), "Trim")
    return 90.0


def ac_units(x, y, z, yaw, rng):
    # 실외기 한두 대(위에 팬 원판)
    count = rng.choice((1, 2))
    for i in range(count):
        dx, dy = rotate(yaw, (i - (count - 1) / 2) * 120.0, 0.0)
        part(CUBE, (x + dx, y + dy, z + 40), (100, 70, 80), "Concrete", yaw)
        part(CYLINDER, (x + dx, y + dy, z + 82), (55, 55, 4), "Trim")
    return 60.0 * count + 20.0


def antenna(x, y, z, yaw, rng, height=None):
    # 가는 기둥 + 가로대 몇 개
    height = height or rng.uniform(450.0, 700.0)
    part(CUBE, (x, y, z + height / 2), (8, 8, height), "Trim", yaw)
    for k in range(rng.choice((2, 3))):
        h = height * (0.55 + 0.15 * k)
        part(CUBE, (x, y, z + h), (90 - 20 * k, 4, 4), "Trim", yaw + rng.choice((0.0, 90.0)))
    part(CUBE, (x, y, z + 20), (60, 60, 40), "Concrete", yaw)
    return 40.0


def dish(x, y, z, yaw, rng):
    # 짧은 받침 위 기울어진 원판(위성 접시)
    part(CUBE, (x, y, z + 50), (12, 12, 100), "Trim", yaw)
    part(CYLINDER, (x, y, z + 110), (110, 110, 8), "Concrete", yaw, pitch=rng.uniform(35.0, 55.0))
    return 70.0


# (만드는 함수, 가중치)
KINDS = [(water_tank, 3), (ac_units, 4), (antenna, 2), (dish, 2)]


def uppers():
    """dress_outpost가 올린 윗층 상자(이름 → (x0, x1, y0, y1, 꼭대기 z))."""
    result = {}
    for actor in actors.get_all_level_actors():
        label = actor.get_actor_label()
        if label.endswith("_Upper"):
            origin, extent = actor.get_actor_bounds(False)
            result[label[:-len("_Upper")]] = (origin.x - extent.x, origin.x + extent.x, origin.y - extent.y, origin.y + extent.y,
                                              origin.z + extent.z)
    return result


def overlaps(a, b, margin):
    return a[0] < b[1] + margin and b[0] < a[1] + margin and a[2] < b[3] + margin and b[2] < a[3] + margin


def clear():
    for actor in list(actors.get_all_level_actors()):
        if str(actor.get_folder_path()) == FOLDER:
            actors.destroy_actor(actor)


def dress_rooftops():
    clear()
    rng = random.Random(SEED)
    upper = uppers()
    names = [k for k, _ in KINDS]
    weights = [w for _, w in KINDS]
    placed_count = 0
    for label, (x0, x1, y0, y1, height) in sorted(BLOCKS.items()):
        if height < BUILDING:
            continue
        top = upper.get(label)
        if label == "Tower" and top:
            # 타워 윗층 꼭대기에 높은 통신 기둥: 맵 어디서나 보이는 기준점
            antenna((top[0] + top[1]) / 2, (top[2] + top[3]) / 2, top[4], 0.0, rng, TOWER_MAST)
            dish(top[0] + 150, top[2] + 150, top[4], 45.0, rng)
        area = (x1 - x0) * (y1 - y0)
        count = max(MIN_COUNT, min(MAX_COUNT, int(round(area * PER_AREA))))
        placed = [top[:4]] if top else []
        tries = 0
        while count > 0 and tries < 40:
            tries += 1
            make = rng.choices(names, weights)[0]
            x = rng.uniform(x0 + EDGE, x1 - EDGE)
            y = rng.uniform(y0 + EDGE, y1 - EDGE)
            # 자리 크기는 가장 큰 소품(물탱크 · 실외기 두 대) 기준
            rect = (x - 130, x + 130, y - 130, y + 130)
            if any(overlaps(rect, p, GAP) for p in placed):
                continue
            yaw = rng.choice((0.0, 90.0)) + rng.uniform(-8.0, 8.0)
            make(x, y, height, yaw, rng)
            placed.append(rect)
            count -= 1
            placed_count += 1
    unreal.log("Outpost rooftops: %d props" % placed_count)


if __name__ == "__main__":
    dress_rooftops()

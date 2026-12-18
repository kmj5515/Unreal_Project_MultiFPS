# L_Outpost 건물 벽면: 건물마다 회벽 색, 아래쪽 칠한 띠, 모서리 · 벽기둥, 배수관, 창마다 인방 · 덧문 · 차양 · 벽걸이 실외기.
# 미술 에셋 없이 엔진 Cube · Cylinder + MI_Outpost_* 변형으로 긴 벽을 나누고 창에 깊이를 준다. 모두 충돌 없음, 벽에서 몇 cm만 나와
# 이동 · 사격 · 벽 관통에 영향 없음. 가짜 문은 넣지 않는다(2026-11-05에 뺌).
# 창 위치는 dress_outpost가 놓은 "*_WindowGlass" 액터에서 읽는다(무작위로 건너뛴 창이 있어 다시 계산할 수 없음).
# dress_outpost.dress()가 건물 장식 뒤에 부르고, 에디터 Cmd에 py "<이 파일>"로 따로 돌리면 이 폴더만 다시 놓는다(저장은 직접, 그다음 굽기).
import math
import os
import random
import sys

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from outpost_layout import BLOCKS, BUILDING, COVER, HALF_X, HALF_Y, platform_boxes  # noqa: E402

FOLDER = "Dressing/Facades"
ENV = "/Game/Materials/Environment"
MATERIALS = ENV + "/MI_Outpost_"
SEED = 31

# 회벽 변형: 이름 → (원본 표면, 색 곱). 건물마다 하나씩 돌아가며 입힌다(이름 순)
VARIANTS = {
    "PlasterOchre": ("Plaster", (1.38, 1.1, 0.82)),
    "PlasterPale": ("Plaster", (1.42, 1.38, 1.28)),
    "PlasterRose": ("Plaster", (1.32, 1.08, 0.96)),
    # 아래쪽 칠한 띠: 흙이 튀어 어두워진 벽
    "PlasterBase": ("Plaster", (0.92, 0.82, 0.68)),
    # 덧문 칠 · 차양 천
    "PaintTeal": ("Concrete", (0.32, 0.55, 0.55)),
    "PaintBlue": ("Concrete", (0.3, 0.42, 0.62)),
    "FabricRed": ("Concrete", (0.72, 0.28, 0.2)),
    "FabricOlive": ("Concrete", (0.5, 0.52, 0.32)),
    "FabricSand": ("Concrete", (0.95, 0.82, 0.6)),
}
PLASTERS = ["Plaster", "PlasterOchre", "PlasterPale", "PlasterRose"]
SHUTTER_PAINTS = ["PaintTeal", "PaintBlue"]
FABRICS = ["FabricRed", "FabricOlive", "FabricSand"]

# cm. 칠한 띠 높이, 벽기둥 폭 · 튀어나옴, 기둥 사이 최대 간격, 처마 높이(dress_outpost와 같음)
BASE_BAND = 110.0
PILASTER_WIDTH = 45.0
PILASTER_OUT = 6.0
PILASTER_SPACING = 1350.0
CORNICE_HEIGHT = 40.0
# 창마다 확률
SHUTTER_CHANCE = 0.35
AWNING_CHANCE = 0.25
AC_CHANCE = 0.2
PIPE_CHANCE = 0.6

CUBE = "/Engine/BasicShapes/Cube"
CYLINDER = "/Engine/BasicShapes/Cylinder"

actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
assets = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
MEL = unreal.MaterialEditingLibrary


def ensure_variants():
    """원본 MI의 텍스처 · 값을 그대로 두고 색만 바꾼 MI. 이미 있으면 색만 다시 맞춘다."""
    for name, (source_name, tint) in VARIANTS.items():
        path = MATERIALS + name
        source = unreal.load_asset(MATERIALS + source_name)
        if assets.does_asset_exist(path):
            instance = unreal.load_asset(path)
        else:
            instance = tools.create_asset("MI_Outpost_" + name, ENV, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        MEL.set_material_instance_parent(instance, source.get_editor_property("parent"))
        # 원본이 바꾼 값을 모두 따라감(반복 깨기 · 흙때 값이 늘어도 여기를 고칠 필요 없게)
        MEL.clear_all_material_instance_parameters(instance)
        for param in ("BaseColor", "Normal", "ORM"):
            MEL.set_material_instance_texture_parameter_value(instance, param, MEL.get_material_instance_texture_parameter_value(source, param))
        for entry in source.get_editor_property("scalar_parameter_values"):
            MEL.set_material_instance_scalar_parameter_value(instance, entry.parameter_info.name, entry.parameter_value)
        MEL.set_material_instance_vector_parameter_value(instance, "Tint", unreal.LinearColor(tint[0], tint[1], tint[2], 1.0))
        MEL.update_material_instance(instance)
        assets.save_loaded_asset(instance)


_material_cache = {}


def material(name):
    if name not in _material_cache:
        _material_cache[name] = unreal.load_asset(MATERIALS + name)
    return _material_cache[name]


def part(mesh, center, size, surface, yaw=0.0, pitch=0.0):
    """기본 도형 하나. size는 회전 전 (x, y, z) cm."""
    actor = actors.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(*center), unreal.Rotator(pitch=pitch, yaw=yaw, roll=0.0))
    component = actor.static_mesh_component
    component.set_static_mesh(unreal.load_asset(mesh))
    component.set_material(0, material(surface))
    component.set_collision_profile_name("NoCollision")
    component.set_editor_property("can_ever_affect_navigation", False)
    actor.set_actor_scale3d(unreal.Vector(size[0] / 100.0, size[1] / 100.0, size[2] / 100.0))
    actor.set_folder_path(FOLDER)
    return actor


class Face:
    """건물 벽면 하나: 시작점, 벽을 따라가는 방향(d), 길이, 바깥 법선(n), 높이."""

    def __init__(self, start, d, length, n, height):
        self.start, self.d, self.length, self.n, self.height = start, d, length, n, height
        self.yaw = math.degrees(math.atan2(n[1], n[0]))

    def point(self, along, out, z):
        return (self.start[0] + self.d[0] * along + self.n[0] * out,
                self.start[1] + self.d[1] * along + self.n[1] * out, z)

    def box(self, along0, along1, out0, out1, z0, z1, surface):
        """벽면 기준 상자(벽을 따라 along, 벽에서 바깥으로 out). 회전 없이 축에 맞춰 놓는다."""
        xs = [self.start[0] + self.d[0] * a + self.n[0] * o for a in (along0, along1) for o in (out0, out1)]
        ys = [self.start[1] + self.d[1] * a + self.n[1] * o for a in (along0, along1) for o in (out0, out1)]
        x0, x1, y0, y1 = min(xs), max(xs), min(ys), max(ys)
        return part(CUBE, ((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2), (x1 - x0, y1 - y0, z1 - z0), surface)


def block_faces(x0, x1, y0, y1, height):
    return [Face((x0, y0), (1, 0), x1 - x0, (0, -1), height), Face((x0, y1), (1, 0), x1 - x0, (0, 1), height),
            Face((x0, y0), (0, 1), y1 - y0, (-1, 0), height), Face((x1, y0), (0, 1), y1 - y0, (1, 0), height)]


def obstacles():
    result = [(x0, x1, y0, y1) for (x0, x1, y0, y1, _) in BLOCKS.values()]
    result += [(x - s / 2, x + s / 2, y - s / 2, y + s / 2) for (x, y, s, _) in COVER.values()]
    result += [(x0, x1, y0, y1) for (_, x0, x1, y0, y1, _) in platform_boxes()]
    return result


def visible(face, blockers):
    """맵 바깥을 향하거나 바로 앞이 다른 건물에 붙은 면은 꾸미지 않는다(dress_outpost와 같은 기준)."""
    if (face.n[0] and abs(face.start[0]) >= HALF_X) or (face.n[1] and abs(face.start[1]) >= HALF_Y):
        return False
    xs = [face.start[0] + face.d[0] * a + face.n[0] * o for a in (50, face.length - 50) for o in (5, 60)]
    ys = [face.start[1] + face.d[1] * a + face.n[1] * o for a in (50, face.length - 50) for o in (5, 60)]
    probe = (min(xs), max(xs), min(ys), max(ys))
    return not any(probe[0] < o[1] and o[0] < probe[1] and probe[2] < o[3] and o[2] < probe[3] for o in blockers)


def windows_on(face):
    """이 벽면의 창: (벽을 따라 가운데, 반폭, 아래, 위). *_WindowGlass 상자에서 읽는다."""
    result = []
    for actor in _glass:
        origin, extent = actor.get_actor_bounds(False)
        # 창유리는 벽에서 -5 ~ 11cm. 법선 방향 축이 이 벽 평면 가까이 있어야 한다
        normal_axis = 0 if face.n[0] else 1
        plane = face.start[normal_axis]
        center = (origin.x, origin.y)
        if abs(center[normal_axis] - plane) > 30:
            continue
        along = (center[0] - face.start[0]) * face.d[0] + (center[1] - face.start[1]) * face.d[1]
        if along < 0 or along > face.length:
            continue
        half = extent.y if face.d[1] else extent.x
        result.append((along, half, origin.z - extent.z, origin.z + extent.z))
    return sorted(result)


_glass = []


def dress_face(face, rng, building_plaster):
    windows = windows_on(face)
    top = face.height - CORNICE_HEIGHT
    # 아래쪽 칠한 띠 + 위 테두리 선(굽도리 45cm 위로 보임)
    face.box(0, face.length, 0, 3, 0, BASE_BAND, "PlasterBase")
    face.box(0, face.length, 0, 5, BASE_BAND, BASE_BAND + 8, "Trim")

    # 벽기둥: 양 끝 + 창 사이 빈 곳에 일정 간격. 기둥은 건물 색보다 밝은 회벽
    pilaster = "PlasterPale" if building_plaster != "PlasterPale" else "Plaster"
    spots = [PILASTER_WIDTH / 2, face.length - PILASTER_WIDTH / 2]
    gaps = []
    edges = [0.0] + [e for (a, h, _, _) in windows for e in (a - h - 20, a + h + 20)] + [face.length]
    for i in range(0, len(edges), 2):
        if edges[i + 1] - edges[i] > PILASTER_WIDTH + 60:
            gaps.append((edges[i], edges[i + 1]))
    last = spots[0]
    for g0, g1 in gaps:
        middle = (g0 + g1) / 2
        if middle - last >= PILASTER_SPACING * 0.6 and face.length - middle >= PILASTER_SPACING * 0.4:
            spots.append(middle)
            last = middle
    for along in spots:
        face.box(along - PILASTER_WIDTH / 2, along + PILASTER_WIDTH / 2, 0, PILASTER_OUT, 0, top, pilaster)

    # 배수관: 지붕에서 땅까지, 위에 빗물받이
    if rng.random() < PIPE_CHANCE and face.length > 400:
        along = rng.choice((PILASTER_WIDTH + 25, face.length - PILASTER_WIDTH - 25))
        x, y, _ = face.point(along, 12, 0)
        part(CYLINDER, (x, y, top / 2), (12, 12, top), "Trim")
        hx, hy, _ = face.point(along, 14, 0)
        part(CUBE, (hx, hy, top - 20), (28, 28, 34), "Trim", face.yaw)

    for along, half, bottom, wtop in windows:
        # 인방: 창틀 위 콘크리트 보
        face.box(along - half - 35, along + half + 35, 0, 14, wtop + 10, wtop + 36, "Concrete")
        roll = rng.random()
        if roll < SHUTTER_CHANCE:
            # 열어 둔 덧문 두 짝(창 양옆), 판자 줄무늬 대신 가로대 둘
            paint = rng.choice(SHUTTER_PAINTS)
            for side in (-1, 1):
                a0 = along + side * (half + 22)
                a1 = a0 + side * half
                face.box(min(a0, a1), max(a0, a1), 0, 5, bottom, wtop, paint)
                for z in (bottom + 30, wtop - 30):
                    face.box(min(a0, a1) + 5, max(a0, a1) - 5, 5, 8, z - 4, z + 4, paint)
        elif roll < SHUTTER_CHANCE + AWNING_CHANCE:
            # 천 차양: 창 위에서 바깥으로 내려가는 판
            depth = 85.0
            slope = 22.0
            x, y, _ = face.point(along, depth / 2 * math.cos(math.radians(slope)), 0)
            z = wtop + 45 - depth / 2 * math.sin(math.radians(slope))
            part(CUBE, (x, y, z), (depth, half * 2 + 50, 4), rng.choice(FABRICS), face.yaw, -slope)
        if rng.random() < AC_CHANCE and bottom > 250:
            # 창 아래 벽걸이 실외기 + 받침
            face.box(along - 40, along + 40, 0, 30, bottom - 110, bottom - 55, "Concrete")
            face.box(along - 30, along + 30, 0, 26, bottom - 118, bottom - 110, "Trim")


def apply_plasters():
    """건물(8m 블록)과 그 윗층에 회벽 색을 돌아가며 입힌다. 바깥 벽 · 사이트 흙벽은 그대로."""
    by_label = {}
    for actor in actors.get_all_level_actors():
        if isinstance(actor, unreal.StaticMeshActor):
            by_label.setdefault(actor.get_actor_label(), []).append(actor)
    choice = {}
    for index, label in enumerate(sorted(l for l, b in BLOCKS.items() if b[4] >= BUILDING)):
        surface = PLASTERS[index % len(PLASTERS)]
        choice[label] = surface
        for name in (label, label + "_Upper"):
            for actor in by_label.get(name, []):
                actor.static_mesh_component.set_material(0, material(surface))
    return choice


def clear():
    for actor in list(actors.get_all_level_actors()):
        if str(actor.get_folder_path()) == FOLDER:
            actors.destroy_actor(actor)


def dress_facades():
    clear()
    ensure_variants()
    _material_cache.clear()
    _glass[:] = [a for a in actors.get_all_level_actors() if a.get_actor_label().endswith("_WindowGlass")]
    rng = random.Random(SEED)
    plasters = apply_plasters()
    blockers = obstacles()
    faces = 0
    for label, (x0, x1, y0, y1, height) in sorted(BLOCKS.items()):
        if height < BUILDING:
            continue
        for face in block_faces(x0, x1, y0, y1, height):
            if visible(face, blockers):
                dress_face(face, rng, plasters[label])
                faces += 1
    count = sum(1 for a in actors.get_all_level_actors() if str(a.get_folder_path()) == FOLDER)
    unreal.log("Outpost facades: %d faces, %d parts, %d windows" % (faces, count, len(_glass)))


if __name__ == "__main__":
    dress_facades()

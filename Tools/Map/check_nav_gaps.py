"""내비메시 검사: 내비메시는 길이라는데 캐릭터 캡슐이 못 지나가는 곳을 찾아 "봇 길 없음" 상자(AWDNavBlockArea)를 놓는다.
봇이 그런 곳으로 길을 잡으면 끼인다. 맵에 소품을 옮기거나 더한 뒤 다시 돌린다.
상자는 보이지 않고 충돌도 없어 조명을 다시 굽지 않아도 된다.

흔한 원인(2026-12-15 L_Outpost):
- 무릎 높이 소품(42~45cm 모래주머니): 내비메시는 넘을 수 있는 턱으로 보고 그 위로 길을 내는데 캐릭터는 둥근 모양을 못 넘음.
  소품 자체를 빼는 게 낫다(dress_outpost.WALL_PROPS에서 빼고 strip_wall_props.py).
- 소품 · 벽 사이 몇 cm 틈: 이건 상자로 막는다.

실행(에디터에서 맵을 연 채, 에디터 Cmd):
  py "<이 파일>"          찾고 상자를 놓은 뒤 맵 저장. 이미 상자가 덮는 곳은 건너뜀
  py "<이 파일>" report   찾기만 하고 목록 출력
내비메시가 비어 있으면(에디터에서 맵을 막 열었을 때) 콘솔 RebuildNavigation 뒤 다시 실행. 만드는 중이면 아무것도 안 함.
찾는 방법은 UWDNavGapCheck::FindBlockedNavPoints(C++, 시작 지점과 이어진 폴리곤 안을 20cm 격자로 줄인 캡슐을 놓아 봄).
"""
import sys

import unreal

# cm. 이 거리 안의 점은 한 틈으로 묶는다
CLUSTER_DISTANCE = 120.0
# cm. 묶은 점들의 범위에 더하는 여유(틈의 내비메시 띠를 확실히 덮게)
MARGIN = 30.0
# cm. 상자 높이의 절반. 바닥 점 위로 띄워 놓는다
HALF_HEIGHT = 100.0
LABEL = "NavBlock_Gap"


def cluster(points):
    groups = []
    for p in points:
        near = [g for g in groups if any(abs(p.z - q.z) < 100 and (p - q).length() < CLUSTER_DISTANCE for q in g)]
        merged = [p]
        for g in near:
            merged += g
            groups.remove(g)
        groups.append(merged)
    return groups


def covered(point, areas):
    for a in areas:
        local = a.get_actor_transform().inverse_transform_location(point + unreal.Vector(0, 0, 1))
        e = a.get_editor_property("extent")
        if abs(local.x) <= e.x and abs(local.y) <= e.y and abs(local.z) <= e.z:
            return True
    return False


def main(report_only):
    world = unreal.EditorLevelLibrary.get_editor_world()
    if unreal.WDNavGapCheck.is_navigation_building(world):
        unreal.log_warning("Nav gap check: navmesh is still building, run again in a moment")
        return
    points = unreal.WDNavGapCheck.find_blocked_nav_points(world)
    areas = [a for a in unreal.EditorLevelLibrary.get_all_level_actors() if isinstance(a, unreal.WDNavBlockArea)]
    new = [g for g in cluster(points) if not all(covered(p, areas) for p in g)]
    for g in new:
        lo = unreal.Vector(min(p.x for p in g), min(p.y for p in g), min(p.z for p in g))
        hi = unreal.Vector(max(p.x for p in g), max(p.y for p in g), max(p.z for p in g))
        center = unreal.Vector((lo.x + hi.x) / 2, (lo.y + hi.y) / 2, lo.z + HALF_HEIGHT * 0.5)
        extent = unreal.Vector((hi.x - lo.x) / 2 + MARGIN, (hi.y - lo.y) / 2 + MARGIN, HALF_HEIGHT)
        unreal.log("Nav gap at (%.0f, %.0f, %.0f) size %.0f x %.0f, %d points" % (center.x, center.y, lo.z, extent.x * 2, extent.y * 2, len(g)))
        if report_only:
            continue
        area = unreal.EditorLevelLibrary.spawn_actor_from_class(unreal.WDNavBlockArea, center)
        area.set_actor_label(LABEL)
        area.set_folder_path("Navigation")
        area.set_extent(extent)
    unreal.log("Nav gap check: %d blocked points, %d new gaps%s" % (len(points), len(new), "" if report_only else " (boxes placed)"))
    if new and not report_only:
        unreal.EditorLevelLibrary.save_current_level()


main(len(sys.argv) > 1 and sys.argv[1] == "report")

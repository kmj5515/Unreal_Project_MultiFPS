"""맵에 놓인 스태틱 메시를 구운 조명 · 캐스케이드 그림자에 맞춘다(에디터 끈 채 커맨드릿).

마켓 소품(MilitaryTrench)은 Nanite + 라이트맵 해상도 4로 들어와 있다. 이 프로젝트는 가상 섀도맵을 끄고
Stationary 해를 쓰는데, Nanite는 그 조합에서 그림자를 제대로 못 받고, 해상도 4는 구운 빛이 거의 안 묻는다.
그래서 맵에서 쓰는 Nanite 메시만 골라:
- Nanite를 끄고 자동 LOD를 만든다(LOD0은 Nanite 대체 메시만큼 줄이고, 이후 REDUCTION 비율).
  메시 하나에 몇 분 걸린다(원본이 백만 삼각형급이라 빌드 · 감소가 무거움).
- 라이트맵 해상도를 메시 크기에 맞춘다.
- 라이트맵 UV가 겹친다고 경고가 난 메시는 UV 채널 1을 새로 만든다.

실행: 에디터 Cmd에 py "<이 파일>"(맵을 차례로 열었다 닫음). 커맨드릿은 안 됨 — StaticMeshEditorSubsystem이 없고
LOD · 라이트맵 UV 생성도 에디터에서만 동작. 다시 돌려도 같은 결과.
그다음 baked_lighting.py 설명대로 다시 굽는다.
"""
import math
import os
import sys

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from baked_lighting import MAPS

# (LOD0 대비 삼각형 비율, 화면 크기). LOD0은 Nanite 대체 메시 수준(2천~4만)
REDUCTION = [(1.0, 1.0), (0.5, 0.5), (0.25, 0.25), (0.1, 0.12)]
# 라이트맵 한 칸이 덮는 길이(cm, UV 묶음 손실 포함 대략)
TEXEL = 2.5
LIGHTMAP_MIN, LIGHTMAP_MAX = 32, 256
# 굽기 경고 "겹치는 UV"가 난 메시
REGENERATE_LIGHTMAP_UV = ("SM_Mil_Trench_Wire_Barbed_Set_",)

mesh_tools = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def meshes_in_maps():
    found = {}
    for name in MAPS:
        unreal.EditorLoadingAndSavingUtils.load_map("/Game/Maps/" + name)
        for actor in actors.get_all_level_actors():
            for component in actor.get_components_by_class(unreal.StaticMeshComponent):
                mesh = component.get_editor_property("static_mesh")
                if mesh and mesh.get_path_name().startswith("/Game/"):
                    found[mesh.get_path_name()] = mesh
    return found.values()


def lightmap_resolution(mesh):
    extent = mesh.get_bounds().box_extent
    longest = 2.0 * max(extent.x, extent.y, extent.z)
    res = 2 ** int(math.ceil(math.log2(max(longest / TEXEL, 1.0))))
    return min(max(res, LIGHTMAP_MIN), LIGHTMAP_MAX)


def prepare(mesh):
    nanite = mesh.get_editor_property("nanite_settings")
    # 이미 처리한 메시(Nanite 꺼짐 + LOD 있음)는 건드리지 않음 → 다시 돌려도 같은 결과
    if not nanite.enabled and mesh.get_num_lods() > 1:
        return False
    # 원본은 Nanite용 고해상도(수십만~백만 삼각형). Nanite를 끄면 원본을 그대로 그리므로
    # LOD0을 Nanite 대체 메시(Nanite를 못 쓸 때 그리던 것)와 같은 삼각형 수로 줄인다
    fallback = mesh.get_num_triangles(0)
    source = mesh.get_static_mesh_description(0).get_triangle_count()
    base = min(1.0, fallback / max(source, 1))
    nanite.enabled = False
    mesh.set_editor_property("nanite_settings", nanite)

    if any(mesh.get_name().startswith(p) for p in REGENERATE_LIGHTMAP_UV):
        # 빌드 설정의 "라이트맵 UV 생성"(UV 0 → 채널 1)
        mesh_tools.set_generate_lightmap_uv(mesh, True)
        mesh.set_editor_property("light_map_coordinate_index", 1)

    options = unreal.StaticMeshReductionOptions()
    # LOD0만 원본 대비 비율, LOD1부터는 줄인 LOD0 대비 비율로 적용됨(엔진이 LOD0 결과에서 다시 줄임)
    options.reduction_settings = [unreal.StaticMeshReductionSettings(base if i == 0 else p, s) for i, (p, s) in enumerate(REDUCTION)]
    # 알림을 켜야 빌드가 끝날 때까지 기다림(끄면 LOD 수가 아직 1로 읽힘)
    mesh_tools.set_lods_with_notification(mesh, options, True)
    mesh.set_editor_property("light_map_resolution", lightmap_resolution(mesh))
    unreal.EditorAssetLibrary.save_loaded_asset(mesh)
    unreal.log("Prepared %s: source %d tris, LODs %s, lightmap %d" % (
        mesh.get_name(), source, [mesh.get_num_triangles(i) for i in range(mesh.get_num_lods())], mesh.get_editor_property("light_map_resolution")))
    return True


if __name__ == "__main__":
    changed = sum(1 for mesh in meshes_in_maps() if prepare(mesh))
    unreal.log("Prepared %d static meshes" % changed)

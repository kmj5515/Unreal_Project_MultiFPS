"""맵 조명을 미리 굽는(Lightmass) 설정으로 맞춘다. Lumen을 끈 프로젝트라 모든 맵이 이 설정을 따라야 한다.

- 해(DirectionalLight) · 하늘빛(SkyLight)을 Stationary로: 간접광 · 먼 그림자는 굽고, 가까운 그림자만 실시간(캐스케이드).
- LightmassImportanceVolume을 플레이 공간 + 결과 무대(WDMenuStage)에 맞춤: 그 안에만 촘촘히 굽고
  움직이는 캐릭터는 볼류메트릭 라이트맵에서 빛을 받는다. 없으면 먼 배경(±900m)까지 굽느라 품질이 흩어짐.
- 크기를 늘린 엔진 기본 도형(그레이박스)은 라이트맵 해상도를 크기에 맞춰 올림(기본 64는 큰 벽에서 뭉개짐).
- 맵 메시 머티리얼에 StaticLighting 사용 플래그를 켬(없으면 패키지에서 텍스처가 빠지고 회색 격자로 보임).

실행:
- 에디터 Cmd: py "<이 파일>" → 열린 맵에만 적용(저장은 직접).
- 커맨드릿(에디터 끈 채): UnrealEditor-Cmd.exe <uproject> -run=pythonscript -script="<이 파일>" → MAPS 전부 적용 · 저장.
굽기 자체는 그다음 ResavePackages -buildlighting (Docs/ImplementationNotes.md "구운 조명").
"""
import math

import unreal

MAPS = ["L_Outpost", "L_TestRange", "L_MainMenu", "L_Lobby", "L_WeaponShowcase"]
# cm. 이보다 먼 메시는 배경으로 보고 중요 영역에서 뺌
PLAY_RADIUS = 20000.0
# cm. 중요 영역 가장자리 여유, 위로는 점프 · 지붕 위까지
MARGIN = 500.0
HEADROOM = 1500.0
STAGE_HALF = 1500.0
# cm. 해 그림자를 실시간으로 그리는 거리, 그 너머는 구운 그림자
SUN_DYNAMIC_SHADOW = 8000.0
# 라이트맵 한 칸이 덮는 길이(cm). 큐브 UV는 한 장에 면 여섯 개를 3×2로 넣어 면당 1/3 폭
TEXEL = 25.0
LIGHTMAP_MIN, LIGHTMAP_MAX = 32, 1024
BASIC_SHAPES = "/Engine/BasicShapes/"
VOLUME_LABEL = "LightmassImportance"

actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def lights(level_actors):
    for actor in level_actors:
        if isinstance(actor, unreal.DirectionalLight):
            component = actor.light_component
            component.set_editor_property("mobility", unreal.ComponentMobility.STATIONARY)
            component.set_editor_property("dynamic_shadow_distance_stationary_light", SUN_DYNAMIC_SHADOW)
        elif isinstance(actor, unreal.SkyLight):
            component = actor.light_component
            # 실시간 캡처는 Movable 전용이라 끄고 굽는 쪽으로
            component.set_editor_property("real_time_capture", False)
            component.set_editor_property("mobility", unreal.ComponentMobility.STATIONARY)


def material_usage(level_actors):
    """구운 조명을 받는 메시의 머티리얼에 StaticLighting 사용 플래그를 켜고 저장한다.

    플래그가 없으면 에디터는 몰래 켜고 넘어가지만 패키지 게임은 기본 머티리얼(회색 격자)로 그린다.
    플래그는 부모(베이스) 머티리얼에 있으므로 인스턴스를 거슬러 올라가 켠다.
    """
    done = set()
    changed = 0
    for actor in level_actors:
        for component in actor.get_components_by_class(unreal.StaticMeshComponent):
            if component.get_editor_property("mobility") == unreal.ComponentMobility.MOVABLE:
                continue
            for material in component.get_materials():
                base = material.get_base_material() if material else None
                if not base or base.get_path_name() in done or not base.get_path_name().startswith("/Game/"):
                    continue
                done.add(base.get_path_name())
                if base.get_editor_property("used_with_static_lighting"):
                    continue
                unreal.MaterialEditingLibrary.set_material_usage(base, unreal.MaterialUsage.MATUSAGE_STATIC_LIGHTING)
                unreal.EditorAssetLibrary.save_loaded_asset(base, False)
                changed += 1
    return changed


def pow2_at_least(value):
    return 2 ** int(math.ceil(math.log2(max(value, 1.0))))


def lightmaps(level_actors):
    count = 0
    for actor in level_actors:
        if not isinstance(actor, unreal.StaticMeshActor):
            continue
        component = actor.static_mesh_component
        mesh = component.get_editor_property("static_mesh")
        if not mesh or not mesh.get_path_name().startswith(BASIC_SHAPES):
            continue
        _, extent = actor.get_actor_bounds(False)
        longest = 2.0 * max(extent.x, extent.y, extent.z)
        faces_across = 3.0 if "Cube" in mesh.get_name() else 1.0
        res = min(max(pow2_at_least(longest * faces_across / TEXEL), LIGHTMAP_MIN), LIGHTMAP_MAX)
        component.set_editor_property("override_light_map_res", True)
        component.set_editor_property("overridden_light_map_res", res)
        count += 1
    return count


def play_bounds(level_actors):
    lo = [math.inf] * 3
    hi = [-math.inf] * 3

    def grow(origin, extent):
        for i, axis in enumerate("xyz"):
            lo[i] = min(lo[i], getattr(origin, axis) - getattr(extent, axis))
            hi[i] = max(hi[i], getattr(origin, axis) + getattr(extent, axis))

    for actor in level_actors:
        if isinstance(actor, unreal.StaticMeshActor):
            origin, extent = actor.get_actor_bounds(False)
            if max(abs(origin.x) + extent.x, abs(origin.y) + extent.y) > PLAY_RADIUS:
                continue
            grow(origin, extent)
        elif isinstance(actor, (unreal.WDMenuStage, unreal.PlayerStart)):
            grow(actor.get_actor_location(), unreal.Vector(STAGE_HALF, STAGE_HALF, STAGE_HALF / 3))
    if lo[0] == math.inf:
        return None
    lo = [lo[0] - MARGIN, lo[1] - MARGIN, lo[2] - MARGIN]
    hi = [hi[0] + MARGIN, hi[1] + MARGIN, hi[2] + HEADROOM]
    return lo, hi


def importance_volume(level_actors):
    bounds = play_bounds(level_actors)
    if not bounds:
        return None
    lo, hi = bounds
    volume = next((a for a in level_actors if isinstance(a, unreal.LightmassImportanceVolume)), None)
    if volume is None:
        volume = actors.spawn_actor_from_class(unreal.LightmassImportanceVolume, unreal.Vector(0, 0, 0))
        volume.set_actor_label(VOLUME_LABEL)
        volume.set_folder_path("Lighting")
    center = unreal.Vector(*[(l + h) / 2 for l, h in zip(lo, hi)])
    volume.set_actor_location(center, False, False)
    volume.set_actor_scale3d(unreal.Vector(1, 1, 1))
    # 새 볼륨의 브러시는 반경 100cm 상자 → 배율로 크기를 맞춤
    _, extent = volume.get_actor_bounds(False)
    volume.set_actor_scale3d(unreal.Vector(*[(h - l) / 2 / getattr(extent, axis) for l, h, axis in zip(lo, hi, "xyz")]))
    return lo, hi


def apply():
    level_actors = actors.get_all_level_actors()
    lights(level_actors)
    shaped = lightmaps(level_actors)
    bounds = importance_volume(level_actors)
    usage = material_usage(level_actors)
    unreal.log("Baked lighting setup: %d basic-shape lightmaps, %d materials flagged, importance %s" % (shaped, usage, bounds))


def apply_all():
    for name in MAPS:
        unreal.EditorLoadingAndSavingUtils.load_map("/Game/Maps/" + name)
        unreal.log("== " + name)
        apply()
        unreal.EditorLoadingAndSavingUtils.save_current_level()


if __name__ == "__main__":
    if unreal.is_editor() and not unreal.SystemLibrary.is_unattended():
        apply()
    else:
        apply_all()

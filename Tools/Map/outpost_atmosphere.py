# L_Outpost 해 · 하늘 · 안개 · 후처리. dress_outpost.dress()가 부르고, 에디터 Cmd에 py "<이 파일>"로 따로 돌리면
# 열린 맵에만 적용한다(저장은 직접). 해 방향 · 색을 바꾸면 조명을 다시 구울 것(baked_lighting.py 설명).
# 먼 배경(dress_details.backdrop)은 언릿이라 해 방향을 재질 파라미터로 받는다: 여기서 같이 맞춘다.
import unreal

# 늦은 오후: 낮게 비스듬히 들어와 벽 그림자가 길고 빛이 따뜻하다. 그늘은 하늘빛으로 푸르게
SUN_ROTATION = unreal.Rotator(pitch=-27.0, yaw=-35.0, roll=0.0)
SUN_COLOR = unreal.LinearColor(1.0, 0.84, 0.66, 1.0)
SUN_LUX = 10.0
SKY_INTENSITY = 0.8
SKY_COLOR = unreal.LinearColor(0.83, 0.87, 1.0, 1.0)

# 기본값(Rayleigh 0.0331 · Mie 0.004 · 다중 산란 1)보다 천정은 파랗게, 지평선은 먼지로 옅게
ATMOSPHERE = {
    "rayleigh_scattering_scale": 0.045,
    "mie_scattering_scale": 0.006,
    "mie_anisotropy": 0.8,
    "multi_scattering_factor": 0.6,
}

# 0.015는 40m 너머가 뿌옇게 바래 멀리 선 사람이 묻혔음. 해 쪽을 보면 모래빛 역광(방향 산란)
FOG = {
    "fog_density": 0.008,
    "fog_height_falloff": 0.15,
    "start_distance": 1500.0,
    "fog_inscattering_luminance": unreal.LinearColor(0.62, 0.52, 0.4, 1.0),
    "directional_inscattering_luminance": unreal.LinearColor(1.0, 0.72, 0.42, 1.0),
    "directional_inscattering_exponent": 6.0,
    "directional_inscattering_start_distance": 3000.0,
}

# 밝은 곳은 따뜻하게 · 그늘은 살짝 차게(색 대비), 대비 · AO를 올려 바닥 소품이 붙어 보이게
POST = {
    "bloom_intensity": 0.45,
    "vignette_intensity": 0.35,
    "white_temp": 6000.0,
    "color_contrast": unreal.Vector4(1.1, 1.1, 1.1, 1.0),
    "color_saturation": unreal.Vector4(1.08, 1.05, 1.0, 1.0),
    "color_gain_highlights": unreal.Vector4(1.04, 1.0, 0.94, 1.0),
    "color_gain_shadows": unreal.Vector4(0.94, 0.98, 1.06, 1.0),
    "ambient_occlusion_intensity": 0.75,
    "ambient_occlusion_radius": 120.0,
    # 자동 노출 적응 범위(EV100, DefaultEngine ExtendDefaultLuminanceRange라 EV 단위). 해 · 하늘이 어두운 값(10 lux)이라
    # 해 든 곳 평균이 EV -1.2쯤, 그늘만 보면 -4.6까지 내려가 기본 범위(-10~20)면 3stop 넘게 밝혀 총 · 벽이 하얗게 날렸음.
    # 그늘에선 해 든 곳보다 약 1.3stop만 밝힘
    "auto_exposure_min_brightness": -2.5,
    "auto_exposure_max_brightness": -0.5,
}

POST_LABEL = "PostProcess"
POST_FOLDER = "Dressing/Lighting"
CLOUD_LABEL = "Clouds"
BACKDROP_MATERIAL = "/Game/Materials/Environment/MI_Outpost_Backdrop"

actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def set_props(target, values):
    for key, value in values.items():
        target.set_editor_property(key, value)


def sun_direction():
    """땅에서 해를 향하는 단위 벡터(빛이 나아가는 방향의 반대)."""
    return SUN_ROTATION.get_forward_vector() * -1.0


def post_volume(level_actors):
    volume = next((a for a in level_actors if isinstance(a, unreal.PostProcessVolume) and a.get_actor_label() == POST_LABEL), None)
    if volume is None:
        volume = actors.spawn_actor_from_class(unreal.PostProcessVolume, unreal.Vector(0, 0, 0))
        volume.set_actor_label(POST_LABEL)
        volume.set_folder_path(POST_FOLDER)
    volume.set_editor_property("unbound", True)
    settings = volume.get_editor_property("settings")
    for name, value in POST.items():
        settings.set_editor_property("override_" + name, True)
        settings.set_editor_property(name, value)
    volume.set_editor_property("settings", settings)


def backdrop_sun():
    if not unreal.EditorAssetLibrary.does_asset_exist(BACKDROP_MATERIAL):
        return
    instance = unreal.load_asset(BACKDROP_MATERIAL)
    d = sun_direction()
    unreal.MaterialEditingLibrary.set_material_instance_vector_parameter_value(instance, "SunDirection", unreal.LinearColor(d.x, d.y, d.z, 0.0))
    color = unreal.LinearColor(SUN_COLOR.r, SUN_COLOR.g, SUN_COLOR.b, 1.0)
    unreal.MaterialEditingLibrary.set_material_instance_vector_parameter_value(instance, "SunColor", color)
    unreal.MaterialEditingLibrary.update_material_instance(instance)
    unreal.EditorAssetLibrary.save_loaded_asset(instance)


def apply():
    level_actors = actors.get_all_level_actors()
    for actor in level_actors:
        if isinstance(actor, unreal.DirectionalLight):
            actor.set_actor_rotation(SUN_ROTATION, False)
            component = actor.light_component
            component.set_light_color(SUN_COLOR)
            component.set_intensity(SUN_LUX)
        elif isinstance(actor, unreal.SkyLight):
            component = actor.light_component
            component.set_intensity(SKY_INTENSITY)
            component.set_light_color(SKY_COLOR)
        elif isinstance(actor, unreal.SkyAtmosphere):
            set_props(actor.get_components_by_class(unreal.SkyAtmosphereComponent)[0], ATMOSPHERE)
        elif isinstance(actor, unreal.ExponentialHeightFog):
            set_props(actor.component, FOG)

    # 구름은 확장성 최고(Epic)에서만 그려짐(DefaultScalability.ini)
    if not any(isinstance(actor, unreal.VolumetricCloud) for actor in level_actors):
        cloud = actors.spawn_actor_from_class(unreal.VolumetricCloud, unreal.Vector(0, 0, 0))
        cloud.set_actor_label(CLOUD_LABEL)
        cloud.set_folder_path(POST_FOLDER)
    post_volume(level_actors)
    backdrop_sun()
    unreal.log("Outpost atmosphere applied")


if __name__ == "__main__":
    apply()

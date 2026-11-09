"""요원 초상화 1단계: Quantum 캐릭터 모듈을 요원마다 다르게 조합해 상반신을 렌더한다(색 + 가림 마스크 → Render/<요원>.png, RGBA).
렌더가 되는 커맨드릿에서만 돈다(에디터를 끄고):
  UnrealEditor-Cmd "<uproject>" -run=pythonscript -script="<이 파일>" -AllowCommandletRendering -unattended
다음: py -3 compose_portraits.py(배경 · 테두리 합성) → import_portraits.py(텍스처로 가져오기).
빈 임시 레벨에 띄워 찍고 저장하지 않는다. 맵 · 에셋은 건드리지 않음.
"""
import os
import struct
import zlib

import unreal as ue

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "Render")
SIZE = 768
# 씬 캡처는 자동 노출 없이 노출 1로 찍힌다 → 조명 세기(칸델라)를 그에 맞춘 작은 값으로 둔다
LIGHT_SCALE = float(os.environ.get("PORTRAIT_LIGHT", "2"))
MODULES = "/Game/QuantumCharacter/Mesh/Modules/SKM_"
ANIMS = "/Game/Characters/Heroes/Mannequin/Animations/Locomotion/"
# 요원별 모습: 장비 모듈, 자세(애님 · 시점 초), 몸 돌림(도, +는 카메라 기준 왼쪽 어깨가 앞), 테두리 빛 색(역할 색)
AGENTS = {
    # 돌파: 가벼운 차림(조끼만), 총 든 자세
    "Volt": dict(modules=["Head", "Arms", "Shirt_RolledUp_Blue", "Jeans", "Bulletproof_Bege"], cap=False,
                 rifle=True, anim=ANIMS + "Rifle/MM_Rifle_Idle_Hipfire", time=1.0, turn=28, rim=(1.0, 0.66, 0.18)),
    # 전략: 모자 · 파우치, 편히 선 자세
    "Atlas": dict(modules=["Head", "Arms", "Shirt_RolledUp_Blue", "Jeans", "Bulletproof_Bege", "Drops_1_Bege"], cap=True,
                  anim="/Game/QuantumCharacter/Demo/Animations/A_MM_Idle", time=2.0, turn=-24, rim=(0.62, 0.45, 1.0)),
    # 수비: 장비 가득(파우치 · 홀스터 · 등 패치)
    "Warden": dict(modules=["Head", "Arms", "Shirt_RolledUp_Blue", "Jeans", "Bulletproof_Bege", "Drops_1_Bege",
                            "Holster_Hard_Bege", "Patch_Back"], cap=False,
                   anim=ANIMS + "Unarmed/MM_Unarmed_Idle_Ready", time=1.5, turn=18, rim=(0.35, 0.72, 1.0)),
}

actors = ue.get_editor_subsystem(ue.EditorActorSubsystem)

# 부위 색은 게임과 같게 요원 데이터(FWDAgentAppearance)에서 읽는다 — set_agent_appearance.py가 넣은 값
AGENT_DATA = {"Volt": "DA_Agent_Entry", "Atlas": "DA_Agent_Strategist", "Warden": "DA_Agent_Guardian"}
# 머티리얼 파라미터 이름(add_recolor_params.py, AWDCharacter와 같음) ← Appearance 필드
COLOR_PARAMS = {"SkinTone": "skin_tone", "TopColor": "top_color", "BottomColor": "bottom_color", "GearColor": "gear_color"}


def apply_colors(component, appearance):
    # 머티리얼마다 자기 부위 파라미터만 있어 네 색을 모두 넣어도 해당 부위만 바뀐다
    for index in range(component.get_num_materials()):
        material = component.get_material(index)
        if not material:
            continue
        dynamic = component.create_dynamic_material_instance(index, material)
        for param, field in COLOR_PARAMS.items():
            dynamic.set_vector_parameter_value(param, appearance.get_editor_property(field))


def write_png(path, width, height, rgba):
    def chunk(tag, data):
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)
    rows = b"".join(b"\x00" + rgba[y * width * 4:(y + 1) * width * 4] for y in range(height))
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0))
                + chunk(b"IDAT", zlib.compress(rows, 6)) + chunk(b"IEND", b""))


def spawn_character(name, spec):
    anim = ue.load_asset(spec["anim"])
    appearance = ue.load_asset("/Game/Data/Agents/" + AGENT_DATA[name]).get_editor_property("appearance")
    parts = []
    for module in spec["modules"]:
        actor = actors.spawn_actor_from_class(ue.SkeletalMeshActor, ue.Vector(0, 0, 0), ue.Rotator(0, 0, -90 + spec["turn"]))
        component = actor.skeletal_mesh_component
        component.set_editor_property("animation_mode", ue.AnimationMode.ANIMATION_SINGLE_NODE)
        data = component.get_editor_property("animation_data")
        data.set_editor_property("anim_to_play", anim)
        data.set_editor_property("saved_position", spec["time"])
        data.set_editor_property("saved_play_rate", 0.0)
        component.set_editor_property("animation_data", data)
        # 메시를 마지막에 넣어야 InitAnim이 위 애님 시점으로 포즈를 계산한다
        component.set_skeletal_mesh_asset(ue.load_asset(MODULES + module))
        apply_colors(component, appearance)
        parts.append(actor)
    head = parts[0].skeletal_mesh_component
    if spec["cap"]:
        cap = actors.spawn_actor_from_class(ue.StaticMeshActor, ue.Vector(0, 0, 0))
        # 고정(Static)이면 움직이는 머리에 붙지 않는다
        cap.static_mesh_component.set_mobility(ue.ComponentMobility.MOVABLE)
        cap.static_mesh_component.set_static_mesh(ue.load_asset("/Game/QuantumCharacter/Mesh/Modules/SM_Cap_Bege"))
        apply_colors(cap.static_mesh_component, appearance)
        # 모자 메시는 원점이 기본 자세 머리 뼈 위치이고 방향은 컴포넌트 공간 그대로 → 머리 뼈 기준 상대 변환으로 바꿔 붙인다
        skeleton = ue.load_asset(MODULES + "Head").skeleton
        head_ref = ue.AnimPoseExtensions.get_bone_pose(ue.AnimPoseExtensions.get_reference_pose(skeleton), "head", ue.AnimPoseSpaces.WORLD)
        relative = ue.Transform(head_ref.translation, ue.Rotator(0, 0, 0), ue.Vector(1, 1, 1)).multiply(head_ref.inverse())
        cap.attach_to_component(head, "head", ue.AttachmentRule.SNAP_TO_TARGET, ue.AttachmentRule.SNAP_TO_TARGET,
                                ue.AttachmentRule.KEEP_WORLD, False)
        cap.root_component.set_relative_transform(relative, False, True)
        parts.append(cap)
    if spec.get("rifle"):
        # 무기 BP와 같은 모델 · 손잡이(build_weapon_models.py의 Rifle Grip): 손 소켓에 Grip⁻¹로 붙인다
        rifle = actors.spawn_actor_from_class(ue.SkeletalMeshActor, ue.Vector(0, 0, 0))
        rifle.skeletal_mesh_component.set_skeletal_mesh_asset(ue.load_asset("/Game/FPS_Weapon_Bundle/Weapons/Meshes/AR4/SK_AR4"))
        rifle.attach_to_component(head, "Weapon", ue.AttachmentRule.SNAP_TO_TARGET, ue.AttachmentRule.SNAP_TO_TARGET,
                                  ue.AttachmentRule.KEEP_WORLD, False)
        grip = ue.Transform(ue.Vector(0, -0.7, -0.9), ue.Rotator(0, 0, 0), ue.Vector(1, 1, 1))
        rifle.root_component.set_relative_transform(grip.inverse(), False, True)
        parts.append(rifle)
    return parts, head.get_socket_location("head")


def light(cls, location, color, intensity, radius=600):
    actor = actors.spawn_actor_from_class(cls, location)
    component = actor.get_component_by_class(ue.LightComponent)
    component.set_light_color(ue.LinearColor(color[0], color[1], color[2], 1.0))
    component.set_intensity(intensity * LIGHT_SCALE)
    if hasattr(component, "set_attenuation_radius"):
        component.set_attenuation_radius(radius)
    return actor


def capture(head, parts, rim):
    # 머리를 위 1/3에 두고 가슴까지: 카메라는 정면 약간 위, 좁은 화각(인물 렌즈)
    target = head + ue.Vector(0, 0, -16)
    eye = target + ue.Vector(150, 0, 6)
    rotation = ue.MathLibrary.find_look_at_rotation(eye, target)
    lights = [
        light(ue.PointLight, head + ue.Vector(90, 70, 50), (1.0, 0.94, 0.86), 6),
        light(ue.PointLight, head + ue.Vector(80, -90, -10), (0.7, 0.78, 0.9), 1.6),
        light(ue.PointLight, head + ue.Vector(-70, -40, 40), rim, 10),
        light(ue.PointLight, head + ue.Vector(-70, 60, 20), rim, 6),
    ]
    camera = actors.spawn_actor_from_class(ue.SceneCapture2D, eye, rotation)
    component = camera.capture_component2d
    component.set_editor_property("fov_angle", 30.0)
    component.set_editor_property("capture_every_frame", False)
    component.set_editor_property("capture_on_movement", False)
    component.set_editor_property("primitive_render_mode", ue.SceneCapturePrimitiveRenderMode.PRM_USE_SHOW_ONLY_LIST)
    component.set_editor_property("show_only_actors", parts)
    settings = component.get_editor_property("post_process_settings")
    for name, value in (("bloom_intensity", 0.0), ("vignette_intensity", 0.0), ("motion_blur_amount", 0.0)):
        settings.set_editor_property("override_" + name, True)
        settings.set_editor_property(name, value)
    component.set_editor_property("post_process_settings", settings)
    world = ue.get_editor_subsystem(ue.UnrealEditorSubsystem).get_editor_world()

    color_target = ue.RenderingLibrary.create_render_target2d(world, SIZE, SIZE, ue.TextureRenderTargetFormat.RTF_RGBA8_SRGB)
    component.set_editor_property("texture_target", color_target)
    component.set_editor_property("capture_source", ue.SceneCaptureSource.SCS_FINAL_COLOR_LDR)
    # 커맨드릿은 셰이더를 비동기로 컴파일해 첫 캡처는 기본 재질로 나온다: 한 번 찍어 요청을 띄우고 끝날 때까지 기다린 뒤 다시 찍는다
    component.capture_scene()
    ue.AutomationLibrary.finish_loading_before_screenshot()
    component.capture_scene()
    colors = ue.RenderingLibrary.read_render_target(world, color_target, False)

    # SceneColorHDR의 알파는 1 - 가림(아무것도 안 그린 곳이 1)
    mask_target = ue.RenderingLibrary.create_render_target2d(world, SIZE, SIZE, ue.TextureRenderTargetFormat.RTF_RGBA16F)
    component.set_editor_property("texture_target", mask_target)
    component.set_editor_property("capture_source", ue.SceneCaptureSource.SCS_SCENE_COLOR_HDR)
    component.capture_scene()
    mask = ue.RenderingLibrary.read_render_target_raw(world, mask_target, False)

    for actor in lights + [camera]:
        actor.destroy_actor()
    out = bytearray(SIZE * SIZE * 4)
    for i, (c, m) in enumerate(zip(colors, mask)):
        out[i * 4:i * 4 + 4] = bytes((c.r, c.g, c.b, max(0, min(255, int((1.0 - m.a) * 255 + 0.5)))))
    return bytes(out)


def render():
    os.makedirs(OUT, exist_ok=True)
    ue.get_editor_subsystem(ue.LevelEditorSubsystem).new_level("/Temp/PortraitStudio")
    for name, spec in AGENTS.items():
        parts, head = spawn_character(name, spec)
        image = capture(head, parts, spec["rim"])
        write_png(os.path.join(OUT, name + os.environ.get("PORTRAIT_SUFFIX", "") + ".png"), SIZE, SIZE, image)
        for actor in parts:
            actor.destroy_actor()
        ue.log("Portrait rendered: %s (head %s)" % (name, head))


render()

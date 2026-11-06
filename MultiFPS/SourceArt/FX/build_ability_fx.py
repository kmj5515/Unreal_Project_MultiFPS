"""능력 연출 재질 · 입자 메시를 만들어 BP에 넣는다(에디터 콘솔 `py "<이 파일>"`). 다시 돌려도 된다.

  SM_AuraMotes + M_AuraMotes  몸 둘레 알갱이(파티클 대신 재질 입자): 아주 작은(0.2cm) 사각형 MOTES개, 각 사각형 자리(중심)가 그 알갱이의
    씨앗이고 UV0이 모서리. 재질 정점 단계가 위치를 시간으로 올리고(WPO) 카메라를 보게 펼치며, 수명 · 씨앗은 Vertex Interpolator로
    픽셀 단계에 넘긴다. 컴포넌트는 몸 메시(원점 = 발)에 월드 회전 · 크기 1로 붙어 로컬 = 월드 방향 cm(WDAura::CreatePart).
    파라미터 Tint · CrossRatio(십자 비율) · RiseSpeed(초당 바퀴) · Stretch(세로 늘임) · Intensity.
      MI_HealMotes   회복: 초록 십자 · 빛점이 천천히(워든 구급상자 · 부활, UWDHealCueComponent)
      MI_SurgeMotes  아드레날린: 주황 불티가 빠르게 위로 스침(볼트 X, UWDSurgeCueComponent)
  M_HealRing   회복 발밑 고리(엔진 Plane 100cm): 테두리 원, 안쪽 옅은 빛, 바깥으로 퍼지는 물결, 도는 눈금.
  M_JamZone    전파 방해 경계 벽(엔진 원기둥, 반투명): 위로 흐르는 주사선 · 띠, 깨진 신호 조각, 바닥이 밝고 위로 사라짐,
               펼쳐질 때 아래에서 차오르고 끝날 때 걷힘(AWDFogZone이 StartTime · FadeStart · Height를 넣음).
  M_JamFloor   전파 방해 바닥 고리(엔진 Plane, 더하기): 경계선 · 점선 눈금 · 도는 탐지 스윕 · 퍼지는 동심원, 펼쳐질 때 바깥으로 자람.
알갱이 · 고리는 더하기 혼합 · 언릿. 생성자 대신 BP에 넣는다(시작 때 불린 에셋은 루트가 되어 이 스크립트가 재질을 다시 만들 때 멈춘다).
"""
import math
import os
import random

import unreal as ue

HERE = os.path.dirname(os.path.abspath(__file__))
FOLDER = "/Game/Materials/Abilities"
MESH_FOLDER = "/Game/Blueprints/Abilities"
assets = ue.EditorAssetLibrary
tools = ue.AssetToolsHelpers.get_asset_tools()
mel = ue.MaterialEditingLibrary

MOTES = 48
# 발 기준 cm(캡슐 반지름 34 · 키 176): 알갱이가 떠오르는 높이 범위와 몸에서 떨어진 거리
RISE_BOTTOM, RISE_HEIGHT = 0.0, 195.0
RADIUS_MIN, RADIUS_MAX = 24.0, 46.0
QUAD = 0.2
GREEN = (0.12, 1.0, 0.32)
AMBER = (1.0, 0.38, 0.04)
JAM_RED = (0.9, 0.12, 0.06)

# 씨앗은 사각형 가운데로 구한다: 모서리마다 다르면 한 알갱이의 네 정점이 서로 다른 크기 · 흔들림을 받아 찌그러진다.
# OBJ에서 x는 u를 따라 QUAD만큼 벌어져 있다(y는 네 모서리가 같음)
MOTE_SEED = "float seed = frac(sin(dot(float2(LocalPos.x - (UV.x - 0.5) * %(quad)f, LocalPos.y), float2(12.9898, 78.233))) * 43758.5453);" % {"quad": QUAD}
MOTE_LIFE = "float life = frac(saturate((LocalPos.z - %(bottom)f) / %(height)f) + Time * RiseSpeed);" % {"bottom": RISE_BOTTOM, "height": RISE_HEIGHT}

# 정점: 씨앗 자리에서 수명만큼 올리고, 흔들고, 카메라를 보게 펼친다. 반환은 WPO(cm, 월드)
MOTE_VERTEX = MOTE_SEED + MOTE_LIFE + """
float rise = %(bottom)f + life * %(height)f - LocalPos.z;
float3 sway = float3(sin(Time * 1.7 + seed * 40.0), cos(Time * 1.3 + seed * 30.0), 0.0) * 3.0;
float3 view = normalize(CamVec);
float3 right = normalize(cross(float3(0, 0, 1), view) + float3(1e-4, 0, 0));
float3 up = cross(view, right);
float size = lerp(6.0, 2.5, life) * (0.7 + 0.6 * seed);
float2 corner = UV - 0.5;
return float3(0, 0, rise) + sway + (right * corner.x - up * corner.y * Stretch) * size;
""" % {"bottom": RISE_BOTTOM, "height": RISE_HEIGHT}

MOTE_DATA = MOTE_SEED + MOTE_LIFE + """
return float2(life, seed);
"""

# 픽셀: CrossRatio만큼 십자, 나머지는 빛점, 둘레에 옅은 번짐. 생기고 사라질 때 흐려짐
MOTE_PIXEL = """
float life = Data.x;
float seed = Data.y;
float2 p = (UV - 0.5) * 2.0;
float fade = smoothstep(0.0, 0.12, life) * (1.0 - smoothstep(0.6, 1.0, life));
float bar1 = (1.0 - smoothstep(0.14, 0.22, abs(p.x))) * (1.0 - smoothstep(0.65, 0.75, abs(p.y)));
float bar2 = (1.0 - smoothstep(0.14, 0.22, abs(p.y))) * (1.0 - smoothstep(0.65, 0.75, abs(p.x)));
float r2 = dot(p, p);
float core = seed > 1.0 - CrossRatio ? saturate(bar1 + bar2) : exp(-r2 * 9.0);
// 번짐이 사각형 가장자리에서 잘려 네모가 보이지 않게 둥글게 0으로 내린다
float shape = (core + exp(-r2 * 4.0) * 0.35) * (1.0 - smoothstep(0.6, 1.0, sqrt(r2)));
float flicker = 0.8 + 0.2 * sin(Time * 9.0 + seed * 50.0);
float3 colour = lerp(Tint.rgb, lerp(Tint.rgb, float3(1.0, 1.0, 1.0), 0.7), saturate(core - 0.8));
return colour * shape * fade * flicker;
"""

# 회복 바닥 고리: UV 가운데가 발밑. 반지름 1 = Plane 가장자리. pow는 음수 밑에서 NaN이라 제곱은 곱으로
RING_PIXEL = """
float2 p = (UV - 0.5) * 2.0;
float r = length(p);
float d = (r - 0.82) / 0.035;
float rim = exp(-d * d);
float inner = (1.0 - smoothstep(0.0, 0.85, r)) * 0.12;
float pulse = frac(Time * 0.6);
float dw = (r - pulse * 0.85) / 0.05;
float wave = exp(-dw * dw) * (1.0 - pulse) * 0.8;
float angle = atan2(p.y, p.x) / 6.2831853;
float dt = (r - 0.93) / 0.02;
float ticks = step(0.5, frac(angle * 16.0 + Time * 0.15)) * exp(-dt * dt) * 0.8;
float edge = 1.0 - smoothstep(0.95, 1.0, r);
return Tint.rgb * (rim + inner + wave + ticks) * edge;
"""

# 방해 벽: 엔진 원기둥 로컬(지름 · 높이 100, 가운데 원점). 반환은 불투명도. 뚜껑(법선이 위아래)은 지운다
JAM_WALL = """
float h = saturate(Local.z / 100.0 + 0.5);
float hcm = h * Height;
float ang = atan2(Local.y, Local.x) / 6.2831853 + 0.5;
float age = Time - StartTime;
float reveal = saturate(age / 0.8);
float grow = 1.0 - smoothstep(reveal - 0.08, reveal, h);
float fadeOut = 1.0 - saturate((Time - FadeStart) / 0.5);
float side = 1.0 - step(0.5, abs(NormalZ));
float ds = (frac((hcm - Time * 40.0) / 14.0) - 0.5) / 0.08;
float scan = exp(-ds * ds) * 0.1;
float band = pow(0.5 + 0.5 * sin(hcm / 70.0 - Time * 2.0), 8.0) * 0.3;
float2 cell = floor(float2(ang * 120.0, hcm / 22.0));
float tick = floor(Time * 10.0);
float noise = frac(sin(dot(cell + tick * float2(3.1, 7.7), float2(12.9898, 78.233))) * 43758.5453);
float glitch = step(0.985, noise) * 0.55;
float dr = (h - frac(age * 0.25)) / 0.012;
float sweep = exp(-dr * dr) * 0.2;
float bottom = exp(-h * 6.0) * 0.35;
float top = 1.0 - smoothstep(0.5, 1.0, h);
float body = (0.02 + scan + band + glitch + sweep + bottom + Rim * 0.2) * top * grow;
float df = (h - reveal) / 0.02;
float front = exp(-df * df) * (1.0 - reveal) * 2.0;
return saturate((body + front) * side * fadeOut);
"""

# 방해 바닥: 엔진 Plane UV. 반지름 1 = Radius cm. 반환은 밝기
JAM_FLOOR = """
float2 p = (UV - 0.5) * 2.0;
float r = length(p);
float rcm = r * Radius;
float age = Time - StartTime;
float edge = Radius * saturate(age / 0.6);
float fadeOut = 1.0 - saturate((Time - FadeStart) / 0.5);
float inside = step(rcm, edge);
float d = (rcm - edge) / 6.0;
float rim = exp(-d * d);
float ang = atan2(p.y, p.x) / 6.2831853 + 0.5;
float dash = step(0.45, frac(ang * Radius / 40.0));
float d2 = (rcm - (edge - 28.0)) / 3.0;
float ticks = exp(-d2 * d2) * dash * 0.6;
float sweep = pow(saturate(1.0 - frac(ang - Time * 0.2)), 14.0) * 0.16 * inside;
float dr = (frac(rcm / 300.0 - Time * 0.3) - 0.5) / 0.02;
float rings = exp(-dr * dr) * 0.06 * inside;
float glow = smoothstep(edge - 150.0, edge, rcm) * inside * 0.1;
return (rim + ticks + sweep + rings + glow) * fadeOut * (1.0 - step(1.0, r));
"""


def connect(a, a_out, b, b_in):
    # 연결 실패는 조용히 넘어가므로 확인한다(AIWorkNotes)
    if not mel.connect_material_expressions(a, a_out, b, b_in):
        ue.log_error("AbilityFX: material connect failed %s.%s -> %s.%s" % (a.get_name(), a_out, b.get_name(), b_in))


def write_motes_obj():
    """MOTES개의 0.2cm 사각형. 자리는 몸 둘레 고리 위 아무 데나, 높이는 떠오르는 범위 안에 고르게(처음부터 흩어져 보이게)."""
    rng = random.Random(7)
    lines = ["# SM_AuraMotes (build_ability_fx.py)", "o SM_AuraMotes", "s off"]
    faces = []
    for i in range(MOTES):
        angle = rng.uniform(0.0, 2.0 * math.pi)
        radius = rng.uniform(RADIUS_MIN, RADIUS_MAX)
        x, y = math.cos(angle) * radius, math.sin(angle) * radius
        z = RISE_BOTTOM + RISE_HEIGHT * (i + rng.random()) / MOTES
        base = i * 4
        for du, dv in ((0, 0), (1, 0), (1, 1), (0, 1)):
            # UE OBJ 가져오기는 Y를 뒤집으므로 (x, -y, z)로 쓴다(../obj_mesh.py)
            lines.append("v %.4f %.4f %.4f" % (x + (du - 0.5) * QUAD, -y, z + (dv - 0.5) * QUAD))
            lines.append("vt %d %d" % (du, dv))
        lines.append("vn 0 -1 0")
        faces.append("f %d/%d/%d %d/%d/%d %d/%d/%d %d/%d/%d" % tuple(
            v for k in (1, 2, 3, 4) for v in (base + k, base + k, i + 1)))
    path = os.path.join(HERE, "SM_AuraMotes.obj")
    with open(path, "w") as file:
        file.write("\n".join(lines + ["usemtl SM_AuraMotes_Glow"] + faces) + "\n")
    return path


def import_motes():
    task = ue.AssetImportTask()
    task.filename = write_motes_obj()
    task.destination_path = MESH_FOLDER
    task.destination_name = "SM_AuraMotes"
    task.automated = True
    task.replace_existing = True
    task.save = True
    tools.import_asset_tasks([task])
    return ue.load_asset(MESH_FOLDER + "/SM_AuraMotes")


def new_material(name, blend=ue.BlendMode.BLEND_ADDITIVE):
    path = FOLDER + "/" + name
    if assets.does_asset_exist(path):
        material = ue.load_asset(path)
        mel.delete_all_material_expressions(material)
    else:
        material = tools.create_asset(name, FOLDER, ue.Material, ue.MaterialFactoryNew())
    material.set_editor_property("blend_mode", blend)
    material.set_editor_property("shading_model", ue.MaterialShadingModel.MSM_UNLIT)
    material.set_editor_property("two_sided", True)
    return material


def finish(material):
    mel.recompile_material(material)
    assets.save_asset(material.get_path_name(), only_if_is_dirty=False)
    return material


def custom(material, x, y, code, output, names, description):
    node = mel.create_material_expression(material, ue.MaterialExpressionCustom, x, y)
    node.set_editor_property("code", code)
    node.set_editor_property("output_type", output)
    node.set_editor_property("description", description)
    inputs = []
    for name in names:
        entry = ue.CustomInput()
        entry.set_editor_property("input_name", name)
        inputs.append(entry)
    node.set_editor_property("inputs", inputs)
    return node


def expression(material, cls, x, y, **props):
    node = mel.create_material_expression(material, cls, x, y)
    for key, value in props.items():
        node.set_editor_property(key, value)
    return node


def scalar(material, name, default, x, y):
    return expression(material, ue.MaterialExpressionScalarParameter, x, y, parameter_name=name, default_value=default)


def tint(material, colour, x, y):
    return expression(material, ue.MaterialExpressionVectorParameter, x, y, parameter_name="Tint",
                      default_value=ue.LinearColor(colour[0], colour[1], colour[2], 1.0))


def feed(node, sources):
    """{입력 이름: 식} 을 커스텀 노드에 잇는다."""
    for name, source in sources.items():
        connect(source, "", node, name)


def emissive(material, source, x, y, default):
    """source × Intensity 파라미터를 발광에 연결."""
    out = expression(material, ue.MaterialExpressionMultiply, x + 200, y)
    connect(source, "", out, "A")
    connect(scalar(material, "Intensity", default, x, y + 120), "", out, "B")
    mel.connect_material_property(out, "", ue.MaterialProperty.MP_EMISSIVE_COLOR)


def build_motes():
    material = new_material("M_AuraMotes")
    local = expression(material, ue.MaterialExpressionLocalPosition, -1000, 0)
    uv0 = expression(material, ue.MaterialExpressionTextureCoordinate, -1000, 120, coordinate_index=0)
    # CameraVector는 정점 셰이더에 없다: 카메라 위치 - 정점 위치로 직접 구한다(빼기를 그래프에서 해야 LWC가 float3로 내려옴)
    camera = expression(material, ue.MaterialExpressionSubtract, -1000, 240)
    connect(expression(material, ue.MaterialExpressionCameraPositionWS, -1200, 220), "", camera, "A")
    connect(expression(material, ue.MaterialExpressionWorldPosition, -1200, 300), "", camera, "B")
    time = expression(material, ue.MaterialExpressionTime, -1000, 360)
    rise_speed = scalar(material, "RiseSpeed", 0.3, -1000, 480)
    stretch = scalar(material, "Stretch", 1.0, -1000, 560)
    float3 = ue.CustomMaterialOutputType.CMOT_FLOAT3
    vertex = custom(material, -600, 0, MOTE_VERTEX, float3, ("LocalPos", "UV", "CamVec", "Time", "RiseSpeed", "Stretch"), "MoteOffset")
    feed(vertex, {"LocalPos": local, "UV": uv0, "CamVec": camera, "Time": time, "RiseSpeed": rise_speed, "Stretch": stretch})
    mel.connect_material_property(vertex, "", ue.MaterialProperty.MP_WORLD_POSITION_OFFSET)

    data = custom(material, -600, 300, MOTE_DATA, ue.CustomMaterialOutputType.CMOT_FLOAT2, ("LocalPos", "UV", "Time", "RiseSpeed"), "MoteLife")
    feed(data, {"LocalPos": local, "UV": uv0, "Time": time, "RiseSpeed": rise_speed})
    # 정점에서 구한 값을 픽셀 단계로(파이썬에 커스텀 UV 핀이 노출되지 않아 Vertex Interpolator)
    interpolated = expression(material, ue.MaterialExpressionVertexInterpolator, -450, 500)
    connect(data, "", interpolated, "")
    pixel = custom(material, -300, 400, MOTE_PIXEL, float3, ("UV", "Data", "Time", "Tint", "CrossRatio"), "MoteGlow")
    feed(pixel, {"UV": uv0, "Data": interpolated, "Time": time, "Tint": tint(material, GREEN, -600, 650),
                 "CrossRatio": scalar(material, "CrossRatio", 0.55, -600, 780)})
    emissive(material, pixel, 0, 400, 3.0)
    return finish(material)


def motes_instance(name, parent, colour, cross_ratio, rise_speed, stretch, strength):
    path = FOLDER + "/" + name
    instance = ue.load_asset(path) if assets.does_asset_exist(path) else tools.create_asset(
        name, FOLDER, ue.MaterialInstanceConstant, ue.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(instance, parent)
    mel.set_material_instance_vector_parameter_value(instance, "Tint", ue.LinearColor(colour[0], colour[1], colour[2], 1.0))
    for key, value in (("CrossRatio", cross_ratio), ("RiseSpeed", rise_speed), ("Stretch", stretch), ("Intensity", strength)):
        mel.set_material_instance_scalar_parameter_value(instance, key, value)
    mel.update_material_instance(instance)
    assets.save_asset(path, only_if_is_dirty=False)
    return instance


def build_heal_ring():
    material = new_material("M_HealRing")
    pixel = custom(material, -300, 0, RING_PIXEL, ue.CustomMaterialOutputType.CMOT_FLOAT3, ("UV", "Time", "Tint"), "HealRing")
    feed(pixel, {"UV": expression(material, ue.MaterialExpressionTextureCoordinate, -600, 0, coordinate_index=0),
                 "Time": expression(material, ue.MaterialExpressionTime, -600, 120),
                 "Tint": tint(material, GREEN, -600, 240)})
    emissive(material, pixel, 0, 0, 1.1)
    return finish(material)


def zone_inputs(material):
    """AWDFogZone이 동적 인스턴스로 넣는 값. 기본값은 다 펼쳐진 상태(에디터 미리보기)."""
    return {"Time": expression(material, ue.MaterialExpressionTime, -900, 0),
            "StartTime": scalar(material, "StartTime", -10000.0, -900, 100),
            "FadeStart": scalar(material, "FadeStart", 10000000.0, -900, 200)}


def build_jam_wall():
    material = new_material("M_JamZone", ue.BlendMode.BLEND_TRANSLUCENT)
    sources = zone_inputs(material)
    normal_z = expression(material, ue.MaterialExpressionComponentMask, -700, 400, r=False, g=False, b=True)
    connect(expression(material, ue.MaterialExpressionVertexNormalWS, -900, 400), "", normal_z, "")
    sources.update({"Local": expression(material, ue.MaterialExpressionLocalPosition, -900, 300),
                    "NormalZ": normal_z,
                    "Rim": expression(material, ue.MaterialExpressionFresnel, -900, 500, exponent=3.0),
                    "Height": scalar(material, "Height", 600.0, -900, 600)})
    opacity = custom(material, -400, 200, JAM_WALL, ue.CustomMaterialOutputType.CMOT_FLOAT1, tuple(sources), "JamWall")
    feed(opacity, sources)
    # 벽 · 바닥에 닿는 곳은 옅게
    fade = expression(material, ue.MaterialExpressionDepthFade, -150, 200, fade_distance_default=150.0)
    connect(opacity, "", fade, "Opacity")
    mel.connect_material_property(fade, "", ue.MaterialProperty.MP_OPACITY)
    emissive(material, tint(material, JAM_RED, -400, -100), -200, -100, 1.0)
    return finish(material)


def build_jam_floor():
    material = new_material("M_JamFloor")
    sources = zone_inputs(material)
    sources.update({"UV": expression(material, ue.MaterialExpressionTextureCoordinate, -900, 300, coordinate_index=0),
                    "Radius": scalar(material, "Radius", 1200.0, -900, 400)})
    light = custom(material, -400, 200, JAM_FLOOR, ue.CustomMaterialOutputType.CMOT_FLOAT1, tuple(sources), "JamFloor")
    feed(light, sources)
    coloured = expression(material, ue.MaterialExpressionMultiply, -200, 200)
    connect(light, "", coloured, "A")
    connect(tint(material, JAM_RED, -400, 400), "", coloured, "B")
    emissive(material, coloured, 0, 200, 2.0)
    return finish(material)


def remove_if_unused(path):
    if not assets.does_asset_exist(path):
        return
    users = [u for u in assets.find_package_referencers_for_asset(path, False) if u != path]
    if users:
        ue.log_warning("AbilityFX: %s still used by %s" % (path, users))
    else:
        assets.delete_asset(path)


motes_mesh = import_motes()
motes = build_motes()
heal_motes = motes_instance("MI_HealMotes", motes, GREEN, 0.55, 0.3, 1.0, 3.0)
surge_motes = motes_instance("MI_SurgeMotes", motes, AMBER, 0.0, 0.9, 3.5, 2.5)
heal_ring = build_heal_ring()
jam_wall = build_jam_wall()
jam_floor = build_jam_floor()

character = ue.load_asset("/Game/Blueprints/Characters/BP_Character")
character_cdo = ue.get_default_object(character.generated_class())
heal_cue = character_cdo.get_editor_property("heal_cue")
heal_cue.set_editor_property("motes_mesh", motes_mesh)
heal_cue.set_editor_property("motes_material", heal_motes)
heal_cue.set_editor_property("ring_material", heal_ring)
surge_cue = character_cdo.get_editor_property("surge_cue")
surge_cue.set_editor_property("motes_mesh", motes_mesh)
surge_cue.set_editor_property("motes_material", surge_motes)
ue.BlueprintEditorLibrary.compile_blueprint(character)
assets.save_asset("/Game/Blueprints/Characters/BP_Character", only_if_is_dirty=False)

zone = ue.load_asset(MESH_FOLDER + "/BP_JamZone")
zone_cdo = ue.get_default_object(zone.generated_class())
zone_cdo.get_editor_property("volume").set_material(0, jam_wall)
zone_cdo.get_editor_property("floor").set_material(0, jam_floor)
ue.BlueprintEditorLibrary.compile_blueprint(zone)
assets.save_asset(MESH_FOLDER + "/BP_JamZone", only_if_is_dirty=False)

# 옛 회복 전용 알갱이(M_AuraMotes · SM_AuraMotes로 바뀜)
remove_if_unused(FOLDER + "/M_HealMotes")
remove_if_unused(MESH_FOLDER + "/SM_HealMotes")
ue.log("Ability FX built")

"""워든 의무 연출(회복받는 몸)을 만든다(에디터 콘솔 `py "<이 파일>"`). 다시 돌려도 된다.

  SM_HealMotes + M_HealMotes  몸 둘레에서 초록 십자 · 빛 알갱이가 발밑에서 머리 위로 흔들리며 떠오르다 사라진다.
    파이썬으로 나이아가라를 못 만들어(AIWorkNotes) 재질 입자로 만든다: 메시는 아주 작은(0.2cm) 사각형 MOTES개,
    각 사각형 자리(중심)가 그 알갱이의 씨앗이고 UV0이 모서리. 재질 정점 단계가 위치를 시간으로 올리고(WPO)
    카메라를 보게 펼치며, 수명 · 씨앗은 Vertex Interpolator로 픽셀 단계에 넘긴다. 컴포넌트는 몸 메시(원점 = 발)에 월드 회전 · 크기 1로 붙어 로컬 = 월드 방향 cm.
  M_HealRing  발밑 바닥 고리(엔진 Plane 100cm에 씌움): 테두리 원, 안쪽 옅은 빛, 바깥으로 퍼지는 물결, 도는 눈금.
  둘 다 더하기 혼합 · 언릿. UWDHealCueComponent(BP_Character의 HealCue)에 넣는다.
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

# 정점: 씨앗 자리에서 수명만큼 올리고, 흔들고, 카메라를 보게 펼친다. 반환은 WPO(cm, 월드)
# 씨앗은 사각형 가운데로 구한다: 모서리마다 다르면 한 알갱이의 네 정점이 서로 다른 크기 · 흔들림을 받아 찌그러진다.
# OBJ에서 x는 u를 따라 QUAD만큼 벌어져 있다(y는 네 모서리가 같음)
MOTE_SEED = "float seed = frac(sin(dot(float2(LocalPos.x - (UV.x - 0.5) * %(quad)f, LocalPos.y), float2(12.9898, 78.233))) * 43758.5453);" % {"quad": QUAD}

MOTE_VERTEX = MOTE_SEED + """
float life = frac(saturate((LocalPos.z - %(bottom)f) / %(height)f) + Time * 0.3);
float rise = %(bottom)f + life * %(height)f - LocalPos.z;
float3 sway = float3(sin(Time * 1.7 + seed * 40.0), cos(Time * 1.3 + seed * 30.0), 0.0) * 3.0;
float3 view = normalize(CamVec);
float3 right = normalize(cross(float3(0, 0, 1), view) + float3(1e-4, 0, 0));
float3 up = cross(view, right);
float size = lerp(6.0, 2.5, life) * (0.7 + 0.6 * seed);
float2 corner = UV - 0.5;
return float3(0, 0, rise) + sway + (right * corner.x - up * corner.y) * size;
""" % {"bottom": RISE_BOTTOM, "height": RISE_HEIGHT}

MOTE_DATA = MOTE_SEED + """
float life = frac(saturate((LocalPos.z - %(bottom)f) / %(height)f) + Time * 0.3);
return float2(life, seed);
""" % {"bottom": RISE_BOTTOM, "height": RISE_HEIGHT}

# 픽셀: 절반은 십자, 절반은 빛 알갱이, 둘레에 옅은 번짐. 생기고 사라질 때 흐려짐
MOTE_PIXEL = """
float life = Data.x;
float seed = Data.y;
float2 p = (UV - 0.5) * 2.0;
float fade = smoothstep(0.0, 0.12, life) * (1.0 - smoothstep(0.6, 1.0, life));
float bar1 = (1.0 - smoothstep(0.14, 0.22, abs(p.x))) * (1.0 - smoothstep(0.65, 0.75, abs(p.y)));
float bar2 = (1.0 - smoothstep(0.14, 0.22, abs(p.y))) * (1.0 - smoothstep(0.65, 0.75, abs(p.x)));
float r2 = dot(p, p);
float core = seed > 0.45 ? saturate(bar1 + bar2) : exp(-r2 * 9.0);
// 번짐이 사각형 가장자리에서 잘려 네모가 보이지 않게 둥글게 0으로 내린다
float shape = (core + exp(-r2 * 4.0) * 0.35) * (1.0 - smoothstep(0.6, 1.0, sqrt(r2)));
float flicker = 0.8 + 0.2 * sin(Time * 9.0 + seed * 50.0);
float3 colour = lerp(Green.rgb, float3(0.75, 1.0, 0.8), saturate(core - 0.8));
return colour * shape * fade * flicker;
"""

# 바닥 고리: UV 가운데가 발밑. 반지름 1 = Plane 가장자리
RING_PIXEL = """
float2 p = (UV - 0.5) * 2.0;
float r = length(p);
float rim = exp(-pow((r - 0.82) / 0.035, 2.0));
float inner = (1.0 - smoothstep(0.0, 0.85, r)) * 0.12;
float pulse = frac(Time * 0.6);
float wave = exp(-pow((r - pulse * 0.85) / 0.05, 2.0)) * (1.0 - pulse) * 0.8;
float angle = atan2(p.y, p.x) / 6.2831853;
float ticks = step(0.5, frac(angle * 16.0 + Time * 0.15)) * exp(-pow((r - 0.93) / 0.02, 2.0)) * 0.8;
float edge = 1.0 - smoothstep(0.95, 1.0, r);
return Green.rgb * (rim + inner + wave + ticks) * edge;
"""


def connect(a, a_out, b, b_in):
    # 연결 실패는 조용히 넘어가므로 확인한다(AIWorkNotes)
    if not mel.connect_material_expressions(a, a_out, b, b_in):
        ue.log_error("Medical: material connect failed %s.%s -> %s.%s" % (a.get_name(), a_out, b.get_name(), b_in))


def write_motes_obj():
    """MOTES개의 0.2cm 사각형. 자리는 몸 둘레 고리 위 아무 데나, 높이는 떠오르는 범위 안에 고르게(처음부터 흩어져 보이게)."""
    rng = random.Random(7)
    lines = ["# SM_HealMotes (build_medical_fx.py)", "o SM_HealMotes", "s off"]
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
    path = os.path.join(HERE, "SM_HealMotes.obj")
    with open(path, "w") as file:
        file.write("\n".join(lines + ["usemtl SM_HealMotes_Glow"] + faces) + "\n")
    return path


def import_motes():
    task = ue.AssetImportTask()
    task.filename = write_motes_obj()
    task.destination_path = MESH_FOLDER
    task.destination_name = "SM_HealMotes"
    task.automated = True
    task.replace_existing = True
    task.save = True
    tools.import_asset_tasks([task])
    mesh = ue.load_asset(MESH_FOLDER + "/SM_HealMotes")
    # 정점이 재질에서 움직이므로 그림자 · 충돌 없이, 위로 올라간 알갱이가 잘리지 않게 경계는 넉넉히(컴포넌트에서)
    return mesh


def new_material(name):
    path = FOLDER + "/" + name
    if assets.does_asset_exist(path):
        material = ue.load_asset(path)
        mel.delete_all_material_expressions(material)
    else:
        material = tools.create_asset(name, FOLDER, ue.Material, ue.MaterialFactoryNew())
    material.set_editor_property("blend_mode", ue.BlendMode.BLEND_ADDITIVE)
    material.set_editor_property("shading_model", ue.MaterialShadingModel.MSM_UNLIT)
    material.set_editor_property("two_sided", True)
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


def intensity(material, source, x, y, default):
    """source × Intensity 파라미터를 발광에 연결."""
    scale = expression(material, ue.MaterialExpressionScalarParameter, x, y + 120, parameter_name="Intensity", default_value=default)
    out = expression(material, ue.MaterialExpressionMultiply, x + 200, y)
    connect(source, "", out, "A")
    connect(scale, "", out, "B")
    mel.connect_material_property(out, "", ue.MaterialProperty.MP_EMISSIVE_COLOR)


def green(material, x, y):
    return expression(material, ue.MaterialExpressionVectorParameter, x, y, parameter_name="Green",
                      default_value=ue.LinearColor(GREEN[0], GREEN[1], GREEN[2], 1.0))


def build_motes():
    material = new_material("M_HealMotes")
    local = expression(material, ue.MaterialExpressionLocalPosition, -1000, 0)
    uv0 = expression(material, ue.MaterialExpressionTextureCoordinate, -1000, 120, coordinate_index=0)
    # CameraVector는 정점 셰이더에 없다: 카메라 위치 - 정점 위치로 직접 구한다(빼기를 그래프에서 해야 LWC가 float3로 내려옴)
    camera = expression(material, ue.MaterialExpressionSubtract, -1000, 240)
    connect(expression(material, ue.MaterialExpressionCameraPositionWS, -1200, 220), "", camera, "A")
    connect(expression(material, ue.MaterialExpressionWorldPosition, -1200, 300), "", camera, "B")
    time = expression(material, ue.MaterialExpressionTime, -1000, 360)
    float3 = ue.CustomMaterialOutputType.CMOT_FLOAT3
    vertex = custom(material, -600, 0, MOTE_VERTEX, float3, ("LocalPos", "UV", "CamVec", "Time"), "MoteOffset")
    for source, name in ((local, "LocalPos"), (uv0, "UV"), (camera, "CamVec"), (time, "Time")):
        connect(source, "", vertex, name)
    mel.connect_material_property(vertex, "", ue.MaterialProperty.MP_WORLD_POSITION_OFFSET)

    data = custom(material, -600, 300, MOTE_DATA, ue.CustomMaterialOutputType.CMOT_FLOAT2, ("LocalPos", "UV", "Time"), "MoteLife")
    connect(local, "", data, "LocalPos")
    connect(uv0, "", data, "UV")
    connect(time, "", data, "Time")
    # 정점에서 구한 값을 픽셀 단계로(파이썬에 커스텀 UV 핀이 노출되지 않아 Vertex Interpolator)
    uv1 = expression(material, ue.MaterialExpressionVertexInterpolator, -450, 500)
    connect(data, "", uv1, "")
    pixel = custom(material, -300, 400, MOTE_PIXEL, float3, ("UV", "Data", "Time", "Green"), "MoteGlow")
    connect(uv0, "", pixel, "UV")
    connect(uv1, "", pixel, "Data")
    connect(time, "", pixel, "Time")
    connect(green(material, -600, 650), "", pixel, "Green")
    intensity(material, pixel, 0, 400, 3.0)
    mel.recompile_material(material)
    assets.save_asset(material.get_path_name(), only_if_is_dirty=False)
    return material


def build_ring():
    material = new_material("M_HealRing")
    uv0 = expression(material, ue.MaterialExpressionTextureCoordinate, -600, 0, coordinate_index=0)
    time = expression(material, ue.MaterialExpressionTime, -600, 120)
    pixel = custom(material, -300, 0, RING_PIXEL, ue.CustomMaterialOutputType.CMOT_FLOAT3, ("UV", "Time", "Green"), "HealRing")
    connect(uv0, "", pixel, "UV")
    connect(time, "", pixel, "Time")
    connect(green(material, -600, 240), "", pixel, "Green")
    intensity(material, pixel, 0, 0, 1.1)
    mel.recompile_material(material)
    assets.save_asset(material.get_path_name(), only_if_is_dirty=False)
    return material


motes_mesh = import_motes()
motes_material = build_motes()
ring_material = build_ring()
# 생성자 대신 BP에 넣는다(UWDHealCueComponent 주석: 시작 때 불린 에셋은 루트가 되어 이 스크립트가 재질을 다시 만들 때 멈춘다)
character = ue.load_asset("/Game/Blueprints/Characters/BP_Character")
cue = ue.get_default_object(character.generated_class()).get_editor_property("heal_cue")
cue.set_editor_property("motes_mesh", motes_mesh)
cue.set_editor_property("motes_material", motes_material)
cue.set_editor_property("ring_material", ring_material)
ue.BlueprintEditorLibrary.compile_blueprint(character)
assets.save_asset("/Game/Blueprints/Characters/BP_Character", only_if_is_dirty=False)
ue.log("Medical FX built")

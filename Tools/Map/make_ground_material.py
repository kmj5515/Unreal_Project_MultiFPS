# 에디터 안에서 실행: L_Outpost를 연 채로 에디터 Cmd에 py "<이 파일>". 다시 돌려도 된다(배치가 바뀌면 다시 돌릴 것).
# 바닥(Floor) 전용 재질 M_Ground와 MI_Outpost_Ground:
#  - 자갈(Dirt_Rough) 사이를 모래(Mud_Soil을 모래색으로)가 "모래 높이"까지 메운다. 보이는 높이 = max(자갈 높이, 모래 높이)라
#    모래가 많은 곳은 큰 돌만 삐죽 나오고, 경계가 돌 모양을 따라 자연스럽다.
#  - 모래 높이는 큰 노이즈(32m · 9m 덩이, 바람에 쌓인 모래밭)와 벽 근처 마스크(T_GroundSandMask, 벽 · 건물 · 엄폐물 발치에
#    모래가 쌓임, 안쪽 모서리일수록 많이)로 정한다. 마스크는 레벨의 Geometry 상자들로 이 스크립트가 굽는다.
#  - POM(시차 차폐 매핑): 같은 높이로 시선을 따라 높이 맵을 훑어 돌이 솟아 보이게 한다. 실제 바닥은 평평(이동 · 판정 그대로).
#    거리 PomFade까지 서서히 끄고 낮음 품질에서는 끈다.
# 바닥은 위를 보는 면만 보이므로 위에서 투영하고 법선은 월드 공간으로 낸다. MilitaryTrench 텍스처는 가상 텍스처라 그래프 노드로
# 읽고, POM 반복은 가상 텍스처를 못 읽어 같은 높이 맵의 일반 텍스처 사본(_H1, 팩에 들어 있음)을 쓴다.
import math
import os
import struct
import zlib

import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
MATERIALS = "/Game/Materials/Environment"
MASTER = MATERIALS + "/M_Ground"
INSTANCE = MATERIALS + "/MI_Outpost_Ground"
ASSETS = "/Game/Maps/Outpost"
GRAVEL = "/Game/MilitaryTrench/Assets/Surfaces/Mil_Trench_Ground_Dirt_Rough_02/Textures/T_Mil_Trench_Ground_Dirt_Rough_02"
SAND = "/Game/MilitaryTrench/Assets/Surfaces/Mt_Slope_Ground_Mud_Soil_01/Textures/T_Mt_Slope_Ground_Mud_Soil_01"
NOISE = ASSETS + "/T_DustNoise"

# 마스크: 바닥 판(±75 × ±60m)을 25cm 한 칸으로. 벽 발치 모래 폭은 흐림 반지름(칸) × 3번
MASK_MIN = (-7500.0, -6000.0)
MASK_SIZE = (15000.0, 12000.0)
MASK_CELL = 25.0
MASK_BLUR = 3
# 땅에 닿은 상자만(지붕 · 윗층 제외)
MASK_MAX_BOTTOM = 30.0

MEL = unreal.MaterialEditingLibrary
assets = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()

POM = """
float2 uv = WP.xy / Tiling;
float2 dx = ddx(uv);
float2 dy = ddy(uv);

// 팩 높이 맵은 0.6~0.92에 몰려 있어(10% 0.67, 중간 0.77, 97% 0.9) 0~1로 펴서 HeightCm가 실제 돌 높이가 되게 한다
#define STONE(at) saturate((HeightTex.SampleGrad(HeightTexSampler, at, dx, dy).r - 0.6) * 3.1)

// 모래 높이(펴진 돌 높이 기준, 0 = 자갈만, 1 = 큰 돌 끝까지 덮음): 큰 모래밭 + 잔물결 + 벽 발치.
// 큰 노이즈는 중간 0.47 · 75% 0.62라 0.42~0.7을 펴면 맵의 3할쯤이 모래밭
float big = NoiseTex.SampleLevel(NoiseTexSampler, WP.xy / 3200.0 + 0.13, 0).r;
float small = NoiseTex.SampleLevel(NoiseTexSampler, WP.xy / 900.0 + 0.57, 0).r;
float wall = MaskTex.SampleLevel(MaskTexSampler, (WP.xy - MaskRect.xy) / MaskRect.zw, 0).r;
float sand = saturate(smoothstep(0.42, 0.7, big) * 0.85 + (small - 0.5) * 0.35 + wall * (0.8 + 0.4 * small) + SandBias);

// POM: 위가 1인 높이 맵을 모래 높이로 메운 면을 시선 방향으로 훑는다
float scale = HeightCm / Tiling * saturate(1.0 - Depth / Fade) * Quality;
if (scale > 1e-5)
{
    float3 V = normalize(CamVec);
    float vz = max(V.z, 0.2);
    float steps = round(lerp(MaxSteps, 6.0, vz));
    float2 delta = -V.xy / vz * scale / steps;
    float layer = 1.0 / steps;
    float2 cur = uv;
    float depth = 0.0;
    float surface = 1.0 - max(STONE(cur), sand);
    float2 prevUV = cur;
    float prevDepth = 0.0;
    float prevSurface = surface;
    [loop] for (int i = 0; i < 32; i++)
    {
        if (i >= steps || depth >= surface)
        {
            break;
        }
        prevUV = cur;
        prevDepth = depth;
        prevSurface = surface;
        cur += delta;
        depth += layer;
        surface = 1.0 - max(STONE(cur), sand);
    }
    // 마지막 두 걸음 사이에서 면을 만난 곳
    float after = surface - depth;
    float before = prevSurface - prevDepth;
    float w = after / (after - before + 1e-5);
    uv = lerp(cur, prevUV, saturate(w));
}

float stone = STONE(uv);
float sandWeight = smoothstep(-0.04, 0.06, sand - stone);
float bright = lerp(0.86, 1.08, big * 0.5 + NoiseTex.SampleLevel(NoiseTexSampler, WP.xy / 1700.0 + 0.31, 0).r * 0.5);
return float4(uv, sandWeight, bright);
"""


# ---------- 벽 발치 마스크 ----------

def geometry_footprints():
    """땅에 닿은 Geometry 상자(바닥 제외)의 네 모서리(XY)."""
    result = []
    for actor in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors():
        if not isinstance(actor, unreal.StaticMeshActor) or actor.get_actor_label() == "Floor":
            continue
        if not str(actor.get_folder_path()).startswith("Geometry"):
            continue
        mesh = actor.static_mesh_component.static_mesh
        if not mesh:
            continue
        transform = actor.get_actor_transform()
        box = mesh.get_bounding_box()
        scale = transform.scale3d
        bottom = transform.translation.z + box.min.z * scale.z
        if bottom > MASK_MAX_BOTTOM:
            continue
        yaw = math.radians(transform.rotation.rotator().yaw)
        cos, sin = math.cos(yaw), math.sin(yaw)
        corners = []
        for x, y in ((box.min.x, box.min.y), (box.max.x, box.min.y), (box.max.x, box.max.y), (box.min.x, box.max.y)):
            x, y = x * scale.x, y * scale.y
            corners.append((transform.translation.x + x * cos - y * sin, transform.translation.y + x * sin + y * cos))
        result.append(corners)
    return result


def inside(corners, px, py):
    # 볼록 사각형: 모든 변의 같은 쪽
    sign = 0
    for i in range(4):
        ax, ay = corners[i]
        bx, by = corners[(i + 1) % 4]
        cross = (bx - ax) * (py - ay) - (by - ay) * (px - ax)
        if cross != 0:
            if sign == 0:
                sign = 1 if cross > 0 else -1
            elif (cross > 0) != (sign > 0):
                return False
    return True


def box_blur(values, width, height, radius):
    """가로 · 세로 이동 평균. 세 번 하면 가우스에 가깝다."""
    span = 2 * radius + 1
    out = [0.0] * (width * height)
    for y in range(height):
        row = y * width
        total = sum(values[row + min(max(x, 0), width - 1)] for x in range(-radius, radius + 1))
        for x in range(width):
            out[row + x] = total / span
            total += values[row + min(x + radius + 1, width - 1)] - values[row + max(x - radius, 0)]
    final = [0.0] * (width * height)
    for x in range(width):
        total = sum(out[min(max(y, 0), height - 1) * width + x] for y in range(-radius, radius + 1))
        for y in range(height):
            final[y * width + x] = total / span
            total += out[min(y + radius + 1, height - 1) * width + x] - out[max(y - radius, 0) * width + x]
    return final


def write_png(path, width, height, pixels):
    """8비트 회색 PNG(편집기 파이썬엔 Pillow가 없다). 첫 줄이 Y 최소."""
    raw = b"".join(b"\x00" + bytes(pixels[y * width:(y + 1) * width]) for y in range(height))

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)

    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n")
        f.write(chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 0, 0, 0, 0)))
        f.write(chunk(b"IDAT", zlib.compress(raw, 9)))
        f.write(chunk(b"IEND", b""))


def bake_mask():
    width = int(MASK_SIZE[0] / MASK_CELL)
    height = int(MASK_SIZE[1] / MASK_CELL)
    occupied = [0.0] * (width * height)
    footprints = geometry_footprints()
    # PIE 중이거나 다른 맵이 열려 있으면 상자가 없다. 빈 마스크로 덮어쓰지 않는다
    if not footprints:
        raise RuntimeError("Ground: no Geometry boxes in the open level (open L_Outpost, stop PIE)")
    for corners in footprints:
        xs = [c[0] for c in corners]
        ys = [c[1] for c in corners]
        x0 = max(int((min(xs) - MASK_MIN[0]) / MASK_CELL), 0)
        x1 = min(int((max(xs) - MASK_MIN[0]) / MASK_CELL) + 1, width)
        y0 = max(int((min(ys) - MASK_MIN[1]) / MASK_CELL), 0)
        y1 = min(int((max(ys) - MASK_MIN[1]) / MASK_CELL) + 1, height)
        for y in range(y0, y1):
            py = MASK_MIN[1] + (y + 0.5) * MASK_CELL
            for x in range(x0, x1):
                if inside(corners, MASK_MIN[0] + (x + 0.5) * MASK_CELL, py):
                    occupied[y * width + x] = 1.0
    blurred = occupied
    for _ in range(3):
        blurred = box_blur(blurred, width, height, MASK_BLUR)
    # 벽 한 면에 붙은 곳이 약 0.5 → 1에 가깝게, 안쪽 모서리는 더 진하게(1에서 잘림)
    pixels = [min(int(v * 2.0 * 255.0 + 0.5), 255) for v in blurred]
    path = os.path.join(HERE, "Decals", "T_GroundSandMask.png")
    write_png(path, width, height, pixels)
    unreal.log("Ground: sand mask %dx%d from %d boxes" % (width, height, len(footprints)))
    return path


def import_mask(path):
    task = unreal.AssetImportTask()
    task.filename = path
    task.destination_path = ASSETS
    task.destination_name = "T_GroundSandMask"
    task.replace_existing = True
    task.automated = True
    task.save = False
    tools.import_asset_tasks([task])
    texture = unreal.load_asset(ASSETS + "/T_GroundSandMask")
    texture.set_editor_property("srgb", False)
    texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_GRAYSCALE)
    texture.set_editor_property("address_x", unreal.TextureAddress.TA_CLAMP)
    texture.set_editor_property("address_y", unreal.TextureAddress.TA_CLAMP)
    assets.save_loaded_asset(texture)
    return texture


# ---------- 재질 ----------

def build_master(sand_mask):
    if assets.does_asset_exist(MASTER):
        material = unreal.load_asset(MASTER)
        MEL.delete_all_material_expressions(material)
    else:
        material = tools.create_asset("M_Ground", MATERIALS, unreal.Material, unreal.MaterialFactoryNew())
    # 위에서 투영하므로 법선을 월드 축으로 바로 낸다(바닥 상자 윗면의 탄젠트 방향과 상관없이)
    material.set_editor_property("tangent_space_normal", False)

    def node(cls, **props):
        expression = MEL.create_material_expression(material, cls, 0, 0)
        for key, value in props.items():
            expression.set_editor_property(key, value)
        return expression

    def link(a, b, out="", inp=""):
        # 연결 실패는 조용히 넘어가므로 확인한다(AIWorkNotes)
        if not MEL.connect_material_expressions(a, out, b, inp):
            unreal.log_error("Ground: connect failed %s.%s -> %s.%s" % (a.get_name(), out, b.get_name(), inp))

    def binary(cls, a, b, out_a="", out_b=""):
        result = node(cls)
        link(a, result, out_a, "A")
        link(b, result, out_b, "B")
        return result

    def lerp(a, b, alpha, out_a="", out_b=""):
        result = node(unreal.MaterialExpressionLinearInterpolate)
        link(a, result, out_a, "A")
        link(b, result, out_b, "B")
        link(alpha, result, "", "Alpha")
        return result

    def mask(source, r, g, b, a=False):
        result = node(unreal.MaterialExpressionComponentMask, r=r, g=g, b=b, a=a)
        link(source, result)
        return result

    def scalar(name, value):
        return node(unreal.MaterialExpressionScalarParameter, parameter_name=name, default_value=value)

    def vector(name, value):
        return node(unreal.MaterialExpressionVectorParameter, parameter_name=name, default_value=unreal.LinearColor(*value))

    def constant(value):
        return node(unreal.MaterialExpressionConstant, r=value)

    # POM · 모래 계산
    custom = node(unreal.MaterialExpressionCustom, code=POM, output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT4, description="GroundPom")
    names = ("HeightTex", "NoiseTex", "MaskTex", "WP", "CamVec", "Depth", "Tiling", "HeightCm", "Fade", "MaxSteps", "MaskRect", "SandBias", "Quality")
    inputs = []
    for name in names:
        entry = unreal.CustomInput()
        entry.set_editor_property("input_name", name)
        inputs.append(entry)
    custom.set_editor_property("inputs", inputs)
    link(node(unreal.MaterialExpressionTextureObject, texture=unreal.load_asset(GRAVEL + "_H1")), custom, "", "HeightTex")
    link(node(unreal.MaterialExpressionTextureObject, texture=unreal.load_asset(NOISE)), custom, "", "NoiseTex")
    link(node(unreal.MaterialExpressionTextureObject, texture=sand_mask), custom, "", "MaskTex")
    link(node(unreal.MaterialExpressionWorldPosition), custom, "", "WP")
    link(node(unreal.MaterialExpressionCameraVectorWS), custom, "", "CamVec")
    link(node(unreal.MaterialExpressionPixelDepth), custom, "", "Depth")
    tiling = scalar("Tiling", 200.0)
    link(tiling, custom, "", "Tiling")
    # 큰 돌 높이(cm). 펴진 높이 1 = 이만큼
    link(scalar("HeightCm", 2.5), custom, "", "HeightCm")
    link(scalar("PomFade", 2000.0), custom, "", "Fade")
    link(scalar("PomSteps", 16.0), custom, "", "MaxSteps")
    rect = node(unreal.MaterialExpressionConstant4Vector, constant=unreal.LinearColor(MASK_MIN[0], MASK_MIN[1], MASK_SIZE[0], MASK_SIZE[1]))
    link(rect, custom, "", "MaskRect")
    link(scalar("SandBias", 0.0), custom, "", "SandBias")
    quality = node(unreal.MaterialExpressionQualitySwitch)
    link(constant(1.0), quality, "", "Default")
    link(constant(0.0), quality, "", "Low")
    link(quality, custom, "", "Quality")

    uv = mask(custom, True, True, False)
    sand_weight = mask(custom, False, False, True)
    bright = mask(custom, False, False, False, True)
    sand_uv = binary(unreal.MaterialExpressionMultiply, uv, binary(unreal.MaterialExpressionDivide, tiling, scalar("SandTiling", 250.0)))

    SamplerType = unreal.MaterialSamplerType

    def sample(prefix, suffix, sampler, at):
        expression = node(unreal.MaterialExpressionTextureSample, texture=unreal.load_asset(prefix + suffix), sampler_type=sampler)
        link(at, expression, "", "UVs")
        return expression

    def tinted(base, desaturation, tint):
        gray = node(unreal.MaterialExpressionDesaturation)
        link(base, gray, "RGB")
        link(desaturation, gray, "", "Fraction")
        return binary(unreal.MaterialExpressionMultiply, gray, tint)

    gravel_base = tinted(sample(GRAVEL, "_B", SamplerType.SAMPLERTYPE_VIRTUAL_COLOR, uv), scalar("GravelDesaturation", 0.3), vector("GravelTint", (0.66, 0.64, 0.6, 1)))
    sand_base = tinted(sample(SAND, "_B", SamplerType.SAMPLERTYPE_VIRTUAL_COLOR, sand_uv), scalar("SandDesaturation", 0.6), vector("SandTint", (1.35, 1.12, 0.82, 1)))
    base = binary(unreal.MaterialExpressionMultiply, lerp(gravel_base, sand_base, sand_weight), bright)
    MEL.connect_material_property(base, "", unreal.MaterialProperty.MP_BASE_COLOR)

    # 텍스처 U = 월드 X, V = 월드 Y(DirectX 노멀 맵의 초록 = +V)라 접선 공간 값이 곧 월드 X · Y
    gravel_normal = sample(GRAVEL, "_N", SamplerType.SAMPLERTYPE_VIRTUAL_NORMAL, uv)
    sand_normal = sample(SAND, "_N", SamplerType.SAMPLERTYPE_VIRTUAL_NORMAL, sand_uv)
    flat = node(unreal.MaterialExpressionConstant3Vector, constant=unreal.LinearColor(0, 0, 1, 1))
    soft_sand = lerp(flat, sand_normal, scalar("SandNormalStrength", 0.5), "", "RGB")
    normal = lerp(gravel_normal, soft_sand, sand_weight, "RGB")
    normalized = node(unreal.MaterialExpressionNormalize)
    link(normal, normalized)
    MEL.connect_material_property(normalized, "", unreal.MaterialProperty.MP_NORMAL)

    gravel_orm = sample(GRAVEL, "_ORM", SamplerType.SAMPLERTYPE_VIRTUAL_LINEAR_COLOR, uv)
    sand_orm = sample(SAND, "_ORM", SamplerType.SAMPLERTYPE_VIRTUAL_LINEAR_COLOR, sand_uv)
    orm = lerp(gravel_orm, sand_orm, sand_weight, "RGB", "RGB")
    MEL.connect_material_property(mask(orm, True, False, False), "", unreal.MaterialProperty.MP_AMBIENT_OCCLUSION)
    MEL.connect_material_property(mask(orm, False, True, False), "", unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.connect_material_property(constant(0.0), "", unreal.MaterialProperty.MP_METALLIC)

    MEL.layout_material_expressions(material)
    MEL.recompile_material(material)
    assets.save_loaded_asset(material)
    return material


def build_instance(master):
    # 바닥 상자 · 물리 재질(make_physical_materials.py)이 이 인스턴스를 가리키므로 지우지 않고 부모만 바꾼다
    if assets.does_asset_exist(INSTANCE):
        instance = unreal.load_asset(INSTANCE)
        instance.set_editor_property("texture_parameter_values", [])
        instance.set_editor_property("scalar_parameter_values", [])
        instance.set_editor_property("vector_parameter_values", [])
    else:
        instance = tools.create_asset("MI_Outpost_Ground", MATERIALS, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(instance, master)
    MEL.update_material_instance(instance)
    assets.save_loaded_asset(instance)
    return instance


if __name__ == "__main__":
    build_instance(build_master(import_mask(bake_mask())))
    unreal.log("Ground material done")

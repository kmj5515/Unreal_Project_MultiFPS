# 에디터 안에서 실행 (에디터 Cmd: py "<이 파일>")
# 늘린 상자에 입힐 월드 정렬 재질. 텍스처를 월드 좌표로 세 방향에서 투영해 상자 크기와 상관없이 같은 밀도로 깔린다.
# M_WorldAligned 하나와 표면별 인스턴스(MI_Outpost_*)를 /Game/Materials/Environment에 만든다.
# 다시 실행하면 재질 그래프와 인스턴스 값만 새로 채운다(에셋은 지우지 않아 자식 인스턴스 · 물리 재질 · 배치가 그대로).
# MilitaryTrench 텍스처는 가상 텍스처라 샘플러도 가상 텍스처 종류로 두고, 만든 콘크리트 텍스처도 가상 텍스처로 가져온다.
# 반복 깨기: 투영 좌표를 큰 노이즈로 살짝 휘고(DistortAmount), 위치마다 밝기 · 색을 달리하고(Macro*),
# 세로면 아래쪽에 흙때(Grime*)를 묻힌다. 노이즈는 흙먼지와 같은 T_DustNoise(256 fBm, 이음매 없음).
import os
import sys

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import dress_facades  # noqa: E402
from dress_facades import VARIANTS  # noqa: E402

FOLDER = "/Game/Materials/Environment"
MASTER = FOLDER + "/M_WorldAligned"
TRENCH = "/Game/MilitaryTrench/Assets"
NOISE = "/Game/Maps/Outpost/T_DustNoise"

MUD = TRENCH + "/Surfaces/Mt_Slope_Ground_Mud_Soil_01/Textures/T_Mt_Slope_Ground_Mud_Soil_01"
GRAVEL = TRENCH + "/Surfaces/Mil_Trench_Ground_Dirt_Rough_02/Textures/T_Mil_Trench_Ground_Dirt_Rough_02"
# make_wall_textures.py가 만든 회벽 · 콘크리트(Tools/Map/Textures/T_Concrete_*.png)
CONCRETE = FOLDER + "/Textures/T_Concrete"
TEXTURE_SOURCE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "Textures")

# 같은 재료는 같은 Tiling(콘크리트 계열 300, 흙은 바닥 모래와 같은 250): 다르면 맞닿은 곳에서 입자 크기가 툭 바뀌어 따로 붙인 것처럼 보임
# 이름 → 텍스처 경로 앞부분, Tiling(반복 길이 cm), Desaturation(0~1), Tint(색 곱), NormalStrength, 그리고 반복 깨기 값(없으면 재질 기본값)
# 바닥(MI_Outpost_Ground)은 자갈 · 모래 섞기와 POM을 하는 전용 재질이라 make_ground_material.py가 만든다
# 벽 한 면(10~20m) 안에서도 색이 바뀌게 얼룩 6m · 밝기 ±30%(0.14 · 15m는 벽이 한 색으로 보여 단조로웠음)
WALL = {"MacroStrength": 0.3, "MacroScale": 600.0, "GrimeStrength": 0.75}
SURFACES = {
    # 사이트를 두른 흙벽
    "Earth": dict(texture=MUD, Tiling=250.0, Desaturation=0.2, Tint=(0.8, 0.75, 0.68), NormalStrength=1.0, GrimeStrength=0.4),
    # 건물 · 바깥 벽 회벽. 색은 벽면 변형(dress_facades.VARIANTS)이 건물마다 바꾼다
    "Plaster": dict(texture=CONCRETE, Tiling=300.0, Desaturation=0.0, Tint=(1.3, 1.22, 1.08), NormalStrength=1.0, **WALL),
    # 엄폐 상자: 색을 칠한 블록
    "BlockGreen": dict(texture=MUD, Tiling=250.0, Desaturation=0.9, Tint=(0.6, 0.8, 0.45), NormalStrength=0.3, **WALL),
    "BlockRust": dict(texture=MUD, Tiling=250.0, Desaturation=0.9, Tint=(1.1, 0.55, 0.38), NormalStrength=0.3, **WALL),
    "BlockBlue": dict(texture=MUD, Tiling=250.0, Desaturation=0.9, Tint=(0.5, 0.68, 1.0), NormalStrength=0.3, **WALL),
    # 건물 장식: 처마 · 굽도리 · 창틀, 창유리, 단상
    "Trim": dict(texture=CONCRETE, Tiling=300.0, Desaturation=0.0, Tint=(0.62, 0.57, 0.5), NormalStrength=1.0, **WALL),
    "Window": dict(texture=MUD, Tiling=200.0, Desaturation=1.0, Tint=(0.05, 0.06, 0.07), NormalStrength=0.1, MacroStrength=0.0, GrimeStrength=0.0, DistortAmount=0.0),
    "Concrete": dict(texture=CONCRETE, Tiling=300.0, Desaturation=0.0, Tint=(0.78, 0.76, 0.72), NormalStrength=1.0, **WALL),
    # 맵 밖 산(dress_details.py): 크게 깔아 멀리서 무늬가 자글거리지 않게
    "FarGround": dict(texture=GRAVEL, Tiling=8000.0, Desaturation=0.35, Tint=(0.8, 0.7, 0.56), NormalStrength=0.4, GrimeStrength=0.0),
}

assets = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
MEL = unreal.MaterialEditingLibrary


def load_or_create(path, asset_class, factory):
    if assets.does_asset_exist(path):
        return unreal.load_asset(path)
    folder, name = path.rsplit("/", 1)
    return tools.create_asset(name, folder, asset_class, factory)


def import_wall_textures():
    """T_Concrete_B · _N · _ORM.png를 가상 텍스처로 가져온다(M_WorldAligned 샘플러가 가상 텍스처 종류)."""
    folder = CONCRETE.rsplit("/", 1)[0]
    settings = {
        "_B": (True, unreal.TextureCompressionSettings.TC_DEFAULT),
        "_N": (False, unreal.TextureCompressionSettings.TC_NORMALMAP),
        "_ORM": (False, unreal.TextureCompressionSettings.TC_MASKS),
    }
    for suffix, (srgb, compression) in settings.items():
        name = "T_Concrete" + suffix
        source = os.path.join(TEXTURE_SOURCE, name + ".png")
        if not os.path.exists(source):
            raise RuntimeError("%s 없음 — 먼저 make_wall_textures.py를 실행" % source)
        task = unreal.AssetImportTask()
        task.filename = source
        task.destination_path = folder
        task.destination_name = name
        task.replace_existing = True
        task.automated = True
        task.save = False
        tools.import_asset_tasks([task])
        texture = unreal.load_asset(folder + "/" + name)
        texture.set_editor_property("srgb", srgb)
        texture.set_editor_property("compression_settings", compression)
        texture.set_editor_property("virtual_texture_streaming", True)
        assets.save_loaded_asset(texture)


# 투영 좌표 휘기: 축(0=X면 → YZ, 1=Y면 → XZ, 2=Z면 → XY)마다 노이즈 두 장으로 U · V를 따로 민다. 단위: DistortAmount는 반복 한 칸 기준
UV_CODE = """
float3 p = WP / Tiling;
float2 uv = Axis < 0.5 ? p.yz : (Axis < 1.5 ? p.xz : p.xy);
float2 q = uv * (Tiling / DistortScale);
float a = NoiseTex.Sample(NoiseTexSampler, q).r;
float b = NoiseTex.Sample(NoiseTexSampler, q * 1.7 + float2(0.37, 0.61)).r;
return uv + (float2(a, b) - 0.47) * DistortAmount;
"""

# x = 얼룩(중간 약 0.47), y = 흙때 양(0~1).
# 얼룩: 노이즈 한 장(256 fBm)은 MacroScale마다 똑같이 반복돼 얼룩이 고르게 찍혀 보였다. 크기 비가 나누어떨어지지 않는 세 겹(×3.7 · ×1 · ×0.43)을
# 겹치고, 가장 큰 겹이 깨끗한 곳 · 얼룩진 곳을 갈라 얼룩이 몰려 있게 한다. 면이 향하는 축 하나로만 읽는다(세 축 섞기보다 싸고, 모서리는 어차피 좁음)
# 흙때는 세로면에서만, 바닥(z=0)에서 GrimeHeight cm까지 얼룩으로 들쭉날쭉하게
VAR_CODE = """
float3 w = Weights;
float2 p = (w.x >= w.y && w.x >= w.z) ? WP.yz : ((w.y >= w.z) ? WP.xz : WP.xy);
float region = NoiseTex.Sample(NoiseTexSampler, p / (MacroScale * 3.7) + 0.13).r;
float blot = NoiseTex.Sample(NoiseTexSampler, p / MacroScale + 0.61).r;
float fine = NoiseTex.Sample(NoiseTexSampler, p / (MacroScale * 0.43) + 0.29).r;
float stained = smoothstep(0.38, 0.62, region);
float macro = 0.47 + (blot - 0.47) * lerp(0.25, 1.5, stained) + (fine - 0.47) * 0.4 + (region - 0.47) * 0.5;
float vertical = saturate(1.0 - abs(N.z) * 2.0);
float rise = (GrimeHeight - WP.z) / GrimeHeight + (macro - 0.47) * 0.9;
float grime = saturate(rise);
return float2(macro, grime * grime * vertical * GrimeStrength);
"""


def build_master():
    material = load_or_create(MASTER, unreal.Material, unreal.MaterialFactoryNew())
    MEL.delete_all_material_expressions(material)

    def node(cls):
        # 위치는 마지막에 layout_material_expressions가 정리한다
        return MEL.create_material_expression(material, cls, 0, 0)

    def link(a, b, out="", inp=""):
        if not MEL.connect_material_expressions(a, out, b, inp):
            unreal.log_warning("WorldAligned: connect failed %s.%s -> %s.%s" % (a.get_name(), out, b.get_name(), inp))

    def binary(cls, a, b, out_a="", out_b=""):
        result = node(cls)
        link(a, result, out_a, "A")
        link(b, result, out_b, "B")
        return result

    def mask(source, r, g, b=False, out=""):
        result = node(unreal.MaterialExpressionComponentMask)
        result.set_editor_property("r", r)
        result.set_editor_property("g", g)
        result.set_editor_property("b", b)
        link(source, result, out)
        return result

    def scalar(name, value):
        result = node(unreal.MaterialExpressionScalarParameter)
        result.set_editor_property("parameter_name", name)
        result.set_editor_property("default_value", value)
        return result

    def vector(name, value):
        result = node(unreal.MaterialExpressionVectorParameter)
        result.set_editor_property("parameter_name", name)
        result.set_editor_property("default_value", unreal.LinearColor(*value))
        return result

    def lerp(a, b, alpha, out_a="", out_b="", out_alpha=""):
        result = node(unreal.MaterialExpressionLinearInterpolate)
        link(a, result, out_a, "A")
        link(b, result, out_b, "B")
        link(alpha, result, out_alpha, "Alpha")
        return result

    def custom(code, output_type, description, inputs):
        expression = node(unreal.MaterialExpressionCustom)
        expression.set_editor_property("code", code)
        expression.set_editor_property("output_type", output_type)
        expression.set_editor_property("description", description)
        entries = []
        for name in inputs:
            entry = unreal.CustomInput()
            entry.set_editor_property("input_name", name)
            entries.append(entry)
        expression.set_editor_property("inputs", entries)
        for name, source in inputs.items():
            link(source, expression, "", name)
        return expression

    position = node(unreal.MaterialExpressionWorldPosition)
    tiling = scalar("Tiling", 300.0)
    noise = node(unreal.MaterialExpressionTextureObject)
    noise.set_editor_property("texture", unreal.load_asset(NOISE))
    distort_scale = scalar("DistortScale", 900.0)
    distort_amount = scalar("DistortAmount", 0.15)

    # 면이 향하는 축의 가중치. 거듭제곱해 모서리의 섞임을 좁힌다
    vertex_normal = node(unreal.MaterialExpressionVertexNormalWS)
    absolute = node(unreal.MaterialExpressionAbs)
    link(vertex_normal, absolute)
    sharp = node(unreal.MaterialExpressionPower)
    link(absolute, sharp, "", "Base")
    sharp.set_editor_property("const_exponent", 8.0)
    total = node(unreal.MaterialExpressionDotProduct)
    link(sharp, total, "", "A")
    one = node(unreal.MaterialExpressionConstant3Vector)
    one.set_editor_property("constant", unreal.LinearColor(1, 1, 1, 1))
    link(one, total, "", "B")
    weights = binary(unreal.MaterialExpressionDivide, sharp, total)
    weight_by_axis = [mask(weights, True, False), mask(weights, False, True), mask(weights, False, False, True)]

    FLOAT2 = unreal.CustomMaterialOutputType.CMOT_FLOAT2
    uv_by_axis = []
    for axis in range(3):
        axis_value = node(unreal.MaterialExpressionConstant)
        axis_value.set_editor_property("r", float(axis))
        uv_by_axis.append(custom(UV_CODE, FLOAT2, "WallUV%d" % axis, {
            "NoiseTex": noise, "WP": position, "Tiling": tiling, "DistortScale": distort_scale,
            "DistortAmount": distort_amount, "Axis": axis_value}))

    variation = custom(VAR_CODE, FLOAT2, "WallVariation", {
        "NoiseTex": noise, "WP": position, "N": vertex_normal, "Weights": weights,
        "MacroScale": scalar("MacroScale", 1500.0), "GrimeHeight": scalar("GrimeHeight", 90.0),
        "GrimeStrength": scalar("GrimeStrength", 0.0)})
    macro = mask(variation, True, False)
    grime = mask(variation, False, True)

    # 가상 텍스처 샘플러는 기본 텍스처도 가상 텍스처여야 컴파일된다
    default_texture = GRAVEL

    def projected(param, sampler, suffix):
        texture = unreal.load_asset(default_texture + suffix)
        blended = None
        for uv, weight in zip(uv_by_axis, weight_by_axis):
            sample = node(unreal.MaterialExpressionTextureSampleParameter2D)
            sample.set_editor_property("parameter_name", param)
            sample.set_editor_property("texture", texture)
            sample.set_editor_property("sampler_type", sampler)
            link(uv, sample, "", "UVs")
            part = binary(unreal.MaterialExpressionMultiply, sample, weight, "RGB")
            blended = part if blended is None else binary(unreal.MaterialExpressionAdd, blended, part)
        return blended

    SamplerType = unreal.MaterialSamplerType
    base = projected("BaseColor", SamplerType.SAMPLERTYPE_VIRTUAL_COLOR, "_B")
    normal_map = projected("Normal", SamplerType.SAMPLERTYPE_VIRTUAL_NORMAL, "_N")
    orm = projected("ORM", SamplerType.SAMPLERTYPE_VIRTUAL_LINEAR_COLOR, "_ORM")

    gray = node(unreal.MaterialExpressionDesaturation)
    link(base, gray)
    link(scalar("Desaturation", 0.0), gray, "", "Fraction")
    tinted = binary(unreal.MaterialExpressionMultiply, gray, vector("Tint", (1, 1, 1, 1)))

    # 큰 얼룩: 노이즈(중간 0.47, 10~90% 0.25~0.74)를 펴서 밝기를 ±MacroStrength,
    # 밝은 쪽은 MacroTint(햇볕에 바랜 색), 어두운 쪽은 MacroDirtTint(때 탄 색)로
    centered = binary(unreal.MaterialExpressionSubtract, macro, scalar("MacroCenter", 0.47))
    spread = binary(unreal.MaterialExpressionMultiply, centered, scalar("MacroSpread", 4.0))
    clamped = node(unreal.MaterialExpressionClamp)
    link(spread, clamped)
    clamped.set_editor_property("min_default", -1.0)
    clamped.set_editor_property("max_default", 1.0)
    swing = binary(unreal.MaterialExpressionMultiply, clamped, scalar("MacroStrength", 0.1))
    unit = node(unreal.MaterialExpressionConstant)
    unit.set_editor_property("r", 1.0)
    brightness = binary(unreal.MaterialExpressionAdd, swing, unit)
    sun_faded = binary(unreal.MaterialExpressionMultiply, tinted, vector("MacroTint", (1.06, 1.0, 0.88, 1)))
    dirty_tone = binary(unreal.MaterialExpressionMultiply, tinted, vector("MacroDirtTint", (0.92, 0.84, 0.74, 1)))
    fade_alpha = node(unreal.MaterialExpressionSaturate)
    link(clamped, fade_alpha)
    dirt_alpha = node(unreal.MaterialExpressionSaturate)
    flip = node(unreal.MaterialExpressionConstant)
    flip.set_editor_property("r", -1.0)
    link(binary(unreal.MaterialExpressionMultiply, clamped, flip), dirt_alpha)
    toned = lerp(lerp(tinted, sun_faded, fade_alpha), dirty_tone, dirt_alpha)
    varied = binary(unreal.MaterialExpressionMultiply, toned, brightness)

    # 흙때: 땅 모래색 쪽으로 섞고 거칠게
    dirty = lerp(varied, vector("GrimeColor", (0.3, 0.23, 0.15, 1)), grime)
    MEL.connect_material_property(dirty, "", unreal.MaterialProperty.MP_BASE_COLOR)

    flat = node(unreal.MaterialExpressionConstant3Vector)
    flat.set_editor_property("constant", unreal.LinearColor(0, 0, 1, 1))
    bent = lerp(flat, normal_map, scalar("NormalStrength", 1.0))
    MEL.connect_material_property(bent, "", unreal.MaterialProperty.MP_NORMAL)

    MEL.connect_material_property(mask(orm, True, False), "", unreal.MaterialProperty.MP_AMBIENT_OCCLUSION)
    rough = lerp(mask(orm, False, True), scalar("GrimeRoughness", 1.0), grime)
    MEL.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.connect_material_property(mask(orm, False, False, True), "", unreal.MaterialProperty.MP_METALLIC)

    MEL.layout_material_expressions(material)
    MEL.recompile_material(material)
    assets.save_loaded_asset(material)
    return material


def build_instances(master):
    # 목록에서 빠진 표면의 옛 인스턴스는 지운다. 다른 스크립트가 만드는 것(벽면 변형 · 먼 배경 · 바닥)은 남긴다
    others = set(VARIANTS) | {"Backdrop", "Ground"}
    for path in assets.list_assets(FOLDER, recursive=False):
        name = path.rsplit("/", 1)[1].split(".")[0]
        if name.startswith("MI_Outpost_") and name[len("MI_Outpost_"):] not in SURFACES and name[len("MI_Outpost_"):] not in others:
            assets.delete_asset(path)
    made = []
    for name, values in SURFACES.items():
        values = dict(values)
        path = "%s/MI_Outpost_%s" % (FOLDER, name)
        instance = load_or_create(path, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        # 물리 재질(make_physical_materials.py)은 인스턴스 속성이라 값 지우기로 사라지지 않는다
        MEL.clear_all_material_instance_parameters(instance)
        MEL.set_material_instance_parent(instance, master)
        texture = values.pop("texture")
        for param, suffix in (("BaseColor", "_B"), ("Normal", "_N"), ("ORM", "_ORM")):
            MEL.set_material_instance_texture_parameter_value(instance, param, unreal.load_asset(texture + suffix))
        tint = values.pop("Tint")
        MEL.set_material_instance_vector_parameter_value(instance, "Tint", unreal.LinearColor(tint[0], tint[1], tint[2], 1.0))
        for param, value in values.items():
            MEL.set_material_instance_scalar_parameter_value(instance, param, value)
        MEL.update_material_instance(instance)
        assets.save_loaded_asset(instance)
        made.append(path)
    return made


import_wall_textures()
made = build_instances(build_master())
# 벽면 변형(건물마다 회벽 색)은 원본 인스턴스 값을 따라가야 한다
dress_facades.ensure_variants()
unreal.log("Outpost materials: %s" % ", ".join(made))

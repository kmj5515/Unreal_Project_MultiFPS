# 에디터 안에서 실행 (에디터 Cmd: py "<이 파일>")
# 늘린 상자에 입힐 월드 정렬 재질. 텍스처를 월드 좌표로 세 방향에서 투영해 상자 크기와 상관없이 같은 밀도로 깔린다.
# M_WorldAligned 하나와 표면별 인스턴스(MI_Outpost_*)를 /Game/Materials/Environment에 만든다. 다시 실행하면 새로 만든다.
# MilitaryTrench 텍스처는 가상 텍스처라 샘플러도 가상 텍스처 종류로 둔다.
import os
import sys

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from dress_facades import VARIANTS  # noqa: E402

FOLDER = "/Game/Materials/Environment"
MASTER = FOLDER + "/M_WorldAligned"
TRENCH = "/Game/MilitaryTrench/Assets"

MUD = TRENCH + "/Surfaces/Mt_Slope_Ground_Mud_Soil_01/Textures/T_Mt_Slope_Ground_Mud_Soil_01"
# 이름: (텍스처 경로 앞부분, 반복 길이 cm, 채도 빼기 0~1, 색 곱, 노멀 세기)
SURFACES = {
    "Ground": (TRENCH + "/Surfaces/Mil_Trench_Ground_Dirt_Rough_02/Textures/T_Mil_Trench_Ground_Dirt_Rough_02", 400.0, 0.3, (0.72, 0.7, 0.65), 1.0),
    # 사이트를 두른 흙벽
    "Earth": (MUD, 350.0, 0.2, (0.8, 0.75, 0.68), 1.0),
    # 건물 · 바깥 벽: 흙 텍스처의 색을 빼고 밝혀 요철을 줄인 회벽. 팩의 다른 텍스처는 한 장짜리 아틀라스라 반복하면 무늬가 깨진다
    "Plaster": (MUD, 300.0, 0.75, (1.3, 1.22, 1.08), 0.35),
    # 엄폐 상자: 색을 칠한 블록
    "BlockGreen": (MUD, 250.0, 0.9, (0.6, 0.8, 0.45), 0.3),
    "BlockRust": (MUD, 250.0, 0.9, (1.1, 0.55, 0.38), 0.3),
    "BlockBlue": (MUD, 250.0, 0.9, (0.5, 0.68, 1.0), 0.3),
    # 건물 장식: 처마 · 굽도리 · 창틀, 창유리, 단상
    "Trim": (MUD, 250.0, 0.85, (0.62, 0.57, 0.5), 0.4),
    "Window": (MUD, 200.0, 1.0, (0.05, 0.06, 0.07), 0.1),
    "Concrete": (MUD, 250.0, 0.9, (0.78, 0.76, 0.72), 0.5),
    # 맵 밖 산(dress_details.py): 크게 깔아 멀리서 무늬가 자글거리지 않게
    "FarGround": (TRENCH + "/Surfaces/Mil_Trench_Ground_Dirt_Rough_02/Textures/T_Mil_Trench_Ground_Dirt_Rough_02", 8000.0, 0.35, (0.8, 0.7, 0.56), 0.4),
}

assets = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
MEL = unreal.MaterialEditingLibrary


def recreate(path, asset_class, factory):
    if assets.does_asset_exist(path):
        assets.delete_asset(path)
    folder, name = path.rsplit("/", 1)
    return tools.create_asset(name, folder, asset_class, factory)


def build_master():
    material = recreate(MASTER, unreal.Material, unreal.MaterialFactoryNew())

    def node(cls):
        # 위치는 마지막에 layout_material_expressions가 정리한다
        return MEL.create_material_expression(material, cls, 0, 0)

    def link(a, b, out="", inp=""):
        MEL.connect_material_expressions(a, out, b, inp)

    def binary(cls, a, b, out_a="", out_b=""):
        result = node(cls)
        link(a, result, out_a, "A")
        link(b, result, out_b, "B")
        return result

    def mask(source, r, g, b):
        result = node(unreal.MaterialExpressionComponentMask)
        result.set_editor_property("r", r)
        result.set_editor_property("g", g)
        result.set_editor_property("b", b)
        link(source, result)
        return result

    def scalar(name, value):
        result = node(unreal.MaterialExpressionScalarParameter)
        result.set_editor_property("parameter_name", name)
        result.set_editor_property("default_value", value)
        return result

    position = node(unreal.MaterialExpressionWorldPosition)
    uvw = binary(unreal.MaterialExpressionDivide, position, scalar("Tiling", 300.0))
    # 면이 바라보는 축을 뺀 나머지 두 축이 UV
    uv_by_axis = [mask(uvw, False, True, True), mask(uvw, True, False, True), mask(uvw, True, True, False)]

    # 면이 향하는 축의 가중치. 거듭제곱해 모서리의 섞임을 좁힌다
    normal = node(unreal.MaterialExpressionVertexNormalWS)
    absolute = node(unreal.MaterialExpressionAbs)
    link(normal, absolute)
    sharp = node(unreal.MaterialExpressionPower)
    link(absolute, sharp, "", "Base")
    sharp.set_editor_property("const_exponent", 8.0)
    total = node(unreal.MaterialExpressionDotProduct)
    link(sharp, total, "", "A")
    one = node(unreal.MaterialExpressionConstant3Vector)
    one.set_editor_property("constant", unreal.LinearColor(1, 1, 1, 1))
    link(one, total, "", "B")
    weights = binary(unreal.MaterialExpressionDivide, sharp, total)
    weight_by_axis = [mask(weights, True, False, False), mask(weights, False, True, False), mask(weights, False, False, True)]

    # 가상 텍스처 샘플러는 기본 텍스처도 가상 텍스처여야 컴파일된다
    default_texture = SURFACES["Ground"][0]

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

    tint = node(unreal.MaterialExpressionVectorParameter)
    tint.set_editor_property("parameter_name", "Tint")
    tint.set_editor_property("default_value", unreal.LinearColor(1, 1, 1, 1))
    gray = node(unreal.MaterialExpressionDesaturation)
    link(base, gray)
    link(scalar("Desaturation", 0.0), gray, "", "Fraction")
    MEL.connect_material_property(binary(unreal.MaterialExpressionMultiply, gray, tint), "", unreal.MaterialProperty.MP_BASE_COLOR)

    flat = node(unreal.MaterialExpressionConstant3Vector)
    flat.set_editor_property("constant", unreal.LinearColor(0, 0, 1, 1))
    bent = node(unreal.MaterialExpressionLinearInterpolate)
    link(flat, bent, "", "A")
    link(normal_map, bent, "", "B")
    link(scalar("NormalStrength", 1.0), bent, "", "Alpha")
    MEL.connect_material_property(bent, "", unreal.MaterialProperty.MP_NORMAL)

    MEL.connect_material_property(mask(orm, True, False, False), "", unreal.MaterialProperty.MP_AMBIENT_OCCLUSION)
    MEL.connect_material_property(mask(orm, False, True, False), "", unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.connect_material_property(mask(orm, False, False, True), "", unreal.MaterialProperty.MP_METALLIC)

    MEL.layout_material_expressions(material)
    MEL.recompile_material(material)
    assets.save_loaded_asset(material)
    return material


def build_instances(master):
    # 목록에서 빠진 표면의 옛 인스턴스는 지운다. 다른 스크립트가 만드는 것(벽면 변형 · 먼 배경)은 남긴다
    others = set(VARIANTS) | {"Backdrop"}
    for path in assets.list_assets(FOLDER, recursive=False):
        name = path.rsplit("/", 1)[1].split(".")[0]
        if name.startswith("MI_Outpost_") and name[len("MI_Outpost_"):] not in SURFACES and name[len("MI_Outpost_"):] not in others:
            assets.delete_asset(path)
    made = []
    for name, (texture, tiling, desaturation, tint, normal_strength) in SURFACES.items():
        path = "%s/MI_Outpost_%s" % (FOLDER, name)
        instance = recreate(path, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        MEL.set_material_instance_parent(instance, master)
        for param, suffix in (("BaseColor", "_B"), ("Normal", "_N"), ("ORM", "_ORM")):
            MEL.set_material_instance_texture_parameter_value(instance, param, unreal.load_asset(texture + suffix))
        MEL.set_material_instance_scalar_parameter_value(instance, "Tiling", tiling)
        MEL.set_material_instance_scalar_parameter_value(instance, "NormalStrength", normal_strength)
        MEL.set_material_instance_scalar_parameter_value(instance, "Desaturation", desaturation)
        MEL.set_material_instance_vector_parameter_value(instance, "Tint", unreal.LinearColor(tint[0], tint[1], tint[2], 1.0))
        MEL.update_material_instance(instance)
        assets.save_loaded_asset(instance)
        made.append(path)
    return made


made = build_instances(build_master())
unreal.log("Outpost materials: %s" % ", ".join(made))

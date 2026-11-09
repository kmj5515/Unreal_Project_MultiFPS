"""Quantum 캐릭터 머티리얼에 부위 색 파라미터를 넣는다(요원 외형 색, FWDAgentAppearance).
에디터 콘솔에서: py "<이 파일>"  (이미 들어간 머티리얼은 건너뜀)

파라미터 RGB = 바꿀 색, A = 섞는 정도(기본 0 → 원래 텍스처 그대로).
- 옷 · 장비: 텍스처 밝기(흑백) / 텍스처 평균 밝기 × 색 → 주름 · 질감은 남고 평균이 그 색이 된다
- 피부: 텍스처 / 텍스처 평균(채널마다) × 색 → 입술 · 홍조 같은 색 차이를 남기고 평균 피부색만 옮긴다
텍스처 평균은 같은 텍스처를 가장 작은 밉으로 한 번 더 읽어 얻는다(작은 밉은 스트리밍과 무관하게 항상 올라와 있음).
"""
import unreal as ue

MATERIALS = "/Game/QuantumCharacter/Materials/"
# 머티리얼 → (파라미터 이름, 피부 방식인지). 파라미터 이름은 AWDCharacter 코드와 같아야 한다
GROUPS = {
    "M_Head": ("SkinTone", True),
    "M_Arms": ("SkinTone", True),
    "M_Body": ("SkinTone", True),
    "M_Shirt_RolledUp_Blue": ("TopColor", False),
    "M_Jeasn": ("BottomColor", False),
    "M_Bulletproof_Bege": ("GearColor", False),
    "M_Cap_Bege": ("GearColor", False),
    "M_Drops_Tactical_Bege": ("GearColor", False),
    "M_Holster_Hard_Bege": ("GearColor", False),
}
LUMINANCE = ue.LinearColor(0.3, 0.59, 0.11, 0.0)
LOWEST_MIP = 16

mel = ue.MaterialEditingLibrary


def add(material, cls, x, y):
    return mel.create_material_expression(material, cls, x, y)


def recolor(name, param_name, skin):
    material = ue.load_asset(MATERIALS + name)
    if not material:
        ue.log_warning("RECOLOR missing %s" % name)
        return
    if param_name in [str(n) for n in mel.get_vector_parameter_names(material)]:
        ue.log("RECOLOR skip %s (already)" % name)
        return

    source = mel.get_material_property_input_node(material, ue.MaterialProperty.MP_BASE_COLOR)
    source_output = mel.get_material_property_input_node_output_name(material, ue.MaterialProperty.MP_BASE_COLOR)
    if not isinstance(source, ue.MaterialExpressionTextureSample):
        ue.log_warning("RECOLOR %s base color is %s, not a texture sample" % (name, type(source).__name__))
        return
    pos_x = source.get_editor_property("material_expression_editor_x")
    pos_y = source.get_editor_property("material_expression_editor_y")

    average = add(material, ue.MaterialExpressionTextureSample, pos_x, pos_y + 300)
    average.set_editor_property("texture", source.get_editor_property("texture"))
    average.set_editor_property("sampler_type", source.get_editor_property("sampler_type"))
    average.set_editor_property("mip_value_mode", ue.TextureMipValueMode.TMVM_MIP_LEVEL)
    average.set_editor_property("const_mip_value", LOWEST_MIP)

    param = add(material, ue.MaterialExpressionVectorParameter, pos_x, pos_y + 600)
    param.set_editor_property("parameter_name", param_name)
    param.set_editor_property("group", "Recolor")
    param.set_editor_property("default_value", ue.LinearColor(1.0, 1.0, 1.0, 0.0))

    base_x = pos_x + 300
    if skin:
        floor = add(material, ue.MaterialExpressionMax, base_x, pos_y + 300)
        floor.set_editor_property("const_b", 0.01)
        mel.connect_material_expressions(average, "RGB", floor, "A")
        ratio = add(material, ue.MaterialExpressionDivide, base_x + 200, pos_y + 150)
        mel.connect_material_expressions(source, source_output, ratio, "A")
        mel.connect_material_expressions(floor, "", ratio, "B")
    else:
        weights = add(material, ue.MaterialExpressionConstant3Vector, base_x - 150, pos_y + 450)
        weights.set_editor_property("constant", LUMINANCE)
        gray = add(material, ue.MaterialExpressionDotProduct, base_x, pos_y + 100)
        mel.connect_material_expressions(source, source_output, gray, "A")
        mel.connect_material_expressions(weights, "", gray, "B")
        average_gray = add(material, ue.MaterialExpressionDotProduct, base_x, pos_y + 300)
        mel.connect_material_expressions(average, "RGB", average_gray, "A")
        mel.connect_material_expressions(weights, "", average_gray, "B")
        floor = add(material, ue.MaterialExpressionMax, base_x + 150, pos_y + 300)
        floor.set_editor_property("const_b", 0.01)
        mel.connect_material_expressions(average_gray, "", floor, "A")
        ratio = add(material, ue.MaterialExpressionDivide, base_x + 300, pos_y + 150)
        mel.connect_material_expressions(gray, "", ratio, "A")
        mel.connect_material_expressions(floor, "", ratio, "B")

    tinted = add(material, ue.MaterialExpressionMultiply, base_x + 450, pos_y + 300)
    mel.connect_material_expressions(ratio, "", tinted, "A")
    mel.connect_material_expressions(param, "RGB", tinted, "B")
    # 밝은 부분이 1을 넘으면 타서 하얗게 뜨므로 자른다
    clamped = add(material, ue.MaterialExpressionSaturate, base_x + 600, pos_y + 300)
    mel.connect_material_expressions(tinted, "", clamped, "")

    blend = add(material, ue.MaterialExpressionLinearInterpolate, base_x + 750, pos_y)
    mel.connect_material_expressions(source, source_output, blend, "A")
    mel.connect_material_expressions(clamped, "", blend, "B")
    mel.connect_material_expressions(param, "A", blend, "Alpha")
    mel.connect_material_property(blend, "", ue.MaterialProperty.MP_BASE_COLOR)

    mel.recompile_material(material)
    ue.EditorAssetLibrary.save_loaded_asset(material)
    ue.log("RECOLOR done %s -> %s" % (name, param_name))


for material_name, (parameter, is_skin) in GROUPS.items():
    recolor(material_name, parameter, is_skin)

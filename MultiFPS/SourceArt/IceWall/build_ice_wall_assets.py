"""에디터 안에서 실행(콘솔: py "<이 파일 경로>"): 얼음 결정 메시를 가져오고 M_IceWall 재질 그래프를 다시 만든다.
재질: 깊은 푸른 속 + 세로 결 + 가장자리(프레넬) 빛 + 아래쪽 서리 + 맞은 정도(커스텀 프리미티브 데이터 0번 "Damage")만큼 빛나는 금."""
import os
import unreal as ue

HERE = os.path.dirname(os.path.abspath(__file__))
FOLDER = "/Game/Blueprints/Abilities"
mel = ue.MaterialEditingLibrary


def import_shard():
    task = ue.AssetImportTask()
    task.filename = os.path.join(HERE, "SM_IceShard.obj")
    task.destination_path = FOLDER
    task.destination_name = "SM_IceShard"
    task.automated = True
    task.replace_existing = True
    task.save = True
    ue.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    mesh = ue.load_asset(FOLDER + "/SM_IceShard")
    if mesh:
        box = mesh.get_bounding_box()
        ue.log("IceShard bounds min=%s max=%s" % (box.min, box.max))
    return mesh


def build_material():
    mat = ue.load_asset(FOLDER + "/M_IceWall")
    mel.delete_all_material_expressions(mat)
    nodes = {}

    def node(name, cls, x, y, **props):
        e = mel.create_material_expression(mat, cls, x, y)
        for k, v in props.items():
            e.set_editor_property(k, v)
        nodes[name] = e
        return e

    def link(a, a_out, b, b_in):
        if not mel.connect_material_expressions(nodes[a], a_out, nodes[b], b_in):
            ue.log_warning("IceWall link failed: %s -> %s.%s" % (a, b, b_in))

    def const3(name, rgb, x, y):
        return node(name, ue.MaterialExpressionConstant3Vector, x, y, constant=ue.LinearColor(rgb[0], rgb[1], rgb[2], 1.0))

    def const(name, v, x, y):
        return node(name, ue.MaterialExpressionConstant, x, y, r=v)

    # 큰 얼룩: 낮은 주파수로 부드럽게(높은 주파수는 모래처럼 보인다), 세로로 조금 늘림
    node("WP", ue.MaterialExpressionWorldPosition, -1600, 0)
    const3("CloudScale", (0.005, 0.005, 0.0025), -1600, 120)
    node("CloudPos", ue.MaterialExpressionMultiply, -1400, 0)
    link("WP", "", "CloudPos", "A"); link("CloudScale", "", "CloudPos", "B")
    node("Cloud", ue.MaterialExpressionNoise, -1200, 0, scale=1.0, levels=2, output_min=0.0, output_max=1.0,
         noise_function=ue.NoiseFunction.NOISEFUNCTION_GRADIENT_ALU)
    link("CloudPos", "", "Cloud", "")  # Noise 입력 이름 "Position"은 연결이 안 되고 빈 이름(첫 입력)은 된다

    node("Fresnel", ue.MaterialExpressionFresnel, -1200, 250, exponent=3.0)

    # 속 금: 표면 뒤 InnerDepth cm 지점을 칠해 시선을 돌리면 금이 따로 움직인다(깊이감, 불투명이라 굴절 대신)
    node("CamVec", ue.MaterialExpressionCameraVectorWS, -1800, -400)
    const("InnerDepth", -35.0, -1800, -320)
    node("InnerOffset", ue.MaterialExpressionMultiply, -1650, -380)
    link("CamVec", "", "InnerOffset", "A"); link("InnerDepth", "", "InnerOffset", "B")
    node("InnerWP", ue.MaterialExpressionAdd, -1500, -380)
    link("WP", "", "InnerWP", "A"); link("InnerOffset", "", "InnerWP", "B")
    const3("InnerScale", (0.015, 0.015, 0.008), -1500, -280)
    node("InnerPos", ue.MaterialExpressionMultiply, -1350, -380)
    link("InnerWP", "", "InnerPos", "A"); link("InnerScale", "", "InnerPos", "B")
    node("InnerNoise", ue.MaterialExpressionNoise, -1200, -380, scale=1.0, levels=4, output_min=0.0, output_max=1.0,
         noise_function=ue.NoiseFunction.NOISEFUNCTION_GRADIENT_ALU)
    link("InnerPos", "", "InnerNoise", "")
    const("InnerHalf", 0.5, -1200, -280)
    node("InnerDist", ue.MaterialExpressionSubtract, -1050, -380)
    link("InnerNoise", "", "InnerDist", "A"); link("InnerHalf", "", "InnerDist", "B")
    node("InnerAbs", ue.MaterialExpressionAbs, -920, -380)
    link("InnerDist", "", "InnerAbs", "")
    const("InnerWidth", 0.015, -920, -280)
    node("InnerRatio", ue.MaterialExpressionDivide, -800, -380)
    link("InnerAbs", "", "InnerRatio", "A"); link("InnerWidth", "", "InnerRatio", "B")
    node("InnerSat", ue.MaterialExpressionSaturate, -680, -380)
    link("InnerRatio", "", "InnerSat", "")
    node("InnerLine", ue.MaterialExpressionOneMinus, -560, -380)
    link("InnerSat", "", "InnerLine", "")

    # 속 색: 깊은 파랑 → 밝은 하늘색. 얼룩과 가장자리에서 밝다
    const3("Deep", (0.008, 0.05, 0.14), -900, -200)
    const3("Light", (0.4, 0.72, 0.92), -900, -100)
    node("CloudSq", ue.MaterialExpressionMultiply, -1000, 60)
    link("Cloud", "", "CloudSq", "A"); link("Cloud", "", "CloudSq", "B")
    node("Bright", ue.MaterialExpressionAdd, -750, 100)
    link("CloudSq", "", "Bright", "A"); link("Fresnel", "", "Bright", "B")
    node("BrightSat", ue.MaterialExpressionSaturate, -620, 100)
    link("Bright", "", "BrightSat", "")
    node("IceBody", ue.MaterialExpressionLinearInterpolate, -480, -150)
    link("Deep", "", "IceBody", "A"); link("Light", "", "IceBody", "B"); link("BrightSat", "", "IceBody", "Alpha")
    const("InnerLineWeight", 0.4, -560, -280)
    node("InnerLineW", ue.MaterialExpressionMultiply, -420, -330)
    link("InnerLine", "", "InnerLineW", "A"); link("InnerLineWeight", "", "InnerLineW", "B")
    node("IceColor", ue.MaterialExpressionLinearInterpolate, -300, -250)
    link("IceBody", "", "IceColor", "A"); link("Light", "", "IceColor", "B"); link("InnerLineW", "", "IceColor", "Alpha")

    # 아래쪽 서리: 벽 바닥(액터 위치)에서 70cm까지
    node("ActorPos", ue.MaterialExpressionActorPositionWS, -1600, 450)
    node("WPZ", ue.MaterialExpressionComponentMask, -1400, 380, r=False, g=False, b=True, a=False)
    link("WP", "", "WPZ", "")
    node("ActorZ", ue.MaterialExpressionComponentMask, -1400, 480, r=False, g=False, b=True, a=False)
    link("ActorPos", "", "ActorZ", "")
    node("Above", ue.MaterialExpressionSubtract, -1200, 420)
    link("WPZ", "", "Above", "A"); link("ActorZ", "", "Above", "B")
    const("FrostHeight", 70.0, -1200, 520)
    node("AboveN", ue.MaterialExpressionDivide, -1050, 420)
    link("Above", "", "AboveN", "A"); link("FrostHeight", "", "AboveN", "B")
    node("AboveSat", ue.MaterialExpressionSaturate, -920, 420)
    link("AboveN", "", "AboveSat", "")
    node("Frost", ue.MaterialExpressionOneMinus, -800, 420)
    link("AboveSat", "", "Frost", "")
    const3("FrostColor", (0.82, 0.93, 1.0), -480, 0)
    const("FrostWeight", 0.75, -800, 520)
    node("FrostW", ue.MaterialExpressionMultiply, -650, 420)
    link("Frost", "", "FrostW", "A"); link("FrostWeight", "", "FrostW", "B")
    node("Frosted", ue.MaterialExpressionLinearInterpolate, -300, -100)
    link("IceColor", "", "Frosted", "A"); link("FrostColor", "", "Frosted", "B"); link("FrostW", "", "Frosted", "Alpha")

    # 금: 노이즈 0.5 등고선 둘레가 Damage만큼 두꺼워진다. 옥타브가 많아야 등고선이 둥근 물결이 아니라 들쭉날쭉한 금이 된다
    node("Damage", ue.MaterialExpressionScalarParameter, -1600, 700, parameter_name="Damage", default_value=0.0,
         use_custom_primitive_data=True, primitive_data_index=0)
    const3("CrackScale", (0.02, 0.02, 0.012), -1600, 820)
    node("CrackPos", ue.MaterialExpressionMultiply, -1400, 780)
    link("WP", "", "CrackPos", "A"); link("CrackScale", "", "CrackPos", "B")
    node("CrackNoise", ue.MaterialExpressionNoise, -1200, 780, scale=1.0, levels=5, output_min=0.0, output_max=1.0,
         noise_function=ue.NoiseFunction.NOISEFUNCTION_GRADIENT_ALU)
    link("CrackPos", "", "CrackNoise", "")
    const("Half", 0.5, -1200, 900)
    node("CrackDist", ue.MaterialExpressionSubtract, -1000, 800)
    link("CrackNoise", "", "CrackDist", "A"); link("Half", "", "CrackDist", "B")
    node("CrackAbs", ue.MaterialExpressionAbs, -860, 800)
    link("CrackDist", "", "CrackAbs", "")
    const("CrackWidth", 0.035, -1000, 700)
    node("Width", ue.MaterialExpressionMultiply, -860, 700)
    link("Damage", "", "Width", "A"); link("CrackWidth", "", "Width", "B")
    const("Tiny", 0.0001, -860, 620)
    node("WidthSafe", ue.MaterialExpressionAdd, -720, 680)
    link("Width", "", "WidthSafe", "A"); link("Tiny", "", "WidthSafe", "B")
    node("CrackRatio", ue.MaterialExpressionDivide, -580, 780)
    link("CrackAbs", "", "CrackRatio", "A"); link("WidthSafe", "", "CrackRatio", "B")
    node("CrackSat", ue.MaterialExpressionSaturate, -450, 780)
    link("CrackRatio", "", "CrackSat", "")
    node("Crack", ue.MaterialExpressionOneMinus, -320, 780)
    link("CrackSat", "", "Crack", "")

    const3("CrackColor", (0.9, 0.97, 1.0), -300, 100)
    node("BaseColor", ue.MaterialExpressionLinearInterpolate, -100, -50)
    link("Frosted", "", "BaseColor", "A"); link("CrackColor", "", "BaseColor", "B"); link("Crack", "", "BaseColor", "Alpha")

    # 빛: 가장자리 은은하게 + 금은 밝게
    # 빛이 속에서 번지는 느낌: 속 금도 은은하게 빛난다
    const("RimGlow", 0.45, -480, 300)
    const("InnerGlow", 0.12, -480, 360)
    node("InnerLineGlow", ue.MaterialExpressionMultiply, -360, 340)
    link("InnerLine", "", "InnerLineGlow", "A"); link("InnerGlow", "", "InnerLineGlow", "B")
    node("RimFres", ue.MaterialExpressionMultiply, -360, 250)
    link("Fresnel", "", "RimFres", "A"); link("RimGlow", "", "RimFres", "B")
    node("Rim", ue.MaterialExpressionAdd, -260, 280)
    link("RimFres", "", "Rim", "A"); link("InnerLineGlow", "", "Rim", "B")
    node("RimColor", ue.MaterialExpressionMultiply, -180, 250)
    link("Rim", "", "RimColor", "A"); link("Light", "", "RimColor", "B")
    const3("CrackGlow", (1.2, 2.4, 3.2), -320, 600)
    node("CrackLight", ue.MaterialExpressionMultiply, -180, 600)
    link("Crack", "", "CrackLight", "A"); link("CrackGlow", "", "CrackLight", "B")
    node("Emissive", ue.MaterialExpressionAdd, -20, 350)
    link("RimColor", "", "Emissive", "A"); link("CrackLight", "", "Emissive", "B")

    # 매끈한 얼음, 서리는 거칠게
    const("Smooth", 0.06, -480, 500)
    const("Rough", 0.55, -480, 560)
    node("Roughness", ue.MaterialExpressionLinearInterpolate, -150, 480)
    link("Smooth", "", "Roughness", "A"); link("Rough", "", "Roughness", "B"); link("Frost", "", "Roughness", "Alpha")
    const("Spec", 0.9, -150, 400)

    mel.connect_material_property(nodes["BaseColor"], "", ue.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(nodes["Emissive"], "", ue.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.connect_material_property(nodes["Roughness"], "", ue.MaterialProperty.MP_ROUGHNESS)
    mel.connect_material_property(nodes["Spec"], "", ue.MaterialProperty.MP_SPECULAR)
    mel.recompile_material(mat)
    ue.EditorAssetLibrary.save_loaded_asset(mat)
    ue.log("IceWall material rebuilt: %d nodes" % len(nodes))


# 메시는 OBJ가 바뀌었을 때만 다시 가져온다
if not ue.EditorAssetLibrary.does_asset_exist(FOLDER + "/SM_IceShard"):
    import_shard()
build_material()

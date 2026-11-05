"""바리게이트 설치 미리보기 재질 M_BarricadePreview를 만들고 BP_Ability_Barricade에 넣는다(에디터 콘솔 `py "<이 파일>"`).
옛 M_WallPreview(얼음벽 시절 하늘색)는 지운다. 다시 돌리면 재질을 새로 만들지 않고 값만 다시 넣는다
(재질 식을 지우고 다시 만드는 delete_all_material_expressions에서 에디터가 죽은 적이 있음, AIWorkNotes).

모양: 언릿 반투명 양면. 옅은 초록 몸 + 가장자리(프레넬) 진하게 + 위로 흐르는 가로 띠. 설치할 수 없으면 숨겨지므로 색은 "여기 선다" 하나.
"""
import unreal as ue

FOLDER = "/Game/Blueprints/Abilities"
PATH = FOLDER + "/M_BarricadePreview"
OLD = FOLDER + "/M_WallPreview"
assets = ue.EditorAssetLibrary
mel = ue.MaterialEditingLibrary


def build():
    mat = ue.AssetToolsHelpers.get_asset_tools().create_asset("M_BarricadePreview", FOLDER, ue.Material, ue.MaterialFactoryNew())
    mat.set_editor_property("blend_mode", ue.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("shading_model", ue.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)
    nodes = {}

    def node(name, cls, x, y, **props):
        e = mel.create_material_expression(mat, cls, x, y)
        for k, v in props.items():
            e.set_editor_property(k, v)
        nodes[name] = e

    def link(a, b, b_in="", a_out=""):
        if not mel.connect_material_expressions(nodes[a], a_out, nodes[b], b_in):
            ue.log_error("BarricadePreview link failed: %s.%s -> %s.%s" % (a, a_out, b, b_in))

    node("Color", ue.MaterialExpressionVectorParameter, -900, -300, parameter_name="Color", default_value=ue.LinearColor(0.45, 1.0, 0.5, 1))
    node("Fill", ue.MaterialExpressionScalarParameter, -900, 300, parameter_name="FillOpacity", default_value=0.12)
    node("EdgeOpacity", ue.MaterialExpressionScalarParameter, -900, 400, parameter_name="EdgeOpacity", default_value=0.55)
    node("BandOpacity", ue.MaterialExpressionScalarParameter, -900, 500, parameter_name="BandOpacity", default_value=0.18)
    node("Fresnel", ue.MaterialExpressionFresnel, -900, 0, exponent=3.0, base_reflect_fraction=0.0)
    # 띠: 월드 높이 25cm 간격, 초당 0.4칸 위로. 띠 폭은 한 칸의 20%
    node("WP", ue.MaterialExpressionWorldPosition, -1500, 650)
    node("Z", ue.MaterialExpressionComponentMask, -1300, 650, r=False, g=False, b=True, a=False)
    link("WP", "Z")
    node("Spacing", ue.MaterialExpressionConstant, -1300, 750, r=25.0)
    node("ZScaled", ue.MaterialExpressionDivide, -1150, 650)
    link("Z", "ZScaled", "A"); link("Spacing", "ZScaled", "B")
    node("Time", ue.MaterialExpressionTime, -1300, 850)
    node("Speed", ue.MaterialExpressionConstant, -1300, 950, r=0.4)
    node("Scroll", ue.MaterialExpressionMultiply, -1150, 850)
    link("Time", "Scroll", "A"); link("Speed", "Scroll", "B")
    node("Phase", ue.MaterialExpressionSubtract, -1000, 700)
    link("ZScaled", "Phase", "A"); link("Scroll", "Phase", "B")
    node("Frac", ue.MaterialExpressionFrac, -850, 700)
    link("Phase", "Frac")
    node("Cut", ue.MaterialExpressionConstant, -850, 800, r=0.8)
    node("Over", ue.MaterialExpressionSubtract, -700, 700)
    link("Frac", "Over", "A"); link("Cut", "Over", "B")
    node("Sharp", ue.MaterialExpressionConstant, -700, 800, r=5.0)
    node("BandRaw", ue.MaterialExpressionMultiply, -550, 700)
    link("Over", "BandRaw", "A"); link("Sharp", "BandRaw", "B")
    node("Band", ue.MaterialExpressionSaturate, -400, 700)
    link("BandRaw", "Band")
    # 불투명도 = 몸 + 가장자리 + 띠
    node("EdgeA", ue.MaterialExpressionMultiply, -550, 350)
    link("Fresnel", "EdgeA", "A"); link("EdgeOpacity", "EdgeA", "B")
    node("BandA", ue.MaterialExpressionMultiply, -250, 550)
    link("Band", "BandA", "A"); link("BandOpacity", "BandA", "B")
    node("Sum1", ue.MaterialExpressionAdd, -350, 300)
    link("Fill", "Sum1", "A"); link("EdgeA", "Sum1", "B")
    node("Sum2", ue.MaterialExpressionAdd, -150, 350)
    link("Sum1", "Sum2", "A"); link("BandA", "Sum2", "B")
    node("Opacity", ue.MaterialExpressionSaturate, 0, 350)
    link("Sum2", "Opacity")
    # 밝기 = 색 × (1 + 가장자리 · 띠). 가장자리가 가장 밝다
    node("Glow", ue.MaterialExpressionAdd, -550, 0)
    link("Fresnel", "Glow", "A"); link("Band", "Glow", "B")
    node("GlowScale", ue.MaterialExpressionConstant, -550, 100, r=1.5)
    node("GlowScaled", ue.MaterialExpressionMultiply, -400, 0)
    link("Glow", "GlowScaled", "A"); link("GlowScale", "GlowScaled", "B")
    node("One", ue.MaterialExpressionConstant, -400, 100, r=1.0)
    node("Bright", ue.MaterialExpressionAdd, -250, 0)
    link("One", "Bright", "A"); link("GlowScaled", "Bright", "B")
    node("Emissive", ue.MaterialExpressionMultiply, -100, -150)
    link("Color", "Emissive", "A"); link("Bright", "Emissive", "B")
    mel.connect_material_property(nodes["Emissive"], "", ue.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.connect_material_property(nodes["Opacity"], "", ue.MaterialProperty.MP_OPACITY)
    mel.recompile_material(mat)
    return mat


mat = ue.load_asset(PATH) if assets.does_asset_exist(PATH) else build()
assets.save_asset(PATH, only_if_is_dirty=False)
bp = ue.load_asset(FOLDER + "/BP_Ability_Barricade")
ue.get_default_object(bp.generated_class()).set_editor_property("preview_material", mat)
ue.BlueprintEditorLibrary.compile_blueprint(bp)
assets.save_asset(FOLDER + "/BP_Ability_Barricade", only_if_is_dirty=False)
if assets.does_asset_exist(OLD) and not assets.find_package_referencers_for_asset(OLD):
    assets.delete_asset(OLD)
ue.log("Barricade preview built, old exists=%s" % assets.does_asset_exist(OLD))

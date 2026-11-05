"""워든 의무 연출 재질을 만든다(에디터 · 커맨드릿). 다시 돌려도 된다.

  /Game/Materials/Abilities/M_HealAura  회복 중(또는 되살아난 직후) 몸을 감싸는 초록 빛(UWDHealCueComponent가 엔진 원기둥에 씌움, BP_Character에 연결)
    더하기 혼합 · 양면 · 언릿. 가로 띠가 아래에서 위로 흐르고, 발밑이 밝고 위로 갈수록 옅고, 가장자리(프레넬)가 진하다.
    원기둥 위아래 뚜껑은 법선이 위아래라 지운다.
"""
import unreal as ue

FOLDER = "/Game/Materials/Abilities"
assets = ue.EditorAssetLibrary
tools = ue.AssetToolsHelpers.get_asset_tools()
mel = ue.MaterialEditingLibrary


def connect(a, a_out, b, b_in):
    # 연결 실패는 조용히 넘어가므로 확인한다(AIWorkNotes)
    if not mel.connect_material_expressions(a, a_out, b, b_in):
        ue.log_error("Medical: material connect failed %s.%s -> %s.%s" % (a.get_name(), a_out, b.get_name(), b_in))


def heal_aura():
    path = FOLDER + "/M_HealAura"
    if assets.does_asset_exist(path):
        material = ue.load_asset(path)
        mel.delete_all_material_expressions(material)
    else:
        material = tools.create_asset("M_HealAura", FOLDER, ue.Material, ue.MaterialFactoryNew())
    material.set_editor_property("blend_mode", ue.BlendMode.BLEND_ADDITIVE)
    material.set_editor_property("shading_model", ue.MaterialShadingModel.MSM_UNLIT)
    material.set_editor_property("two_sided", True)

    def node(cls, x, y, **props):
        expression = mel.create_material_expression(material, cls, x, y)
        for key, value in props.items():
            expression.set_editor_property(key, value)
        return expression

    def mask(source, channel, x, y):
        out = node(ue.MaterialExpressionComponentMask, x, y, r=channel == "r", g=channel == "g", b=channel == "b", a=False)
        connect(source, "", out, "")
        return out

    def op(cls, a, b, x, y, **props):
        out = node(cls, x, y, **props)
        connect(a, "", out, "A")
        if b is not None:
            connect(b, "", out, "B")
        return out

    # 높이 0(발) ~ 1(머리): 메시 로컬 z는 -50 ~ 50
    local_z = mask(node(ue.MaterialExpressionLocalPosition, -1800, 0), "b", -1650, 0)
    height = op(ue.MaterialExpressionAdd, local_z, None, -1500, 0, const_b=50.0)
    height = op(ue.MaterialExpressionDivide, height, None, -1350, 0, const_b=100.0)
    below = node(ue.MaterialExpressionOneMinus, -1200, 0)
    connect(height, "", below, "")
    fade = node(ue.MaterialExpressionPower, -1050, 0, const_exponent=1.5)
    connect(below, "", fade, "Base")

    # 띠: 높이에 4줄, 초당 0.8줄씩 위로(사인 주기 1) → 0~1 → 4제곱으로 가늘게
    time = op(ue.MaterialExpressionMultiply, node(ue.MaterialExpressionTime, -1500, 200), None, -1350, 200, const_b=-0.8)
    phase = op(ue.MaterialExpressionAdd, op(ue.MaterialExpressionMultiply, height, None, -1200, 150, const_b=4.0), time, -1050, 180)
    wave = node(ue.MaterialExpressionSine, -900, 180, period=1.0)
    connect(phase, "", wave, "")
    wave = op(ue.MaterialExpressionAdd, op(ue.MaterialExpressionMultiply, wave, None, -750, 180, const_b=0.5), None, -600, 180, const_b=0.5)
    band = node(ue.MaterialExpressionPower, -450, 180, const_exponent=4.0)
    connect(wave, "", band, "Base")
    band = op(ue.MaterialExpressionMultiply, band, None, -300, 180, const_b=1.2)

    rim = op(ue.MaterialExpressionMultiply, node(ue.MaterialExpressionFresnel, -450, 350, exponent=2.0), None, -300, 350, const_b=0.6)
    glow = op(ue.MaterialExpressionAdd, op(ue.MaterialExpressionAdd, band, rim, -150, 250), None, 0, 250, const_b=0.05)

    # 뚜껑 지우기: |법선 z|가 0.5보다 크면 0
    normal_z = mask(node(ue.MaterialExpressionVertexNormalWS, -900, 500), "b", -750, 500)
    side = node(ue.MaterialExpressionAbs, -600, 500)
    connect(normal_z, "", side, "")
    side = op(ue.MaterialExpressionSubtract, node(ue.MaterialExpressionConstant, -600, 600, r=0.5), side, -450, 520)
    side = op(ue.MaterialExpressionMultiply, side, None, -300, 520, const_b=20.0)
    side_mask = node(ue.MaterialExpressionSaturate, -150, 520)
    connect(side, "", side_mask, "")

    strength = op(ue.MaterialExpressionMultiply, op(ue.MaterialExpressionMultiply, glow, fade, 150, 200), side_mask, 300, 300)
    colour = node(ue.MaterialExpressionConstant3Vector, 300, 100, constant=ue.LinearColor(0.12, 1.0, 0.32, 1.0))
    emissive = op(ue.MaterialExpressionMultiply, colour, strength, 450, 200)
    emissive = op(ue.MaterialExpressionMultiply, emissive, None, 600, 200, const_b=1.6)
    mel.connect_material_property(emissive, "", ue.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.recompile_material(material)
    assets.save_asset(path, only_if_is_dirty=False)
    return material


aura = heal_aura()
# 생성자 대신 BP에 넣는다(UWDHealCueComponent::AuraMaterial 주석)
character = ue.load_asset("/Game/Blueprints/Characters/BP_Character")
ue.get_default_object(character.generated_class()).get_editor_property("heal_cue").set_editor_property("aura_material", aura)
ue.BlueprintEditorLibrary.compile_blueprint(character)
assets.save_asset("/Game/Blueprints/Characters/BP_Character", only_if_is_dirty=False)
ue.log("Medical FX built")

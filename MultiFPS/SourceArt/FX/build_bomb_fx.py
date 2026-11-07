"""폭탄 폭발 충격파 재질을 만든다(에디터 콘솔 `py "<이 파일>"` 또는 커맨드릿). 다시 돌려도 된다.

  M_BombShockwave  AWDBombBlast가 엔진 Sphere(지름 100cm)에 씌워 반경 너머까지 키운다. 반투명 · 언릿 · 양면.
                   가장자리(프레넬)만 옅은 흙빛으로 보이고, 뒤 풍경을 화면에서 바깥쪽으로 밀어 일그러뜨린다(2D 오프셋 굴절).
                   Fade(0~1)는 매 프레임, Opacity · Glow · Distortion은 시작할 때 액터가 넣는다(아래 값은 재질 기본값일 뿐).
AWDBombBlast 생성자가 경로로 찾는다(폭탄은 BP가 없음). 그래서 에디터 · 커맨드릿 모두 시작 때 이 재질이 루트가 되어
노드를 지우고 다시 만들면 `!IsRooted` 단언으로 죽는다 — 이미 있으면 아무것도 안 한다. 그래프를 바꾸려면 에디터를 끄고
uasset을 지운 뒤 에디터에서 이 스크립트를 돌리고 재시작한다. 세기 조정은 AWDBombBlast의 Shockwave… 값으로.
"""
import unreal as ue

FOLDER = "/Game/Materials/Bomb"
assets = ue.EditorAssetLibrary
tools = ue.AssetToolsHelpers.get_asset_tools()
mel = ue.MaterialEditingLibrary


def connect(a, a_out, b, b_in):
    # 연결 실패는 조용히 넘어가므로 확인한다(AIWorkNotes)
    if not mel.connect_material_expressions(a, a_out, b, b_in):
        ue.log_error("BombFX: material connect failed %s.%s -> %s.%s" % (a.get_name(), a_out, b.get_name(), b_in))


def expression(material, cls, x, y, **props):
    node = mel.create_material_expression(material, cls, x, y)
    for key, value in props.items():
        node.set_editor_property(key, value)
    return node


def scalar(material, name, value, x, y):
    return expression(material, ue.MaterialExpressionScalarParameter, x, y, parameter_name=name, default_value=value)


def multiply(material, a, b, x, y):
    node = expression(material, ue.MaterialExpressionMultiply, x, y)
    connect(a, "", node, "A")
    connect(b, "", node, "B")
    return node


def build_shockwave():
    name = "M_BombShockwave"
    path = FOLDER + "/" + name
    if assets.does_asset_exist(path):
        ue.log_warning("BombFX: %s already exists, left as is (see header)" % path)
        return None
    material = tools.create_asset(name, FOLDER, ue.Material, ue.MaterialFactoryNew())
    material.set_editor_property("blend_mode", ue.BlendMode.BLEND_TRANSLUCENT)
    material.set_editor_property("shading_model", ue.MaterialShadingModel.MSM_UNLIT)
    material.set_editor_property("two_sided", True)
    material.set_editor_property("refraction_method", ue.RefractionMode.RM_2D_OFFSET)
    # 피사계 심도 뒤 단계에서는 굴절이 안 먹을 수 있어 앞 단계로
    material.set_editor_property("translucency_pass", ue.MaterialTranslucencyPass.MTP_BEFORE_DOF)

    # 가장자리 세기 × Fade
    fresnel = expression(material, ue.MaterialExpressionFresnel, -900, 0, exponent=3.0, base_reflect_fraction=0.0)
    rim = multiply(material, fresnel, scalar(material, "Fade", 1.0, -900, 160), -650, 40)

    opacity = multiply(material, rim, scalar(material, "Opacity", 0.5, -650, 200), -350, 120)
    mel.connect_material_property(opacity, "", ue.MaterialProperty.MP_OPACITY)

    tint = expression(material, ue.MaterialExpressionVectorParameter, -650, -200, parameter_name="Tint",
                      default_value=ue.LinearColor(0.75, 0.62, 0.48, 1.0))
    glow = multiply(material, multiply(material, tint, rim, -350, -160), scalar(material, "Glow", 2.0, -350, -40), -100, -120)
    mel.connect_material_property(glow, "", ue.MaterialProperty.MP_EMISSIVE_COLOR)

    # 화면 공간 법선 xy만큼 뒤 화면을 민다: 공 테두리 안쪽 풍경이 바깥으로 늘어나 보인다
    normal = expression(material, ue.MaterialExpressionVertexNormalWS, -1200, 360)
    to_view = expression(material, ue.MaterialExpressionTransform, -1000, 360,
                         transform_source_type=ue.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_WORLD,
                         transform_type=ue.MaterialVectorCoordTransform.TRANSFORM_VIEW)
    connect(normal, "", to_view, "")
    flat = expression(material, ue.MaterialExpressionComponentMask, -800, 360, r=True, g=True, b=False, a=False)
    connect(to_view, "", flat, "")
    offset = multiply(material, multiply(material, flat, rim, -600, 400), scalar(material, "Distortion", 0.1, -600, 520), -350, 420)
    mel.connect_material_property(offset, "", ue.MaterialProperty.MP_REFRACTION)

    mel.recompile_material(material)
    assets.save_asset(path, only_if_is_dirty=False)
    return material


build_shockwave()
ue.log("Bomb FX built")

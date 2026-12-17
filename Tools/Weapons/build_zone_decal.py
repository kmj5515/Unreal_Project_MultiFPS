"""지역 범위 데칼 재질 M_ZoneRangeDecal을 만들고 철조망 지역 데칼(MI_SlowZoneDecal_RazorWire)을 이 재질로 옮긴다.
에디터 콘솔에서(PIE 끈 상태): py "<이 파일>" (다시 돌리면 그래프를 새로 짠다).

데칼은 DecalSize의 Y · Z 반경(= AWDSlowZone::Radius)에 UV 0~1이 맞는다. 원 테두리를 UV 반지름 0.5에 정확히 두어
효과가 닿는 거리와 그려진 원이 같다. 안쪽은 옅게 채우고(가장자리로 갈수록 조금 진하게) 테두리는 밝은 선으로 그린다.
"""
import unreal as ue

FOLDER = "/Game/Blueprints/Abilities"
NAME = "M_ZoneRangeDecal"
MI = FOLDER + "/MI_SlowZoneDecal_RazorWire"

# 테두리 선: 반지름 비율(1 = 효과 경계) 가운데 · 반폭
EDGE_CENTER = 0.975
EDGE_SHARPNESS = 45.0

mel = ue.MaterialEditingLibrary
assets = ue.EditorAssetLibrary
path = FOLDER + "/" + NAME
if assets.does_asset_exist(path):
    mat = ue.load_asset(path)
    mel.delete_all_material_expressions(mat)
else:
    mat = ue.AssetToolsHelpers.get_asset_tools().create_asset(NAME, FOLDER, ue.Material, ue.MaterialFactoryNew())
mat.set_editor_property("material_domain", ue.MaterialDomain.MD_DEFERRED_DECAL)
mat.set_editor_property("blend_mode", ue.BlendMode.BLEND_TRANSLUCENT)


def node(cls, x, y, **props):
    expr = mel.create_material_expression(mat, cls, x, y)
    for key, value in props.items():
        expr.set_editor_property(key, value)
    return expr


def link(a, b, pin, out=""):
    mel.connect_material_expressions(a, out, b, pin)


def scalar(name, value, x, y):
    return node(ue.MaterialExpressionScalarParameter, x, y, parameter_name=name, default_value=value)


def vector(name, value, x, y):
    return node(ue.MaterialExpressionVectorParameter, x, y, parameter_name=name, default_value=value)


# R: 가운데 0, 효과 경계 1
uv = node(ue.MaterialExpressionTextureCoordinate, -1600, 0)
center = node(ue.MaterialExpressionConstant2Vector, -1600, 120, r=0.5, g=0.5)
dist = node(ue.MaterialExpressionDistance, -1400, 40)
link(uv, dist, "A")
link(center, dist, "B")
r = node(ue.MaterialExpressionMultiply, -1250, 40, const_b=2.0)
link(dist, r, "A")

# 테두리 선
edge_off = node(ue.MaterialExpressionSubtract, -1100, -100, const_b=EDGE_CENTER)
link(r, edge_off, "A")
edge_abs = node(ue.MaterialExpressionAbs, -950, -100)
link(edge_off, edge_abs, "")
edge_mul = node(ue.MaterialExpressionMultiply, -800, -100, const_b=EDGE_SHARPNESS)
link(edge_abs, edge_mul, "A")
edge_inv = node(ue.MaterialExpressionOneMinus, -650, -100)
link(edge_mul, edge_inv, "")
edge = node(ue.MaterialExpressionSaturate, -500, -100)
link(edge_inv, edge, "")

# 원 안 채우기: 경계 밖은 0, 가장자리로 갈수록 진하게
inside_a = node(ue.MaterialExpressionOneMinus, -1100, 150)
link(r, inside_a, "")
inside_b = node(ue.MaterialExpressionMultiply, -950, 150, const_b=150.0)
link(inside_a, inside_b, "A")
inside = node(ue.MaterialExpressionSaturate, -800, 150)
link(inside_b, inside, "")
ramp = node(ue.MaterialExpressionLinearInterpolate, -800, 280, const_a=0.45, const_b=1.0)
link(r, ramp, "Alpha")
fill_amount = scalar("FillOpacity", 0.16, -800, 400)
fill_a = node(ue.MaterialExpressionMultiply, -600, 200)
link(inside, fill_a, "A")
link(ramp, fill_a, "B")
fill = node(ue.MaterialExpressionMultiply, -450, 250)
link(fill_a, fill, "A")
link(fill_amount, fill, "B")

edge_amount = scalar("EdgeOpacity", 0.9, -500, 0)
edge_op = node(ue.MaterialExpressionMultiply, -300, -60)
link(edge, edge_op, "A")
link(edge_amount, edge_op, "B")
opacity = node(ue.MaterialExpressionMax, -150, 100)
link(edge_op, opacity, "A")
link(fill, opacity, "B")
mel.connect_material_property(opacity, "", ue.MaterialProperty.MP_OPACITY)

color = vector("Color", ue.LinearColor(0.9, 0.38, 0.06, 1), -500, 450)
edge_color = vector("EdgeColor", ue.LinearColor(1.0, 0.62, 0.18, 1), -500, 600)
base = node(ue.MaterialExpressionLinearInterpolate, -150, 450)
link(color, base, "A")
link(edge_color, base, "B")
link(edge, base, "Alpha")
mel.connect_material_property(base, "", ue.MaterialProperty.MP_BASE_COLOR)

# 테두리만 살짝 빛나 그늘 · 어두운 바닥에서도 경계가 보인다
glow = scalar("EdgeGlow", 1.2, -300, 750)
glow_a = node(ue.MaterialExpressionMultiply, -150, 650)
link(edge_color, glow_a, "A")
link(edge, glow_a, "B")
glow_b = node(ue.MaterialExpressionMultiply, 0, 700)
link(glow_a, glow_b, "A")
link(glow, glow_b, "B")
mel.connect_material_property(glow_b, "", ue.MaterialProperty.MP_EMISSIVE_COLOR)

# 바닥이 하늘을 비춰 번들거리지 않게
rough = node(ue.MaterialExpressionConstant, -150, 850, r=1.0)
mel.connect_material_property(rough, "", ue.MaterialProperty.MP_ROUGHNESS)
spec = node(ue.MaterialExpressionConstant, -150, 950, r=0.0)
mel.connect_material_property(spec, "", ue.MaterialProperty.MP_SPECULAR)

mel.recompile_material(mat)
assets.save_asset(path, only_if_is_dirty=False)

mi = ue.load_asset(MI)
mi.set_editor_property("parent", mat)
mel.clear_all_material_instance_parameters(mi)
mel.update_material_instance(mi)
assets.save_asset(MI, only_if_is_dirty=False)
ue.log("Zone range decal built")

"""스킬 아이콘 생성: 같은 어두운 바탕 · 같은 선 굵기 · 흰 글리프 + 요원 색 빛. 1024로 그려 256으로 줄인다.
실행: py -3 make_icons.py [이름...] (Pillow 필요) → 같은 폴더 PNG를 /Game/UI/SkillIcons로 다시 가져오기."""
import math, os, sys
from PIL import Image, ImageDraw, ImageFilter, ImageChops

S = 1024
OUT = 256
LW = 54  # 선 굵기(1024 기준)
HERE = os.path.dirname(os.path.abspath(__file__))  # PNG는 이 폴더에, 미리보기 preview.png
DST = HERE
os.makedirs(DST, exist_ok=True)

ICE = (110, 210, 255)
VOLT = (255, 212, 70)
FOG = (185, 145, 255)
BOMB = (255, 105, 75)


def background(color):
    bg = Image.new("RGB", (S, S), (9, 12, 18))
    # 가운데가 살짝 밝은 원형 그라데이션 + 요원 색 아주 약하게
    grad = Image.radial_gradient("L").resize((S, S))
    grad = ImageChops.invert(grad)
    tint = Image.new("RGB", (S, S), tuple(int(c * 0.22) + 14 for c in color))
    bg = Image.composite(tint, bg, grad.point(lambda v: int(v * 0.9)))
    return bg


SCALE = 0.8


def shrink(mask):
    n = int(S * SCALE)
    out = Image.new("L", (S, S), 0)
    out.paste(mask.resize((n, n), Image.LANCZOS), ((S - n) // 2, (S - n) // 2))
    return out


def compose(glyph, color, accent=None):
    """glyph: L 마스크(흰 = 글리프). accent: 요원 색으로 칠할 L 마스크(선택)."""
    img = background(color)
    # 칸의 육각 마스크가 모서리를 자르므로 가운데로 줄인다
    glyph = shrink(glyph)
    accent = shrink(accent) if accent is not None else None
    glow_src = glyph if accent is None else ImageChops.lighter(glyph, accent)
    for radius, strength in ((60, 0.55), (22, 0.8)):
        g = glow_src.filter(ImageFilter.GaussianBlur(radius)).point(lambda v, s=strength: int(min(255, v * s * 1.6)))
        img = Image.composite(Image.new("RGB", (S, S), color), img, g)
    if accent is not None:
        img = Image.composite(Image.new("RGB", (S, S), color), img, accent)
    img = Image.composite(Image.new("RGB", (S, S), (250, 252, 255)), img, glyph)
    return img.resize((OUT, OUT), Image.LANCZOS)


def canvas():
    m = Image.new("L", (S, S), 0)
    return m, ImageDraw.Draw(m)


def poly_line(d, pts, w=LW, closed=False):
    if closed:
        pts = list(pts) + [pts[0]]
    d.line(pts, fill=255, width=w, joint="curve")
    for p in pts:
        d.ellipse([p[0] - w / 2, p[1] - w / 2, p[0] + w / 2, p[1] + w / 2], fill=255)


def chevron(d, cx, cy, half, rise, w=LW):
    poly_line(d, [(cx - half, cy + rise / 2), (cx, cy - rise / 2), (cx + half, cy + rise / 2)], w)


def star_points(cx, cy, r_out, r_in, n, rot=-90):
    pts = []
    for i in range(n * 2):
        r = r_out if i % 2 == 0 else r_in
        a = math.radians(rot + i * 180 / n)
        pts.append((cx + r * math.cos(a), cy + r * math.sin(a)))
    return pts


# ---- 워든 (바리게이트 · 의무)

def barricade():
    m, d = canvas()
    a, ad = canvas()
    # 방탄판 세 칸: 굵은 틀 안에 가로 보강대, 가운데 칸 위에 관측창
    top, base = 250, 700
    for x0 in (190, 405, 620):
        d.rectangle([x0, top, x0 + 205, base], fill=255)
        d.rectangle([x0 + 34, top + 34, x0 + 171, base - 34], fill=0)
        d.rectangle([x0 + 34, top + 230, x0 + 171, top + 262], fill=255)
    d.rectangle([450, top + 80, 580, top + 125], fill=255)
    # 밑동 모래주머니 줄(요원 색)
    for i, x in enumerate(range(170, 830, 110)):
        ad.rounded_rectangle([x, base + 20, x + 104, base + 95], radius=34, fill=255)
    return compose(m, ICE, a)


def razor_wire():
    m, d = canvas()
    a, ad = canvas()
    # 옆으로 늘인 철조망 코일: 겹친 고리들 + 가시
    cy = 520
    for k in range(5):
        cx = 250 + k * 130
        d.ellipse([cx - 120, cy - 180, cx + 120, cy + 180], outline=255, width=40)
    for k in range(9):
        x = 220 + k * 73
        y = cy - 180 if k % 2 == 0 else cy + 180
        d.line([(x - 28, y - 28), (x + 28, y + 28)], fill=255, width=26)
        d.line([(x - 28, y + 28), (x + 28, y - 28)], fill=255, width=26)
    # 아래 둔화 지역 선
    ad.rounded_rectangle([160, 800, 864, 800 + LW], radius=LW // 2, fill=255)
    return compose(m, ICE, a)


def med_kit():
    m, d = canvas()
    a, ad = canvas()
    # 손잡이 달린 상자, 가운데 십자는 요원 색
    d.rounded_rectangle([190, 330, 834, 790], radius=60, fill=255)
    d.rounded_rectangle([390, 220, 634, 330], radius=40, outline=255, width=LW)
    d.rectangle([190, 470, 834, 488], fill=0)
    cx, cy, arm, th = 512, 560, 130, 84
    d.rectangle([cx - arm - 20, cy - arm - 20, cx + arm + 20, cy + arm + 20], fill=0)
    ad.rounded_rectangle([cx - th / 2, cy - arm, cx + th / 2, cy + arm], radius=16, fill=255)
    ad.rounded_rectangle([cx - arm, cy - th / 2, cx + arm, cy + th / 2], radius=16, fill=255)
    return compose(m, ICE, a)


def defibrillator():
    m, d = canvas()
    a, ad = canvas()
    # 패들 두 개(손잡이 + 판), 사이를 가로지르는 심전도 선(요원 색)
    for x in (300, 724):
        d.rounded_rectangle([x - 110, 520, x + 110, 600], radius=24, fill=255)
        d.rounded_rectangle([x - 40, 330, x + 40, 520], radius=30, fill=255)
    poly_line(ad, [(150, 760), (360, 760), (420, 660), (490, 880), (560, 700), (610, 760), (874, 760)], w=46)
    return compose(m, ICE, a)


# ---- 볼트 (돌격 장비)

def gas_pad():
    m, d = canvas()
    a, ad = canvas()
    # 납작한 발판(가운데 분사구) + 위로 뿜는 가스 화살표
    d.ellipse([190, 690, 834, 840], fill=255)
    d.ellipse([300, 725, 724, 805], fill=0)
    d.ellipse([440, 745, 584, 785], fill=255)
    chevron(ad, 512, 560, 170, 120)
    chevron(ad, 512, 410, 130, 95, w=46)
    chevron(ad, 512, 280, 90, 70, w=38)
    return compose(m, VOLT, a)


def flashbang():
    m, d = canvas()
    a, ad = canvas()
    # 원통형 섬광탄(위에 신관 · 고리), 둘레로 터지는 빛
    ad.polygon(star_points(512, 540, 430, 250, 8, rot=-90 + 22.5), fill=255)
    ad.rounded_rectangle([340, 300, 684, 800], radius=60, fill=0)
    d.rounded_rectangle([392, 370, 632, 760], radius=40, fill=255)
    for y in (450, 560, 670):
        d.rectangle([392, y, 632, y + 18], fill=0)
    d.rectangle([462, 300, 562, 370], fill=255)
    d.ellipse([560, 250, 680, 370], outline=255, width=30)
    return compose(m, VOLT, a)


def breach_dash():
    m, d = canvas()
    a, ad = canvas()
    # 앞으로 달리는 겹화살표 + 뒤에 남는 점선(감지 센서 흔적)
    for x in (470, 650):
        poly_line(d, [(x - 120, 300), (x + 90, 512), (x - 120, 724)], w=70)
    for x in (150, 250, 350):
        ad.ellipse([x - 32, 512 - 32, x + 32, 512 + 32], fill=255)
    return compose(m, VOLT, a)


def adrenaline():
    m, d = canvas()
    a, ad = canvas()
    # 비스듬한 자동 주사기 + 뒤로 뛰는 맥박 선
    body = [(300, 760), (230, 690), (640, 280), (710, 350)]
    d.polygon(body, fill=255)
    d.polygon([(640, 280), (710, 350), (770, 290), (700, 220)], fill=255)
    d.line([(735, 255), (840, 150)], fill=255, width=22)
    d.polygon([(420, 560), (480, 620), (560, 540), (500, 480)], fill=0)
    poly_line(ad, [(150, 860), (400, 860), (460, 760), (530, 940), (600, 800), (650, 860), (874, 860)], w=40)
    return compose(m, VOLT, a)


# ---- 아틀라스 (연막 · 전파 장비)

def cloud(d, cx, cy, w, fill=255):
    """뭉게구름: 아래가 평평한 원 세 개 + 둥근 바닥."""
    h = w * 0.42
    d.ellipse([cx - w * 0.5, cy - h * 0.3, cx - w * 0.05, cy + h * 0.5], fill=fill)
    d.ellipse([cx - w * 0.28, cy - h * 0.85, cx + w * 0.22, cy + h * 0.4], fill=fill)
    d.ellipse([cx + w * 0.02, cy - h * 0.5, cx + w * 0.5, cy + h * 0.5], fill=fill)
    d.rounded_rectangle([cx - w * 0.5, cy, cx + w * 0.5, cy + h * 0.5], radius=int(h * 0.25), fill=fill)


def footprint(d, cx, cy, size, fill=255):
    """발자국 하나: 발바닥 타원 + 발가락 점 셋."""
    d.ellipse([cx - size * 0.32, cy - size * 0.2, cx + size * 0.32, cy + size * 0.6], fill=fill)
    for k, dx in enumerate((-0.28, 0.0, 0.28)):
        r = size * (0.12 if k != 1 else 0.14)
        d.ellipse([cx + dx * size - r, cy - size * 0.48 - r, cx + dx * size + r, cy - size * 0.48 + r], fill=fill)


def smoke_stealth():
    m, d = canvas()
    a, ad = canvas()
    # 연막 속 발자국에 빗금 = 연막 안에서 소리 없이 움직임
    cloud(d, 512, 730, 600)
    footprint(ad, 400, 360, 250)
    footprint(ad, 630, 260, 250)
    ad.line([(250, 560), (800, 110)], fill=0, width=int(LW * 1.6))
    poly_line(ad, [(265, 545), (785, 125)], w=40)
    return compose(m, FOG, a)


def tear_gas():
    m, d = canvas()
    a, ad = canvas()
    # 원통 가스탄에서 피어오르는 가스 + 눈물방울
    d.rounded_rectangle([250, 520, 450, 860], radius=36, fill=255)
    d.rectangle([250, 600, 450, 630], fill=0)
    d.rectangle([310, 470, 390, 520], fill=255)
    cloud(d, 600, 520, 380)
    cloud(d, 690, 330, 260)
    ad.polygon([(790, 600), (720, 730), (860, 730)], fill=255)
    ad.ellipse([716, 660, 864, 808], fill=255)
    return compose(m, FOG, a)


def smoke_drop():
    m, d = canvas()
    a, ad = canvas()
    # 위에서 떨어지는 연막통 + 내려앉아 퍼지는 구름
    cloud(d, 512, 740, 640)
    ad.rounded_rectangle([452, 160, 572, 400], radius=24, fill=255)
    ad.rectangle([452, 220, 572, 240], fill=0)
    for x in (380, 644):
        ad.line([(x, 160), (x, 330)], fill=255, width=30)
    poly_line(ad, [(432, 440), (512, 500), (592, 440)], w=40)
    return compose(m, FOG, a)


def jammer():
    m, d = canvas()
    a, ad = canvas()
    # 안테나 둘 달린 방해기 상자 + 끊긴 신호 호
    d.rounded_rectangle([260, 560, 764, 840], radius=40, fill=255)
    d.rectangle([330, 640, 520, 760], fill=0)
    d.ellipse([600, 660, 680, 740], fill=0)
    d.line([(330, 560), (270, 300)], fill=255, width=32)
    d.line([(694, 560), (754, 300)], fill=255, width=32)
    cx, cy = 512, 470
    for rr in (100, 190, 280):
        ad.arc([cx - rr, cy - rr, cx + rr, cy + rr], 235, 305, fill=255, width=LW)
    ad.line([(360, 120), (680, 440)], fill=0, width=LW * 2)
    poly_line(ad, [(380, 140), (660, 420)])
    return compose(m, FOG, a)


# ---- 공용

def bomb():
    m, d = canvas()
    a, ad = canvas()
    # 육각 장치 + 가운데 표시등, 위로 신호 호
    cx, cy, r = 512, 600, 250
    hexpts = [(cx + r * math.cos(math.radians(60 * i + 30)), cy + r * math.sin(math.radians(60 * i + 30))) for i in range(6)]
    d.polygon(hexpts, fill=255)
    d.ellipse([cx - 80, cy - 80, cx + 80, cy + 80], fill=0)
    ad.ellipse([cx - 50, cy - 50, cx + 50, cy + 50], fill=255)
    for rr, w in ((200, LW), (320, 46)):
        ad.arc([cx - rr, cy - 140 - rr - 40, cx + rr, cy - 140 + rr - 40], 235, 305, fill=255, width=w)
    return compose(m, BOMB, a)


ICONS = {
    "T_SkillIcon_Warden_Barricade": barricade,
    "T_SkillIcon_Warden_RazorWire": razor_wire,
    "T_SkillIcon_Warden_MedKit": med_kit,
    "T_SkillIcon_Warden_Defibrillator": defibrillator,
    "T_SkillIcon_Volt_GasPad": gas_pad,
    "T_SkillIcon_Volt_Flashbang": flashbang,
    "T_SkillIcon_Volt_BreachDash": breach_dash,
    "T_SkillIcon_Volt_Adrenaline": adrenaline,
    "T_SkillIcon_Atlas_SmokeStealth": smoke_stealth,
    "T_SkillIcon_Atlas_TearGas": tear_gas,
    "T_SkillIcon_Atlas_SmokeDrop": smoke_drop,
    "T_SkillIcon_Atlas_Jammer": jammer,
    "T_SkillIcon_Bomb": bomb,
}

if __name__ == "__main__":
    names = sys.argv[1:] or list(ICONS)
    tiles = []
    for name in names:
        img = ICONS[name]()
        img.save(os.path.join(DST, name + ".png"))
        tiles.append(img)
    # 미리보기: 육각 마스크 없이 한 줄
    sheet = Image.new("RGB", (OUT * len(tiles) + 8 * (len(tiles) - 1), OUT), (40, 40, 40))
    hexmask = os.path.join(HERE, "hexmask.png")  # 없으면 마스크 없이
    hm = Image.open(hexmask).convert("RGBA").split()[3].resize((OUT, OUT)) if os.path.exists(hexmask) else None
    for i, t in enumerate(tiles):
        sheet.paste(t, (i * (OUT + 8), 0), hm)
    sheet.save(os.path.join(HERE, "preview.png"))
    print("ok", len(tiles))

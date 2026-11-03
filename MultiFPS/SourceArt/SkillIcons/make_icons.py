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


def bolt(cx, cy, h, w):
    """번개 모양 다각형(위에서 아래로 꺾임)."""
    return [
        (cx + w * 0.15, cy - h / 2),
        (cx - w * 0.45, cy + h * 0.06),
        (cx - w * 0.02, cy + h * 0.06),
        (cx - w * 0.2, cy + h / 2),
        (cx + w * 0.45, cy - h * 0.1),
        (cx + w * 0.04, cy - h * 0.1),
        (cx + w * 0.3, cy - h / 2),
    ]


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


# ---- 볼트 (번개)

def lightning_pad():
    m, d = canvas()
    a, ad = canvas()
    # 납작한 발판 + 위로 튀는 화살표
    d.ellipse([200, 690, 824, 830], fill=255)
    d.ellipse([270, 715, 754, 795], fill=0)
    d.polygon(bolt(512, 755, 70, 120), fill=255)
    chevron(ad, 512, 560, 170, 120)
    chevron(ad, 512, 410, 130, 95, w=46)
    chevron(ad, 512, 280, 90, 70, w=38)
    return compose(m, VOLT, a)


def lightning_flash():
    m, d = canvas()
    a, ad = canvas()
    # 터지는 빛 별 + 가운데 번개
    ad.polygon(star_points(512, 512, 400, 170, 8, rot=-90 + 22.5), fill=255)
    ad.ellipse([512 - 230, 512 - 230, 512 + 230, 512 + 230], fill=0)
    d.ellipse([512 - 200, 512 - 200, 512 + 200, 512 + 200], outline=255, width=LW)
    d.polygon(bolt(512, 512, 300, 230), fill=255)
    return compose(m, VOLT, a)


def thunder_dash():
    m, d = canvas()
    a, ad = canvas()
    # 오른쪽으로 달리는 번개 + 뒤에 남는 흔적 선
    d.polygon([(p[0] + 100, p[1]) for p in bolt(560, 512, 520, 360)], fill=255)
    for y, x0, x1 in ((360, 140, 430), (512, 200, 400), (664, 140, 430)):
        ad.rounded_rectangle([x0, y - LW / 2, x1, y + LW / 2], radius=LW // 2, fill=255)
    return compose(m, VOLT, a)


def surge():
    m, d = canvas()
    a, ad = canvas()
    # 가운데 번개, 둘레로 터지는 전류 고리
    d.polygon(bolt(512, 512, 460, 330), fill=255)
    r = 360
    for k in range(6):
        start = k * 60 + 8
        ad.arc([512 - r, 512 - r, 512 + r, 512 + r], start, start + 36, fill=255, width=LW)
    for k in range(6):
        ang = math.radians(k * 60 + 26 + 30)
        x0, y0 = 512 + math.cos(ang) * 410, 512 + math.sin(ang) * 410
        x1, y1 = 512 + math.cos(ang) * 470, 512 + math.sin(ang) * 470
        poly_line(ad, [(x0, y0), (x1, y1)], w=40)
    return compose(m, VOLT, a)


# ---- 아틀라스 (안개)

def cloud(d, cx, cy, w, fill=255):
    """뭉게구름: 아래가 평평한 원 세 개 + 둥근 바닥."""
    h = w * 0.42
    d.ellipse([cx - w * 0.5, cy - h * 0.3, cx - w * 0.05, cy + h * 0.5], fill=fill)
    d.ellipse([cx - w * 0.28, cy - h * 0.85, cx + w * 0.22, cy + h * 0.4], fill=fill)
    d.ellipse([cx + w * 0.02, cy - h * 0.5, cx + w * 0.5, cy + h * 0.5], fill=fill)
    d.rounded_rectangle([cx - w * 0.5, cy, cx + w * 0.5, cy + h * 0.5], radius=int(h * 0.25), fill=fill)


def fog_step():
    m, d = canvas()
    a, ad = canvas()
    # 연막 둘 사이를 건너뛰는 점선 호
    cloud(d, 270, 690, 330)
    cloud(d, 754, 690, 330)
    r = 250
    for k in range(5):
        start = 200 + k * 28
        ad.arc([512 - r, 600 - r, 512 + r, 600 + r], start, start + 16, fill=255, width=LW)
    ad.polygon([(700, 330), (800, 450), (650, 470)], fill=255)
    return compose(m, FOG, a)


def blind_orb():
    m, d = canvas()
    a, ad = canvas()
    # 눈 + 사방에서 좁혀 오는 모서리 = 시야가 좁아짐
    d.chord([212, 352, 812, 812], 200, 340, fill=255)
    d.chord([212, 212, 812, 672], 20, 160, fill=255)
    d.polygon([(250, 512), (380, 440), (644, 440), (774, 512), (644, 584), (380, 584)], fill=255)
    d.ellipse([432, 432, 592, 592], fill=0)
    d.ellipse([472, 472, 552, 552], fill=255)
    for sx, sy in ((-1, -1), (1, -1), (-1, 1), (1, 1)):
        x0, y0 = 512 + sx * 380, 512 + sy * 380
        poly_line(ad, [(x0, y0 - sy * 150), (x0, y0), (x0 - sx * 150, y0)])
    return compose(m, FOG, a)


def fog_orb():
    m, d = canvas()
    a, ad = canvas()
    # 고른 자리에 내려앉는 연막: 위치 핀 + 아래 구름
    cloud(d, 512, 700, 600)
    ad.ellipse([392, 150, 632, 390], fill=255)
    ad.polygon([(405, 320), (619, 320), (512, 520)], fill=255)
    ad.ellipse([462, 220, 562, 320], fill=0)
    return compose(m, FOG, a)


def dense_fog():
    m, d = canvas()
    a, ad = canvas()
    # 넓게 깔린 안개 띠 + 끊긴 신호(정보 차단)
    for y, x0, x1 in ((600, 170, 854), (720, 230, 794), (840, 300, 724)):
        d.rounded_rectangle([x0, y - LW * 0.75, x1, y + LW * 0.75], radius=int(LW * 0.75), fill=255)
    cx, cy = 512, 470
    for rr in (110, 210, 310):
        ad.arc([cx - rr, cy - rr, cx + rr, cy + rr], 225, 315, fill=255, width=LW)
    ad.line([(330, 130), (700, 500)], fill=0, width=LW * 2)
    poly_line(ad, [(350, 150), (680, 480)])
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
    "T_SkillIcon_Volt_LightningPad": lightning_pad,
    "T_SkillIcon_Volt_LightningFlash": lightning_flash,
    "T_SkillIcon_Volt_ThunderDash": thunder_dash,
    "T_SkillIcon_Volt_Surge": surge,
    "T_SkillIcon_Atlas_FogStep": fog_step,
    "T_SkillIcon_Atlas_BlindOrb": blind_orb,
    "T_SkillIcon_Atlas_FogOrb": fog_orb,
    "T_SkillIcon_Atlas_DenseFog": dense_fog,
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

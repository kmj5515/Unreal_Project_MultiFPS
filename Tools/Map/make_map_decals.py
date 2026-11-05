"""L_Outpost 데칼 그림을 만든다. 실행: py -3 make_map_decals.py → Decals/*.png (에디터 밖, Pillow).
가져오기 · 재질 · 배치는 dress_details.py가 한다.

  T_Decal_Site_A/B         사이트 벽에 칠한 큰 글자(스텐실 노랑, 테두리 사각형)
  T_Decal_Guide_<글자>_<R|L>  길 안내: 글자 + 화살표(오른쪽 · 왼쪽). 데칼을 돌리면 글자도 돌아가 방향마다 따로 그린다
  T_Decal_Stain_1~3        바닥 얼룩: 기름 · 그을음 · 젖은 흙
페인트는 군데군데 벗겨진 모양(작은 얼룩 노이즈로 알파를 깎음). 색은 흰색으로 그려 재질에서 칠한다.
"""
import math, os, random
from PIL import Image, ImageDraw, ImageFilter, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "Decals")
FONT = "C:/Windows/Fonts/impact.ttf"
rng = random.Random(11)


def wear(alpha, amount):
    """벗겨진 페인트: 크고 작은 얼룩 노이즈로 알파를 깎는다."""
    w, h = alpha.size
    noise = Image.new("L", (w // 8, h // 8))
    noise.putdata([rng.randint(0, 255) for _ in range(noise.width * noise.height)])
    noise = noise.resize((w, h), Image.BICUBIC).filter(ImageFilter.GaussianBlur(3))
    fine = Image.new("L", (w // 2, h // 2))
    fine.putdata([rng.randint(0, 255) for _ in range(fine.width * fine.height)])
    fine = fine.resize((w, h), Image.BICUBIC)
    a, n, f = alpha.load(), noise.load(), fine.load()
    for y in range(h):
        for x in range(w):
            v = (n[x, y] * 0.7 + f[x, y] * 0.3) / 255.0
            cut = 1.0 if v > amount else max(0.0, (v - amount + 0.08) / 0.08)
            a[x, y] = int(a[x, y] * cut * 0.92)
    return alpha


def save(alpha, name):
    image = Image.new("RGBA", alpha.size, (255, 255, 255, 0))
    image.putalpha(alpha)
    image.save(os.path.join(OUT, name + ".png"))
    print("ok", name)


def site(letter):
    size = 1024
    alpha = Image.new("L", (size, size), 0)
    d = ImageDraw.Draw(alpha)
    d.rectangle((40, 40, size - 40, size - 40), outline=255, width=46)
    font = ImageFont.truetype(FONT, 760)
    box = d.textbbox((0, 0), letter, font=font)
    d.text(((size - (box[2] - box[0])) / 2 - box[0], (size - (box[3] - box[1])) / 2 - box[1]), letter, fill=255, font=font)
    # 스텐실 다리: 글자를 가로지르는 빈 띠
    d.rectangle((0, size // 2 - 14, size, size // 2 + 14), fill=0)
    save(wear(alpha, 0.32), "T_Decal_Site_" + letter)


def guide(letter, direction):
    w, h = 1024, 512
    alpha = Image.new("L", (w, h), 0)
    d = ImageDraw.Draw(alpha)
    font = ImageFont.truetype(FONT, 400)
    box = d.textbbox((0, 0), letter, font=font)
    lw = box[2] - box[0]
    arrow_w = 520
    total = lw + 60 + arrow_w
    x0 = (w - total) / 2
    if direction == "R":
        tx, ax = x0, x0 + lw + 60
    else:
        ax, tx = x0, x0 + arrow_w + 60
    d.text((tx - box[0], (h - (box[3] - box[1])) / 2 - box[1]), letter, fill=255, font=font)
    cy, shaft = h / 2, 70
    head = 200
    if direction == "R":
        pts = [(ax, cy - shaft / 2), (ax + arrow_w - head, cy - shaft / 2), (ax + arrow_w - head, cy - head * 0.8),
               (ax + arrow_w, cy), (ax + arrow_w - head, cy + head * 0.8), (ax + arrow_w - head, cy + shaft / 2), (ax, cy + shaft / 2)]
    else:
        pts = [(ax + arrow_w, cy - shaft / 2), (ax + head, cy - shaft / 2), (ax + head, cy - head * 0.8),
               (ax, cy), (ax + head, cy + head * 0.8), (ax + head, cy + shaft / 2), (ax + arrow_w, cy + shaft / 2)]
    d.polygon(pts, fill=255)
    save(wear(alpha, 0.3), "T_Decal_Guide_%s_%s" % (letter, direction))


def stain(index):
    size = 512
    alpha = Image.new("L", (size, size), 0)
    d = ImageDraw.Draw(alpha)
    c = size / 2
    if index == 2:
        # 그을음: 가운데 진하고 바깥으로 갈라져 퍼지는 자국
        for _ in range(60):
            a = rng.uniform(0, 2 * math.pi)
            r = rng.uniform(60, 230)
            d.line((c, c, c + math.cos(a) * r, c + math.sin(a) * r), fill=rng.randint(90, 200), width=rng.randint(6, 22))
        d.ellipse((c - 110, c - 110, c + 110, c + 110), fill=230)
    else:
        # 기름 · 젖은 흙: 겹친 둥근 얼룩
        for _ in range(14 if index == 1 else 22):
            r = rng.uniform(40, 120 if index == 1 else 90)
            x, y = c + rng.uniform(-110, 110), c + rng.uniform(-110, 110)
            d.ellipse((x - r, y - r * rng.uniform(0.6, 1.0), x + r, y + r * rng.uniform(0.6, 1.0)), fill=rng.randint(150, 230))
    alpha = alpha.filter(ImageFilter.GaussianBlur(10 if index != 2 else 6))
    # 가장자리는 0으로 떨어지게
    edge = Image.new("L", (size, size), 0)
    ImageDraw.Draw(edge).ellipse((20, 20, size - 20, size - 20), fill=255)
    alpha = Image.composite(alpha, Image.new("L", (size, size), 0), edge.filter(ImageFilter.GaussianBlur(30)))
    save(alpha, "T_Decal_Stain_%d" % index)


os.makedirs(OUT, exist_ok=True)
for letter in "AB":
    site(letter)
    for direction in "RL":
        guide(letter, direction)
for i in (1, 2, 3):
    stain(i)

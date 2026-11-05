"""요원 초상화 2단계: Render/<요원>.png(배경 없음)를 역할 색 배경에 얹어 T_Portrait_<요원>.png(512, 불투명)로 만든다.
실행: py -3 compose_portraits.py (Pillow). 다음: import_portraits.py.
UI가 테두리를 그리므로 여기선 테두리 없이 배경 · 실루엣 빛만. 글자 없음(번역 대상이 아님).
"""
import os

from PIL import Image, ImageChops, ImageDraw, ImageFilter

HERE = os.path.dirname(os.path.abspath(__file__))
SIZE = 512
# 역할 색(WDAgentSelectWidget GetRoleColor와 같게)
ROLE = {"Volt": (1.0, 0.66, 0.18), "Atlas": (0.62, 0.45, 1.0), "Warden": (0.35, 0.72, 1.0)}
# 렌더(768)에서 잘라 쓸 정사각형: 머리가 위 1/3에 오게
CROP = (80, 10, 700, 630)


def rgb(color, scale=1.0):
    return tuple(int(max(0, min(255, c * 255 * scale))) for c in color)


def background(color):
    """어두운 바탕 + 머리 뒤 역할 색 원광 + 아래로 진해지는 그늘 + 옅은 사선 무늬."""
    image = Image.new("RGB", (SIZE, SIZE), (14, 16, 20))
    glow = Image.new("L", (SIZE, SIZE), 0)
    ImageDraw.Draw(glow).ellipse((SIZE * 0.08, -SIZE * 0.1, SIZE * 0.92, SIZE * 0.72), fill=255)
    glow = glow.filter(ImageFilter.GaussianBlur(SIZE * 0.14))
    image = Image.composite(Image.new("RGB", (SIZE, SIZE), rgb(color, 0.42)), image, glow.point(lambda v: int(v * 0.85)))
    stripes = Image.new("L", (SIZE, SIZE), 0)
    draw = ImageDraw.Draw(stripes)
    for x in range(-SIZE, SIZE * 2, 22):
        draw.line((x, SIZE, x + SIZE, 0), fill=20, width=7)
    image = Image.composite(Image.new("RGB", (SIZE, SIZE), rgb(color, 0.8)), image, stripes)
    shade = Image.linear_gradient("L").resize((SIZE, SIZE)).point(lambda v: int(max(0, v - 110) * 1.4))
    return Image.composite(Image.new("RGB", (SIZE, SIZE), (8, 9, 12)), image, shade)


def compose(name, color):
    figure = Image.open(os.path.join(HERE, "Render", name + ".png")).convert("RGBA").crop(CROP).resize((SIZE, SIZE), Image.LANCZOS)
    alpha = figure.getchannel("A")
    image = background(color)
    # 실루엣 바깥으로 번지는 역할 색 빛(테두리 조명을 강조)
    halo = alpha.filter(ImageFilter.MaxFilter(5)).filter(ImageFilter.GaussianBlur(10))
    halo = ImageChops.subtract(halo, alpha).point(lambda v: int(v * 0.8))
    image = Image.composite(Image.new("RGB", (SIZE, SIZE), rgb(color)), image, halo)
    image.paste(figure.convert("RGB"), (0, 0), alpha)
    # 아래 가장자리는 몸이 잘린 자리라 바탕으로 녹인다
    fade = Image.linear_gradient("L").resize((SIZE, SIZE)).point(lambda v: int(max(0, v - 190) * 3.9))
    image = Image.composite(Image.new("RGB", (SIZE, SIZE), (8, 9, 12)), image, fade)
    path = os.path.join(HERE, "T_Portrait_%s.png" % name)
    image.save(path)
    print("ok", path)


for agent, role_color in ROLE.items():
    compose(agent, role_color)

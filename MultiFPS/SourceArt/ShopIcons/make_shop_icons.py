"""상점 아이콘 생성: 총은 오른쪽을 향한 옆모습 흰 실루엣(투명 바탕, 320x128), 방어구는 방패(128x128).
설계 좌표는 320x128 기준이고 4배로 그려 줄인다.
실행: py -3 make_shop_icons.py [이름...] (Pillow 필요) → 같은 폴더 PNG를 /Game/UI/ShopIcons로 다시 가져오기."""
import os, sys
from PIL import Image, ImageDraw

K = 4  # 확대 배율
HERE = os.path.dirname(os.path.abspath(__file__))


class Art:
    def __init__(self, w=320, h=128):
        self.w, self.h = w, h
        self.m = Image.new("L", (w * K, h * K), 0)
        self.d = ImageDraw.Draw(self.m)

    def poly(self, pts, on=True):
        self.d.polygon([(x * K, y * K) for x, y in pts], fill=255 if on else 0)

    def rect(self, x0, y0, x1, y1, r=1.5, on=True):
        self.d.rounded_rectangle([x0 * K, y0 * K, x1 * K, y1 * K], radius=r * K, fill=255 if on else 0)

    def ellipse(self, x0, y0, x1, y1, on=True):
        self.d.ellipse([x0 * K, y0 * K, x1 * K, y1 * K], fill=255 if on else 0)

    def ring(self, x0, y0, x1, y1, width):
        self.d.ellipse([x0 * K, y0 * K, x1 * K, y1 * K], outline=255, width=int(width * K))

    def save(self, name):
        alpha = self.m.resize((self.w, self.h), Image.LANCZOS)
        img = Image.new("RGBA", (self.w, self.h), (255, 255, 255, 0))
        img.putalpha(alpha)
        img.save(os.path.join(HERE, name + ".png"))
        return img


def trigger_guard(a, x, y, w=22, h=14):
    """방아쇠울: 아래로 둥근 고리."""
    a.d.arc([x * K, (y - h) * K, (x + w) * K, (y + h) * K], 0, 180, fill=255, width=int(3 * K))
    a.rect(x + w * 0.45, y - 2, x + w * 0.55, y + h * 0.55, r=1)


def pistol():
    a = Art()
    a.rect(92, 40, 236, 60, r=3)                      # 슬라이드
    for x in range(110, 140, 6):                       # 슬라이드 홈
        a.rect(x, 43, x + 2.5, 57, r=0.5, on=False)
    a.rect(100, 60, 220, 68, r=2)                     # 프레임
    a.rect(226, 36, 232, 41, r=0.5)                   # 가늠쇠
    a.poly([(104, 64), (146, 64), (138, 112), (100, 112), (96, 104)])  # 손잡이
    a.rect(100, 104, 140, 114, r=3)
    trigger_guard(a, 146, 68)
    return a


def heavy_pistol():
    a = Art()
    a.rect(170, 42, 262, 56, r=2)                     # 총열
    a.rect(170, 56, 258, 62, r=1.5)                   # 총열 아래 막대
    a.rect(254, 36, 260, 43, r=0.5)
    a.rect(118, 36, 176, 70, r=8)                     # 탄창 실린더
    for y in (44, 54, 64):
        a.rect(126, y - 1.5, 168, y + 1.5, r=1, on=False)
    a.poly([(110, 40), (122, 30), (128, 38)])         # 공이치기
    a.poly([(106, 58), (130, 66), (120, 116), (88, 114), (84, 102), (98, 70)])  # 굽은 손잡이
    trigger_guard(a, 128, 70, w=24)
    return a


def smg():
    a = Art()
    a.rect(96, 38, 220, 66, r=3)                      # 몸통
    a.rect(220, 44, 262, 60, r=2)                     # 덮개
    a.rect(262, 47, 300, 57, r=4)                     # 소음기
    a.rect(124, 30, 176, 38, r=1.5)                   # 레일
    a.rect(132, 24, 156, 32, r=2)                     # 조준경
    a.rect(156, 66, 172, 114, r=2)                    # 곧은 탄창
    a.poly([(108, 62), (128, 62), (124, 100), (104, 100)])  # 손잡이
    trigger_guard(a, 128, 68, w=24, h=12)
    a.rect(40, 42, 96, 48, r=2)                       # 접이 개머리 틀
    a.rect(40, 58, 96, 62, r=1.5)
    a.rect(34, 40, 44, 84, r=3)
    return a


def shotgun():
    a = Art()
    a.rect(140, 42, 310, 51, r=2)                     # 총열
    a.rect(150, 53, 286, 61, r=3)                     # 탄창관
    a.rect(196, 51, 248, 68, r=4)                     # 펌프 손잡이
    for x in range(204, 244, 8):
        a.rect(x, 53, x + 3, 66, r=0.5, on=False)
    a.rect(96, 38, 152, 64, r=3)                      # 기관부
    a.poly([(10, 50), (100, 40), (104, 64), (70, 72), (22, 88), (8, 88)])  # 개머리판
    a.poly([(88, 60), (110, 60), (100, 92), (80, 88)])  # 손잡이 목
    trigger_guard(a, 108, 64)
    return a


def rifle():
    a = Art()
    a.rect(92, 38, 202, 64, r=3)                      # 기관부
    a.rect(202, 42, 262, 60, r=3)                     # 총열 덮개
    for x in range(210, 256, 9):
        a.rect(x, 46, x + 4, 56, r=1, on=False)
    a.rect(262, 48, 298, 54, r=1)                     # 총열
    a.rect(296, 45, 308, 57, r=1.5)                   # 소염기
    a.rect(100, 30, 236, 37, r=1.5)                   # 레일
    a.rect(250, 30, 256, 42, r=0.5)                   # 가늠쇠
    a.poly([(146, 62), (168, 62), (180, 108), (160, 112)])  # 굽은 탄창
    a.poly([(106, 60), (126, 60), (120, 98), (100, 96)])    # 손잡이
    trigger_guard(a, 124, 66, w=22, h=10)
    a.poly([(20, 44), (92, 40), (92, 62), (40, 70), (20, 82), (14, 82), (14, 46)])  # 개머리판
    return a


def machine_gun():
    a = Art()
    a.rect(90, 34, 216, 68, r=4)                      # 큰 몸통
    a.rect(216, 40, 284, 62, r=3)                     # 방열 덮개
    for x in range(222, 280, 8):
        a.ellipse(x, 47, x + 5, 55, on=False)
    a.rect(284, 47, 314, 55, r=1.5)                   # 긴 총열
    a.rect(110, 26, 200, 34, r=2)                     # 덮개 손잡이
    a.rect(136, 68, 196, 104, r=4)                    # 상자 탄창
    a.poly([(98, 64), (118, 64), (112, 100), (92, 98)])   # 손잡이
    trigger_guard(a, 116, 70, w=20, h=10)
    a.poly([(262, 62), (268, 62), (248, 112), (242, 110)])  # 양각대
    a.poly([(272, 62), (278, 62), (292, 112), (286, 114)])
    a.poly([(12, 40), (90, 38), (90, 66), (12, 82)])        # 개머리판
    return a


def sniper():
    a = Art()
    a.rect(150, 46, 316, 54, r=1.5)                   # 긴 총열
    a.rect(304, 43, 318, 57, r=2)                     # 제동기
    a.rect(88, 40, 160, 64, r=3)                      # 기관부
    a.rect(84, 18, 196, 30, r=6)                      # 조준경
    a.rect(76, 16, 96, 32, r=4)
    a.rect(186, 14, 208, 34, r=5)
    a.rect(108, 30, 116, 40, r=1)                     # 조준경 고리
    a.rect(164, 30, 172, 46, r=1)
    a.ellipse(150, 58, 162, 70)                       # 노리쇠 손잡이
    a.rect(142, 56, 152, 61, r=1)
    a.rect(124, 64, 142, 84, r=2)                     # 작은 탄창
    a.poly([(8, 46), (90, 40), (90, 66), (64, 66), (52, 92), (12, 92), (6, 84)])  # 개머리판
    a.ellipse(56, 62, 74, 80, on=False)               # 엄지 구멍
    trigger_guard(a, 100, 66, w=20, h=10)
    return a


def knife():
    a = Art()
    a.poly([(160, 54), (276, 50), (300, 58), (276, 66), (160, 66)])  # 날
    a.poly([(176, 56), (270, 54), (282, 58), (176, 58)], on=False)    # 날 홈
    a.rect(150, 40, 160, 80, r=2)                     # 코등이
    a.rect(70, 50, 152, 70, r=8)                      # 손잡이
    for x in range(86, 146, 12):
        a.rect(x, 52, x + 3, 68, r=1, on=False)
    a.ellipse(60, 52, 76, 68)
    return a


def shield(heavy):
    a = Art(128, 128)
    outline = [(64, 10), (112, 26), (106, 76), (64, 118), (22, 76), (16, 26)]
    a.poly(outline)
    inner = [(64, 22), (100, 34), (95, 72), (64, 104), (33, 72), (28, 34)]
    a.poly(inner, on=False)
    if heavy:
        a.poly([(64, 30), (92, 40), (88, 70), (64, 94), (40, 70), (36, 40)])
    else:
        a.poly([(64, 30), (64, 94), (40, 70), (36, 40)])  # 반만 채운 방패
    return a


ICONS = {
    "T_ShopIcon_Pistol": pistol,
    "T_ShopIcon_HeavyPistol": heavy_pistol,
    "T_ShopIcon_SMG": smg,
    "T_ShopIcon_Shotgun": shotgun,
    "T_ShopIcon_Rifle": rifle,
    "T_ShopIcon_MachineGun": machine_gun,
    "T_ShopIcon_SniperRifle": sniper,
    "T_ShopIcon_Knife": knife,
    "T_ShopIcon_LightArmor": lambda: shield(False),
    "T_ShopIcon_HeavyArmor": lambda: shield(True),
}

if __name__ == "__main__":
    names = sys.argv[1:] or list(ICONS)
    tiles = [ICONS[n]().save(n) for n in names]
    # 미리보기: 어두운 판에 두 줄
    cols = 4
    rows = (len(tiles) + cols - 1) // cols
    sheet = Image.new("RGBA", (cols * 330, rows * 138), (24, 28, 36, 255))
    for i, t in enumerate(tiles):
        sheet.alpha_composite(t, ((i % cols) * 330 + 5, (i // cols) * 138 + 5))
    sheet.save(os.path.join(HERE, "preview.png"))
    print("ok", len(tiles))

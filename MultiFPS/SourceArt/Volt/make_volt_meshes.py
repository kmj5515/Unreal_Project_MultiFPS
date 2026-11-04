"""볼트 장비 메시(OBJ)를 만든다. 실행: py -3 make_volt_meshes.py → 같은 폴더에 OBJ 2개.
단위 cm, 재질 슬롯은 usemtl 첫 등장 순서(../obj_mesh.py).

  SM_GasPad         압축가스 발판: 반지름 50 · 높이 6 팔각 판, 밑면 가운데가 원점(AWDLaunchPad가 Radius에 맞춰 가로로 늘림)
                    슬롯 0 판 · 슬롯 1 분사구 격자 · 슬롯 2 경고등 · 슬롯 3 경고 띠
  SM_Flashbang      섬광탄: 구멍 뚫린 원통(가운데가 원점, 높이 축 Z). 손에 들 때 · 날아갈 때 같은 모양
                    슬롯 0 몸통 · 슬롯 1 검정(구멍 · 신관) · 슬롯 2 흰 띠
"""
import math, os, sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
from obj_mesh import Mesh  # noqa: E402

HERE = os.path.dirname(os.path.abspath(__file__))

# ---- 가스 발판: 낮은 팔각 판, 가운데 분사구 격자, 가장자리에 경고등 넷 · 경고 띠 넷
g = Mesh("SM_GasPad")
g.cylinder_z("Plate", (0, 0, 0), 52, 4)  # 팔각 꼭짓점 기준 52면 변 가운데가 약 48
g.cylinder_z("Vent", (0, 0, 4), 30, 1.2)
for y in range(-24, 25, 8):  # 격자 막대
    half = math.sqrt(max(30 ** 2 - y ** 2, 0)) * 0.9
    g.box("Plate", (-half, y - 1.2, 5.2), (half, y + 1.2, 6.2))
g.cylinder_z("Plate", (0, 0, 4), 8, 2.5)  # 가운데 노즐
for i in range(4):
    a = math.pi / 4 + i * math.pi / 2
    x, y = math.cos(a) * 41, math.sin(a) * 41
    g.box("Light", (x - 3, y - 3, 4), (x + 3, y + 3, 6))
for i in range(4):
    a = i * math.pi / 2
    x, y = math.cos(a) * 41, math.sin(a) * 41
    # 띠는 둘레 방향으로 길게
    hx, hy = (2, 8) if i % 2 == 0 else (8, 2)
    g.box("Stripe", (x - hx, y - hy, 4), (x + hx, y + hy, 4.6))
g.write(HERE)

# ---- 섬광탄: 회색 원통 몸통에 구멍 세 줄, 위에 신관과 안전 손잡이, 흰 띠
f = Mesh("SM_Flashbang")
f.cylinder_z("Body", (0, 0, -5.5), 2.8, 10, sides=10)
for z in (-3.5, -0.5, 2.5):
    for k in range(6):
        a = k * math.pi / 3
        x, y = math.cos(a) * 2.75, math.sin(a) * 2.75
        f.box("Black", (x - 0.45, y - 0.45, z - 0.45), (x + 0.45, y + 0.45, z + 0.45))
f.cylinder_z("Band", (0, 0, 4.5), 2.9, 0.8, sides=10)
f.cylinder_z("Black", (0, 0, 5.3), 1.4, 1.4, sides=8)
f.box("Black", (0.8, -0.6, 5.3), (3.4, 0.6, 6.1))
f.write(HERE)

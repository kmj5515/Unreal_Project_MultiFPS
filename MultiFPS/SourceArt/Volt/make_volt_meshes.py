"""볼트 장비 메시(OBJ)를 만든다. 실행: py -3 make_volt_meshes.py → 같은 폴더에 OBJ 1개.
단위 cm, 재질 슬롯은 usemtl 첫 등장 순서(../obj_mesh.py).

  SM_GasPad         압축가스 발판: 반지름 50 · 높이 6 팔각 판, 밑면 가운데가 원점(AWDLaunchPad가 Radius에 맞춰 가로로 늘림)
                    슬롯 0 판 · 슬롯 1 분사구 격자 · 슬롯 2 경고등 · 슬롯 3 경고 띠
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

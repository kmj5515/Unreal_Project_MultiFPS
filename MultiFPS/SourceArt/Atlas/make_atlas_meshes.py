"""아틀라스 장비 메시(OBJ)를 만든다. 실행: py -3 make_atlas_meshes.py → 같은 폴더에 OBJ 2개.
단위 cm, 재질 슬롯은 usemtl 첫 등장 순서(../obj_mesh.py).

  SM_Jammer          전파 방해기: 바닥에 놓는 상자(밑면 가운데가 원점) + 안테나 셋
                     슬롯 0 상자 · 슬롯 1 검정(화면 · 손잡이 · 안테나) · 슬롯 2 빨간 표시등
  SM_TearGasCanister 최루탄: 원통(가운데가 원점, 높이 축 Z)
                     슬롯 0 몸통 · 슬롯 1 검정(뚜껑 · 신관) · 슬롯 2 노란 띠
"""
import os, sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
from obj_mesh import Mesh  # noqa: E402

HERE = os.path.dirname(os.path.abspath(__file__))

# ---- 전파 방해기: 군용 통신 상자, 앞면 화면 · 표시등, 위에 손잡이와 길이가 다른 안테나 셋
j = Mesh("SM_Jammer")
j.box("Case", (-22, -15, 0), (22, 15, 18))
j.box("Case", (-23, -16, 0), (23, 16, 3))  # 밑 테두리
j.box("Black", (-14, -15.6, 6), (4, -15, 14))  # 앞면 화면
j.box("Black", (-10, -3, 18), (10, 3, 20))  # 손잡이 받침
j.box("Black", (-10, -1.2, 20), (-8, 1.2, 25))
j.box("Black", (8, -1.2, 20), (10, 1.2, 25))
j.box("Black", (-10, -1.2, 25), (10, 1.2, 27))
for x, y, h in ((-17, 10, 70), (17, 10, 55), (17, -10, 40)):
    j.cylinder_z("Black", (x, y, 18), 2.2, 3)
    j.box("Black", (x - 0.6, y - 0.6, 21), (x + 0.6, y + 0.6, 21 + h))
for x in (9, 14):
    j.box("Light", (x - 1.5, -15.8, 10), (x + 1.5, -15, 13))
j.box("Light", (-17.8, 8.2, 21 + 70 - 3), (-16.2, 11.8, 21 + 70))  # 긴 안테나 끝 불빛
j.write(HERE)

# ---- 최루탄: 원통 몸통, 위 뚜껑 · 신관 손잡이, 노란 띠 둘
t = Mesh("SM_TearGasCanister")
t.cylinder_z("Body", (0, 0, -6), 3.2, 11, sides=10)
t.cylinder_z("Black", (0, 0, 5), 2.6, 1.6, sides=10)
t.box("Black", (-0.8, -0.8, 6.6), (0.8, 0.8, 8))
t.box("Black", (0.8, -0.6, 6.6), (3.6, 0.6, 7.4))  # 안전 손잡이
for z in (-3.5, 1.5):
    t.cylinder_z("Band", (0, 0, z), 3.3, 1.2, sides=10)
t.write(HERE)

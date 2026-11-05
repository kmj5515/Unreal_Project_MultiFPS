"""폭탄(폭파 장약) 메시(OBJ)를 만든다. 실행: py -3 make_bomb_mesh.py → 같은 폴더에 SM_DemolitionCharge.obj.
단위 cm, 밑면 가운데가 원점, 앞(+X)에 화면 · 키패드. 재질 슬롯은 usemtl 첫 등장 순서(../obj_mesh.py).

  슬롯 0 Case    받침 상자(올리브)
  슬롯 1 Charge  장약 덩어리 둘(흰 반죽)
  슬롯 2 Black   끈 · 키패드 · 손잡이 · 전선 대부분
  슬롯 3 Screen  타이머 화면
  슬롯 4 Wire    빨간 전선
  슬롯 5 Light   빨간 표시등(설치 후 깜박이는 불빛 위치: 위 18cm 근처)
"""
import os, sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
from obj_mesh import Mesh  # noqa: E402

HERE = os.path.dirname(os.path.abspath(__file__))

m = Mesh("SM_DemolitionCharge")
# 받침: 낮은 상자 + 밑 테두리
m.box("Case", (-16, -11, 1), (16, 11, 7))
m.box("Case", (-16.5, -11.5, 0), (16.5, 11.5, 1.5))

# 장약 둘: 받침 위 좌우로 나란히
for y0, y1 in ((-10, -0.6), (0.6, 10)):
    m.box("Charge", (-10, y0, 7), (12, y1, 13))

# 장약을 묶는 끈 둘
for x in (-6, 7):
    m.box("Black", (x - 1.2, -10.4, 6.8), (x + 1.2, 10.4, 13.4))

# 앞면 기폭 장치: 화면 + 키패드 3x3
m.box("Black", (12, -9, 7), (16, 9, 12))
m.box("Screen", (16, -7.5, 9.2), (16.4, -0.5, 11.4))
for i in range(3):
    for j in range(3):
        y = 1.5 + j * 2.2
        z = 7.6 + i * 1.3
        m.box("Black", (16, y, z), (16.6, y + 1.6, z + 0.9))

# 위 손잡이(들고 다니는 끈 고리)
m.box("Black", (-3, -1, 13.4), (3, 1, 14))
m.box("Black", (-3, -0.8, 14), (-2, 0.8, 17))
m.box("Black", (2, -0.8, 14), (3, 0.8, 17))
m.box("Black", (-3, -0.8, 17), (3, 0.8, 18))

# 전선: 기폭 장치에서 장약 위로 넘어가는 굵은 선(빨강 · 검정)
for y, mat in ((-4, "Wire"), (4, "Black")):
    m.box(mat, (11, y - 0.4, 12), (12.6, y + 0.4, 13.8))
    m.box(mat, (4, y - 0.4, 13), (11, y + 0.4, 13.8))
    m.cylinder_z(mat, (4, y, 12.9), 0.9, 1.6, sides=6)  # 장약에 꽂힌 뇌관

# 표시등: 화면 위 · 손잡이 위
m.box("Light", (16, -9, 11.8), (16.5, -8, 12.6))
m.box("Light", (-0.6, -0.6, 18), (0.6, 0.6, 18.6))

m.write(HERE)

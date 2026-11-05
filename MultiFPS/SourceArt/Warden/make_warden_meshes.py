"""워든 장비 메시(OBJ)를 상자들로 만든다. 실행: py -3 make_warden_meshes.py → 같은 폴더에 OBJ 5개.
단위 cm, 재질 슬롯은 usemtl 첫 등장 순서(../obj_mesh.py).

  SM_BarricadePanel   이동식 방탄 바리게이트 한 칸: 두께 20 · 폭 75 · 높이 200, 가운데가 원점(벽 칸 상자에 맞춰 늘어남)
                      슬롯 0 강판 · 슬롯 1 틀과 보강대 · 슬롯 2 관측창
  SM_MedKit           구급상자: 30 × 12 × 22, 밑면 가운데가 원점. 슬롯 0 몸통 · 슬롯 1 십자 · 슬롯 2 손잡이
  SM_Defibrillator    제세동기: 본체 + 패들 둘. 슬롯 0 본체 · 슬롯 1 화면 · 슬롯 2 패들(usemtl 첫 등장 순)
  SM_WireCanister     철조망 투척 통: 지름 7 · 길이 14 원통(8각), 가운데가 원점. 슬롯 0 통 · 슬롯 1 띠
  SM_BarricadeKit     손에 든 접힌 바리게이트: 강판 세 겹 12 × 37 × 34 + 위 손잡이, 밑면 가운데가 원점, 앞(+X)에 관측창
                      슬롯 0 강판 · 슬롯 1 틀 · 슬롯 2 관측창 · 슬롯 3 띠와 손잡이
"""
import os, sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
from obj_mesh import Mesh  # noqa: E402

HERE = os.path.dirname(os.path.abspath(__file__))


# ---- 바리게이트 한 칸: 앞면(+X)에 강판, 둘레 틀, 가로 보강대 둘, 위쪽 관측창, 뒤에 받침다리
p = Mesh("SM_BarricadePanel")
T, W, H = 20.0, 75.0, 200.0
hw, hh = W / 2, H / 2
p.box("Plate", (2, -hw + 3, -hh + 3), (7, hw - 3, hh - 3))
frame = 4.0
p.box("Frame", (-1, -hw, -hh), (8, -hw + frame, hh))
p.box("Frame", (-1, hw - frame, -hh), (8, hw, hh))
p.box("Frame", (-1, -hw, hh - frame), (8, hw, hh))
p.box("Frame", (-1, -hw, -hh), (8, hw, -hh + frame))
for z in (-35.0, 25.0):
    p.box("Frame", (7, -hw + frame, z - 2.5), (9, hw - frame, z + 2.5))
p.box("Frame", (-1, -1.5, -hh), (2, 1.5, hh))  # 뒤 세로 보강대
p.box("Window", (6.5, -14, 55), (8.5, 14, 63))  # 관측창(어두운 유리)
p.box("Frame", (6, -16, 53), (9, 16, 55))
p.box("Frame", (6, -16, 63), (9, 16, 65))
for y in (-hw + 6, hw - 10):  # 받침다리: 뒤로 비스듬히 대신 낮은 발판
    p.box("Frame", (-T / 2, y, -hh), (2, y + 4, -hh + 6))
p.write(HERE)

# ---- 구급상자
m = Mesh("SM_MedKit")
m.box("Body", (-15, -6, 0), (15, 6, 22))
m.box("Body", (-15.5, -6.5, 10.5), (15.5, 6.5, 11.5))  # 뚜껑 이음매 띠
m.box("Cross", (-2.5, 6.0, 5), (2.5, 6.6, 18))
m.box("Cross", (-7.0, 6.0, 9), (7.0, 6.6, 14))
m.box("Cross", (-2.5, -6.6, 5), (2.5, -6.0, 18))
m.box("Cross", (-7.0, -6.6, 9), (7.0, -6.0, 14))
m.box("Handle", (-6, -1.5, 22), (-4.5, 1.5, 26))
m.box("Handle", (4.5, -1.5, 22), (6, 1.5, 26))
m.box("Handle", (-6, -1.5, 26), (6, 1.5, 27.5))
m.write(HERE)

# ---- 제세동기: 손에 드는 본체와 앞으로 내민 패들 둘
d = Mesh("SM_Defibrillator")
d.box("Body", (-12, -9, 0), (12, 9, 16))
d.box("Screen", (-6, 9.0, 8), (6, 9.5, 14))
d.box("Body", (-3, -2, 16), (3, 2, 19))
for y in (-14.0, 14.0):
    d.box("Paddle", (6, y - 4, 2), (16, y + 4, 4))  # 패들 판
    d.box("Paddle", (8, y - 1.5, 4), (12, y + 1.5, 11))  # 손잡이
d.write(HERE)

# ---- 철조망 투척 통
c = Mesh("SM_WireCanister")
c.cylinder_x("Can", (0, 0, 0), 3.5, 14)
c.cylinder_x("Band", (-4, 0, 0), 3.7, 1.5)
c.cylinder_x("Band", (4, 0, 0), 3.7, 1.5)
c.box("Band", (-1.5, -0.8, 3.4), (1.5, 0.8, 5.0))  # 안전핀 고리
c.write(HERE)

# ---- 손에 든 바리게이트: 칸(SM_BarricadePanel)과 같은 강판 · 관측창을 세 겹 접어 띠로 묶은 꾸러미. 펼치기 전 모습이라 칸과 같은 색 순서
k = Mesh("SM_BarricadeKit")
for x0 in (-5.0, -1.5, 2.0):
    k.box("Plate", (x0, -17, 2), (x0 + 3, 17, 32))
k.box("Frame", (-6, -18.5, 0), (6, 18.5, 2))  # 밑 받침
k.box("Frame", (-5.5, -18.5, 32), (5.5, 18.5, 34))  # 위 덮개
for y in (-18.5, 17.0):  # 접힌 쪽 경첩 기둥
    k.box("Frame", (-5.5, y, 2), (5.5, y + 1.5, 32))
k.box("Frame", (5, -9, 22), (5.6, 9, 29))  # 관측창 틀
k.box("Window", (5.6, -7, 23.5), (6.0, 7, 27.5))
for y in (-11.5, 9.0):  # 묶음 띠
    k.box("Strap", (-5.6, y, 1.5), (5.6, y + 2.5, 32.5))
for y in (-7.5, 6.0):  # 손잡이 기둥과 손잡이
    k.box("Strap", (-1.5, y, 34), (1.5, y + 1.5, 39))
k.box("Strap", (-1.8, -7.5, 39), (1.8, 7.5, 41.5))
k.write(HERE)

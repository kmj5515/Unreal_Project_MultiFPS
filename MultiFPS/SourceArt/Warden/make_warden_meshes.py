"""워든 장비 메시(OBJ)를 상자들로 만든다. 실행: py -3 make_warden_meshes.py → 같은 폴더에 OBJ 4개.
UE 가져오기는 OBJ를 Z-up 그대로 읽으므로(Y만 뒤집음) 파일에는 (x, -y, z)로 쓴다. 단위 cm, 재질 슬롯은 usemtl 순서.

  SM_BarricadePanel   이동식 방탄 바리게이트 한 칸: 두께 20 · 폭 75 · 높이 200, 가운데가 원점(벽 칸 상자에 맞춰 늘어남)
                      슬롯 0 강판 · 슬롯 1 틀과 보강대 · 슬롯 2 관측창
  SM_MedKit           구급상자: 30 × 12 × 22, 밑면 가운데가 원점. 슬롯 0 몸통 · 슬롯 1 십자 · 슬롯 2 손잡이
  SM_Defibrillator    제세동기: 본체 + 패들 둘. 슬롯 0 본체 · 슬롯 1 화면 · 슬롯 2 패들(usemtl 첫 등장 순)
  SM_WireCanister     철조망 투척 통: 지름 7 · 길이 14 원통(8각), 가운데가 원점. 슬롯 0 통 · 슬롯 1 띠
"""
import math, os

HERE = os.path.dirname(os.path.abspath(__file__))


class Mesh:
    def __init__(self, name):
        self.name = name
        self.parts = {}  # 재질 -> [(꼭짓점 4개, 법선)]
        self.order = []

    def quad(self, mat, pts, n):
        if mat not in self.parts:
            self.parts[mat] = []
            self.order.append(mat)
        self.parts[mat].append((pts, n))

    def box(self, mat, lo, hi):
        """축 정렬 상자: lo, hi = (x, y, z)."""
        x0, y0, z0 = lo
        x1, y1, z1 = hi
        self.quad(mat, [(x1, y0, z0), (x1, y1, z0), (x1, y1, z1), (x1, y0, z1)], (1, 0, 0))
        self.quad(mat, [(x0, y1, z0), (x0, y0, z0), (x0, y0, z1), (x0, y1, z1)], (-1, 0, 0))
        self.quad(mat, [(x1, y1, z0), (x0, y1, z0), (x0, y1, z1), (x1, y1, z1)], (0, 1, 0))
        self.quad(mat, [(x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1)], (0, -1, 0))
        self.quad(mat, [(x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)], (0, 0, 1))
        self.quad(mat, [(x0, y1, z0), (x1, y1, z0), (x1, y0, z0), (x0, y0, z0)], (0, 0, -1))

    def cylinder_x(self, mat, center, radius, length, sides=8):
        """X축 원통(옆면 + 양 끝 마개)."""
        cx, cy, cz = center
        ring = [(math.cos(2 * math.pi * i / sides) * radius, math.sin(2 * math.pi * i / sides) * radius) for i in range(sides)]
        x0, x1 = cx - length / 2, cx + length / 2
        for i in range(sides):
            a, b = ring[i], ring[(i + 1) % sides]
            mid = ((a[0] + b[0]) / 2, (a[1] + b[1]) / 2)
            l = math.hypot(*mid) or 1
            self.quad(mat, [(x0, cy + a[0], cz + a[1]), (x0, cy + b[0], cz + b[1]), (x1, cy + b[0], cz + b[1]), (x1, cy + a[0], cz + a[1])],
                      (0, mid[0] / l, mid[1] / l))
        # 마개는 부채꼴 대신 사각형 띠로(가운데 점 둘씩)
        for x, nx in ((x0, -1), (x1, 1)):
            for i in range(0, sides, 2):
                p = [ring[(i + k) % sides] for k in range(3)]
                pts = [(x, cy, cz)] + [(x, cy + q[0], cz + q[1]) for q in p]
                if nx < 0:
                    pts = list(reversed(pts))
                self.quad(mat, pts, (nx, 0, 0))

    def write(self):
        lines = ["# %s (make_warden_meshes.py)" % self.name, "o " + self.name, "s off"]
        verts, uvs, normals, faces = [], [], [], []
        for mat in self.order:
            faces.append("usemtl %s_%s" % (self.name, mat))
            for pts, n in self.parts[mat]:
                start = len(verts) + 1
                # 면 법선의 주축을 버린 평면 투영 UV(1 = 100cm). UV가 없으면 UE OBJ 가져오기가 ensure를 낸다
                axis = max(range(3), key=lambda i: abs(n[i]))
                keep = [i for i in range(3) if i != axis]
                # (x, y, z) → 파일 (x, -y, z): Y를 뒤집으면 감는 방향도 뒤집힌다
                for p in reversed(pts):
                    verts.append("v %.3f %.3f %.3f" % (p[0], -p[1], p[2]))
                    uvs.append("vt %.4f %.4f" % (p[keep[0]] / 100.0, p[keep[1]] / 100.0))
                normals.append("vn %.4f %.4f %.4f" % (n[0], -n[1], n[2]))
                faces.append("f " + " ".join("%d/%d/%d" % (start + k, start + k, len(normals)) for k in range(len(pts))))
        path = os.path.join(HERE, self.name + ".obj")
        open(path, "w").write("\n".join(lines + verts + uvs + normals + faces) + "\n")
        print("ok", self.name, len(verts), "verts")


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
p.write()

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
m.write()

# ---- 제세동기: 손에 드는 본체와 앞으로 내민 패들 둘
d = Mesh("SM_Defibrillator")
d.box("Body", (-12, -9, 0), (12, 9, 16))
d.box("Screen", (-6, 9.0, 8), (6, 9.5, 14))
d.box("Body", (-3, -2, 16), (3, 2, 19))
for y in (-14.0, 14.0):
    d.box("Paddle", (6, y - 4, 2), (16, y + 4, 4))  # 패들 판
    d.box("Paddle", (8, y - 1.5, 4), (12, y + 1.5, 11))  # 손잡이
d.write()

# ---- 철조망 투척 통
c = Mesh("SM_WireCanister")
c.cylinder_x("Can", (0, 0, 0), 3.5, 14)
c.cylinder_x("Band", (-4, 0, 0), 3.7, 1.5)
c.cylinder_x("Band", (4, 0, 0), 3.7, 1.5)
c.box("Band", (-1.5, -0.8, 3.4), (1.5, 0.8, 5.0))  # 안전핀 고리
c.write()

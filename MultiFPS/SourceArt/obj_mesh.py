"""OBJ 메시를 상자 · 원통으로 조립하는 도구. 각 요원의 make_*_meshes.py가 쓴다.
UE 가져오기는 OBJ를 Z-up 그대로 읽으므로(Y만 뒤집음) 파일에는 (x, -y, z)로 쓴다. 단위 cm, 재질 슬롯은 usemtl 첫 등장 순서.
"""
import math, os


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

    def cylinder_z(self, mat, center, radius, height, sides=8):
        """Z축 원통(옆면 + 위아래 마개). center는 밑면 가운데."""
        cx, cy, z0 = center
        z1 = z0 + height
        ring = [(math.cos(2 * math.pi * (i + 0.5) / sides) * radius, math.sin(2 * math.pi * (i + 0.5) / sides) * radius) for i in range(sides)]
        for i in range(sides):
            a, b = ring[i], ring[(i + 1) % sides]
            mid = ((a[0] + b[0]) / 2, (a[1] + b[1]) / 2)
            l = math.hypot(*mid) or 1
            self.quad(mat, [(cx + a[0], cy + a[1], z0), (cx + b[0], cy + b[1], z0), (cx + b[0], cy + b[1], z1), (cx + a[0], cy + a[1], z1)],
                      (mid[0] / l, mid[1] / l, 0))
        for z, nz in ((z0, -1), (z1, 1)):
            for i in range(0, sides, 2):
                p = [ring[(i + k) % sides] for k in range(3)]
                pts = [(cx, cy, z)] + [(cx + q[0], cy + q[1], z) for q in p]
                if nz < 0:
                    pts = list(reversed(pts))
                self.quad(mat, pts, (0, 0, nz))

    def write(self, folder):
        lines = ["# %s (obj_mesh.py)" % self.name, "o " + self.name, "s off"]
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
        path = os.path.join(folder, self.name + ".obj")
        open(path, "w").write("\n".join(lines + verts + uvs + normals + faces) + "\n")
        print("ok", self.name, len(verts), "verts")

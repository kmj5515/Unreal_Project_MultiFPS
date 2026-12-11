"""L_Outpost 맵 밖 배경: 맵을 둥글게 두른 낮은 언덕 → 먼 산 고리(OBJ). 실행: py -3 make_backdrop_mesh.py → SM_OutpostBackdrop.obj.
맵 바깥 벽(8m) 너머로 하늘선만 보이면 되므로 면은 거칠게, 안개가 멀수록 흐리게 만든다. 단위 cm, 원점은 맵 가운데.
재질 슬롯 하나(MI_Outpost_FarGround). 가져오기 · 배치는 dress_details.py.
"""
import math, os, random, sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))), "MultiFPS", "SourceArt"))
from obj_mesh import Mesh  # noqa: E402

HERE = os.path.dirname(os.path.abspath(__file__))
SEGMENTS = 96
# 반지름(cm)과 그 고리의 기본 높이 · 들쭉날쭉한 정도. 안쪽 두 고리는 바닥(0)보다 살짝 낮은 평지로 맵 벽(가장 가까운 곳 60m)과
# 언덕 사이를 메운다(비면 높은 곳에서 볼 때 행성 아래쪽 어두운 색이 보였음)
RINGS = [(5500, -10, 0), (12000, -10, 0), (16000, 150, 150), (26000, 600, 500), (40000, 1500, 1200), (60000, 4000, 3000), (90000, 7000, 5000)]
rng = random.Random(5)
phases = [(rng.uniform(0, 2 * math.pi), k) for k in (2, 3, 5, 7, 11)]


def height(ring, angle):
    _, base, rough = RINGS[ring]
    wave = sum(math.sin(k * angle + p) / k ** 0.6 for p, k in phases) / 2.2
    return base + rough * (0.5 + 0.5 * wave) + rng.uniform(-0.15, 0.15) * rough


grid = [[None] * SEGMENTS for _ in RINGS]
for i, (radius, _, _) in enumerate(RINGS):
    for j in range(SEGMENTS):
        a = 2 * math.pi * j / SEGMENTS
        grid[i][j] = (math.cos(a) * radius, math.sin(a) * radius, height(i, a))

m = Mesh("SM_OutpostBackdrop")
for i in range(len(RINGS) - 1):
    for j in range(SEGMENTS):
        k = (j + 1) % SEGMENTS
        p0, p1, p2, p3 = grid[i][j], grid[i + 1][j], grid[i + 1][k], grid[i][k]
        # 위를 향한 면 법선(obj_mesh 감는 방향: 위에서 보아 시계방향)
        ux, uy, uz = (p1[c] - p0[c] for c in range(3))
        vx, vy, vz = (p3[c] - p0[c] for c in range(3))
        n = (uy * vz - uz * vy, uz * vx - ux * vz, ux * vy - uy * vx)
        if n[2] < 0:
            n = tuple(-c for c in n)
        length = math.sqrt(sum(c * c for c in n))
        m.quad("Ground", [p0, p1, p2, p3], tuple(c / length for c in n))
m.write(HERE)

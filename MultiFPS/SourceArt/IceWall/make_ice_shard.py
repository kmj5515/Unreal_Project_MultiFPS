"""얼음 결정 조각 메시(OBJ) 생성: 원점이 밑동, +Z로 100cm, 밑동 반지름 약 15cm인 불규칙 육각기둥이 끝에서 뾰족해진다.
면마다 법선을 따로 둬 각진 면이 빛을 따로 받는다. 실행: py -3 make_ice_shard.py → SM_IceShard.obj (UE에서 /Game/Blueprints/Abilities로 가져옴)
UE 가져오기는 OBJ를 Z-up 그대로 읽으므로(Y만 뒤집음) 파일에는 (x, z, 높이)로 쓴다. 계산은 (x, 높이, z)."""
import math, os, random

random.seed(7)
SIDES = 6
rings = [  # (높이, 반지름 배율)
    (0.0, 1.0),
    (55.0, 0.92),
    (78.0, 0.62),
]
TIP = (2.5, 100.0, -1.5)
BASE_R = 15.0

# 각 꼭짓점 각도 · 반지름을 조금씩 흔들어 결정처럼
angles = [i * 2 * math.pi / SIDES + random.uniform(-0.18, 0.18) for i in range(SIDES)]
radii = [random.uniform(0.8, 1.15) for _ in range(SIDES)]
verts_rings = []
for h, s in rings:
    ring = []
    for a, r in zip(angles, radii):
        rr = BASE_R * s * r
        ring.append((math.cos(a) * rr, h, math.sin(a) * rr))
    verts_rings.append(ring)

faces = []  # 꼭짓점 좌표 목록(반시계)
for k in range(len(verts_rings) - 1):
    lo, hi = verts_rings[k], verts_rings[k + 1]
    for i in range(SIDES):
        j = (i + 1) % SIDES
        faces.append([lo[i], hi[i], hi[j], lo[j]])
top = verts_rings[-1]
for i in range(SIDES):
    j = (i + 1) % SIDES
    faces.append([top[i], TIP, top[j]])
faces.append([verts_rings[0][i] for i in reversed(range(SIDES))])  # 밑면


def sub(a, b): return (a[0] - b[0], a[1] - b[1], a[2] - b[2])
def cross(a, b): return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])
def norm(v):
    l = math.sqrt(sum(c * c for c in v)) or 1.0
    return tuple(c / l for c in v)


lines = ["# SM_IceShard", "o SM_IceShard", "s off"]
vi = 1
vn = 1
body = []
for f in faces:
    n = norm(cross(sub(f[1], f[0]), sub(f[2], f[0])))
    # 바깥을 향하게: 중심축에서 면 중심으로
    c = tuple(sum(p[i] for p in f) / len(f) for i in range(3))
    outward = (c[0], 0.0 if abs(c[1]) > 1e-3 and len(f) != SIDES else c[1] - 50.0, c[2])
    if sum(n[i] * outward[i] for i in range(3)) < 0:
        f = list(reversed(f))
        n = tuple(-x for x in n)
    # 축을 맞바꾸면 좌우가 뒤집혀 감는 방향도 뒤집힌다
    for p in reversed(f):
        lines.append("v %.4f %.4f %.4f" % (p[0], p[2], p[1]))
    lines.append("vn %.5f %.5f %.5f" % (n[0], n[2], n[1]))
    # 결정은 위쪽 면에 같은 UV 하나를 쓴다(재질이 월드 좌표로 칠함)
    body.append("f " + " ".join("%d//%d" % (vi + k, vn) for k in range(len(f))))
    vi += len(f)
    vn += 1
lines += body
out = os.path.join(os.path.dirname(os.path.abspath(__file__)), "SM_IceShard.obj")
open(out, "w").write("\n".join(lines) + "\n")
print("ok", len(faces), "faces ->", out)

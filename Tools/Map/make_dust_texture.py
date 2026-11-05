"""흙먼지 재질(place_dust.py)이 쓰는 이음매 없는 구름 노이즈 Decals/T_DustNoise.png(256×256 회색)를 만든다. 사용: py -3 make_dust_texture.py
여러 주기의 값 노이즈를 겹친 것(fBm). 격자가 이미지 크기로 나누어떨어져 가장자리가 이어진다.
"""
import math
import os
import random

from PIL import Image

SIZE = 256
OCTAVES = [(4, 1.0), (8, 0.5), (16, 0.25), (32, 0.125)]
HERE = os.path.dirname(os.path.abspath(__file__))
rng = random.Random(21)


def smooth(t):
    return t * t * (3 - 2 * t)


def value_noise(cells):
    grid = [[rng.random() for _ in range(cells)] for _ in range(cells)]
    out = []
    for y in range(SIZE):
        fy = y * cells / SIZE
        y0, ty = int(fy), smooth(fy - int(fy))
        row = []
        for x in range(SIZE):
            fx = x * cells / SIZE
            x0, tx = int(fx), smooth(fx - int(fx))
            x1, y1 = (x0 + 1) % cells, (y0 + 1) % cells
            top = grid[y0][x0] + (grid[y0][x1] - grid[y0][x0]) * tx
            bottom = grid[y1][x0] + (grid[y1][x1] - grid[y1][x0]) * tx
            row.append(top + (bottom - top) * ty)
        out.append(row)
    return out


layers = [(value_noise(cells), weight) for cells, weight in OCTAVES]
total = sum(weight for _, weight in OCTAVES)
values = [[sum(layer[y][x] * weight for layer, weight in layers) / total for x in range(SIZE)] for y in range(SIZE)]
low = min(min(row) for row in values)
high = max(max(row) for row in values)
image = Image.new("L", (SIZE, SIZE))
image.putdata([int(255 * (v - low) / (high - low)) for row in values for v in row])
os.makedirs(os.path.join(HERE, "Decals"), exist_ok=True)
image.save(os.path.join(HERE, "Decals", "T_DustNoise.png"))
print("ok T_DustNoise.png")

"""건물 벽 · 콘크리트용 이음매 없는 회벽 텍스처를 만든다: Textures/T_Concrete_B.png(색) · _N.png(노멀, DirectX) · _ORM.png.
실행(에디터 밖): py -3 make_wall_textures.py — numpy · Pillow 필요(py -3 -m pip install numpy pillow).
가져오기와 재질 연결은 make_outpost_materials.py가 한다.

모든 무늬는 주기 경계로 만들어 가장자리가 이어진다: 노이즈는 FFT(스펙트럼에서 만들면 그대로 주기적), 점 · 금은 좌표를 SIZE로 나눈 나머지에 찍는다.
색은 거의 무채색(약간 따뜻한 회색)으로 두고 표면별 색은 재질 인스턴스의 Tint로 입힌다. 벽에 V축이 월드 Z라 세로 줄무늬 = 위아래로 흐른 얼룩.
"""
import os

import numpy as np
from PIL import Image

SIZE = 2048
HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "Textures")
rng = np.random.default_rng(7)

FREQ = np.fft.fftfreq(SIZE) * SIZE
FX = FREQ[None, :]
FY = FREQ[:, None]


def spectral(beta, low=1.0, high=None, stretch_y=1.0):
    """1/f^beta 노이즈(평균 0, 표준편차 1). low · high는 주기 수(이미지 한 장에 몇 번), stretch_y > 1이면 세로로 길쭉한 무늬."""
    f = np.sqrt(FX ** 2 + (FY * stretch_y) ** 2)
    amp = np.where(f >= low, 1.0 / np.maximum(f, 1.0) ** beta, 0.0)
    if high:
        amp *= np.exp(-(f / high) ** 2)
    phase = rng.standard_normal((SIZE, SIZE)) + 1j * rng.standard_normal((SIZE, SIZE))
    n = np.real(np.fft.ifft2(phase * amp))
    return (n - n.mean()) / n.std()


def blur(image, sigma):
    """주기 경계 가우스 흐림(FFT)."""
    kernel = np.exp(-2.0 * (np.pi * sigma) ** 2 * ((FX / SIZE) ** 2 + (FY / SIZE) ** 2))
    return np.real(np.fft.ifft2(np.fft.fft2(image) * kernel))


def pits(count, sigma, depth_range):
    """작은 기공: 임의 위치에 깊이를 찍고 흐려 둥근 패임으로."""
    impulses = np.zeros((SIZE, SIZE))
    ys = rng.integers(0, SIZE, count)
    xs = rng.integers(0, SIZE, count)
    np.add.at(impulses, (ys, xs), rng.uniform(*depth_range, count))
    shaped = blur(impulses, sigma)
    return shaped / max(shaped.max(), 1e-6)


def cracks(count):
    """가는 금: 방향이 조금씩 꺾이는 걸음으로 그은 선, 가끔 갈라짐. 0~1."""
    canvas = np.zeros((SIZE, SIZE))
    walkers = []
    for _ in range(count):
        walkers.append((rng.uniform(0, SIZE), rng.uniform(0, SIZE), rng.uniform(0, 2 * np.pi), int(rng.integers(120, 520)), rng.uniform(0.5, 1.0)))
    while walkers:
        x, y, angle, steps, strength = walkers.pop()
        for step in range(steps):
            angle += rng.normal(0.0, 0.07)
            x += np.cos(angle) * 1.2
            y += np.sin(angle) * 1.2
            # 끝으로 갈수록 가늘게
            fade = 1.0 - step / steps
            canvas[int(y) % SIZE, int(x) % SIZE] = max(canvas[int(y) % SIZE, int(x) % SIZE], strength * (0.35 + 0.65 * fade))
            if steps > 80 and rng.random() < 0.004:
                walkers.append((x, y, angle + rng.choice([-1.0, 1.0]) * rng.uniform(0.5, 1.1), int(steps * 0.35), strength * 0.7))
    line = blur(canvas, 0.6)
    return np.clip(line / max(np.percentile(line[line > 0], 99), 1e-6), 0.0, 1.0)


def smoothstep(a, b, x):
    t = np.clip((x - a) / (b - a), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def to_srgb(linear):
    linear = np.clip(linear, 0.0, 1.0)
    return np.where(linear <= 0.0031308, linear * 12.92, 1.055 * linear ** (1 / 2.4) - 0.055)


def save(name, rgb):
    os.makedirs(OUT, exist_ok=True)
    Image.fromarray((np.clip(rgb, 0.0, 1.0) * 255.0 + 0.5).astype(np.uint8), "RGB").save(os.path.join(OUT, name))


def main():
    # 이미지 한 장 = 벽 3m(재질 Tiling). 주기 2 → 1.5m 굽이, 주기 600 → 5mm 입자
    trowel = spectral(2.2, low=2)
    mid = spectral(1.5, low=6, high=300)
    grain = spectral(0.4, low=200)
    stains = spectral(1.9, low=2)
    streaks = spectral(1.6, low=2, stretch_y=7.0)
    patch_field = spectral(2.4, low=3)
    small_pits = pits(9000, 0.9, (0.4, 1.0))
    big_pits = pits(700, 2.2, (0.5, 1.0))
    # 금은 눈에 띄는 무늬라 적게(많으면 반복이 드러남)
    crack = cracks(6)

    # 덧바른 자리: 가장자리가 살짝 솟은 매끈한 얼룩
    patch = smoothstep(1.05, 1.25, patch_field)
    patch_edge = np.clip(blur(patch, 3.0) - blur(patch, 9.0), 0.0, 1.0) * 4.0

    # 높이(픽셀 단위). 큰 굽이는 기울기가 작아 높이를 크게 줘도 노멀은 은은하다
    height = trowel * 9.0 + mid * 1.6 + grain * 0.35 + patch * 1.2 + patch_edge * 0.8 - small_pits * 1.4 - big_pits * 2.2 - crack * 0.9
    patch_smooth = blur(height, 2.0)
    height = height * (1.0 - patch * 0.6) + patch_smooth * patch * 0.6

    gx = (np.roll(height, -1, axis=1) - np.roll(height, 1, axis=1)) * 0.5
    gy = (np.roll(height, -1, axis=0) - np.roll(height, 1, axis=0)) * 0.5
    normal = np.dstack([-gx, -gy, np.ones_like(height)])
    normal /= np.linalg.norm(normal, axis=2, keepdims=True)
    save("T_Concrete_N.png", normal * 0.5 + 0.5)

    cavity = np.clip((height - blur(height, 6.0)) * 0.35, -1.0, 0.3)
    ao = np.clip(1.0 + cavity - small_pits * 0.25 - big_pits * 0.35 - crack * 0.18, 0.35, 1.0)
    roughness = np.clip(0.86 + grain * 0.04 + stains * 0.02 - patch * 0.1 + crack * 0.08, 0.55, 1.0)
    save("T_Concrete_ORM.png", np.dstack([ao, roughness, np.zeros_like(ao)]))

    # 선형 밝기 평균 약 0.21(sRGB 0.5): 회벽 Tint(약 1.3배)를 곱해 예전 흙벽 밝기쯤. 0.3이면 해 든 벽이 하얗게 떴음
    tone = 0.21 * (1.0 + stains * 0.07 + streaks * 0.05 + mid * 0.025 + grain * 0.05 + patch * 0.06)
    tone *= (1.0 - crack * 0.1) * (1.0 - small_pits * 0.18) * (1.0 - big_pits * 0.28)
    warm = np.array([1.1, 1.0, 0.86])
    # 얼룩은 살짝 누렇게, 덧바른 자리는 살짝 차게
    hue = 1.0 + np.dstack([stains * 0.012 - patch * 0.015, np.zeros_like(tone), -stains * 0.015 + patch * 0.02])
    save("T_Concrete_B.png", to_srgb(tone[:, :, None] * warm * hue))

    print("mean linear %.3f, normal z mean %.3f, roughness %.2f~%.2f" % (tone.mean(), normal[:, :, 2].mean(), roughness.min(), roughness.max()))


if __name__ == "__main__":
    main()

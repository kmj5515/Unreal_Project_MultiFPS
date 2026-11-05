"""표면별 발소리를 기본 발소리(Wav/FootstepBase, export_footsteps.py)에서 만든다. 표준 라이브러리만 쓴다. 사용: py -3 make_footsteps.py
기본 발소리 하나마다 표면별 하나씩: Wav/S_Footstep_<표면>_<L|R>_<번호>.wav. 가져오기 · 연결은 build_footsteps.py(에디터).
콘크리트 · 회벽은 기본 발소리를 그대로 쓰므로 만들지 않는다.
"""
import glob
import os
import random
import struct
import wave

import make_sounds as ms

HERE = os.path.dirname(os.path.abspath(__file__))
BASE = os.path.join(HERE, "Wav", "FootstepBase")
random.seed(11)


def read(path):
    with wave.open(path, "rb") as f:
        assert f.getnchannels() == 1 and f.getsampwidth() == 2, path
        rate = f.getframerate()
        frames = f.readframes(f.getnframes())
    return rate, [v / 32768.0 for v in struct.unpack("<%dh" % (len(frames) // 2), frames)]


def pad(signal, seconds):
    return signal + ms.silence(seconds)


def loudness(signal):
    """빠른 포락선(발 디딤의 세기 변화)."""
    return [abs(v) for v in ms.lowpass([abs(x) for x in signal], 60)]


def wood(step):
    # 속 빈 판자: 낮은 공명 두 개가 디딤을 따라 울리고 높은 쪽은 줄인다
    body = ms.lowpass(pad(step, 0.15), 3000)
    boom = ms.bandpass(body, random.uniform(150, 190), 5)
    knock = ms.bandpass(body, random.uniform(380, 460), 7)
    return ms.mix(ms.mix([v * 0.7 for v in body], boom, gain=2.2), knock, gain=1.4)


def metal(step):
    # 철판: 디딤의 세기로 비정수배 부분음을 울린다
    body = ms.highpass(pad(step, 0.35), 250)
    shift = random.uniform(0.94, 1.06)
    ring = ms.metal(len(body) / ms.RATE, [(520 * shift, 1.0), (1330 * shift, 0.6), (2210 * shift, 0.35), (3470 * shift, 0.2)], 0.22)
    hit = loudness(step)
    peak = max(hit) or 1.0
    onset = next((i for i, v in enumerate(hit) if v > peak * 0.3), 0)
    return ms.mix(body, ring[: len(body) - onset], at=onset / ms.RATE, gain=0.35 * peak)


def sandbag(step):
    # 모래 든 천: 둔하게 눌리고 모래가 사락거린다
    body = ms.lowpass(ms.lowpass(pad(step, 0.1), 900), 1400)
    hit = loudness(body)
    peak = max(hit) or 1.0
    grit = ms.bandpass(ms.noise(len(body) / ms.RATE), 2800, 1.2)
    grit = [g * h / peak for g, h in zip(grit, hit)]
    return ms.mix([v * 1.3 for v in body], grit, gain=0.25 * peak)


def dirt(step):
    # 흙 · 자갈: 둔한 디딤 위에 작은 돌 부딪는 소리가 흩어진다
    body = ms.lowpass(pad(step, 0.12), 1600)
    hit = loudness(step)
    peak = max(hit) or 1.0
    onset = next((i for i, v in enumerate(hit) if v > peak * 0.3), 0) / ms.RATE
    out = list(body)
    for _ in range(random.randint(14, 24)):
        at = onset + random.uniform(0, 0.09) ** 1.5 * 3
        ms.mix(out, ms.click(random.uniform(0.004, 0.01), random.uniform(2500, 6000)), at=at, gain=random.uniform(0.05, 0.18) * peak)
    return out


SURFACES = {"Wood": wood, "Metal": metal, "Sandbag": sandbag, "Dirt": dirt}

if __name__ == "__main__":
    bases = sorted(glob.glob(os.path.join(BASE, "S_Footstep_*.wav")))
    assert bases, "export_footsteps.py를 먼저 돌린다"
    for path in bases:
        rate, step = read(path)
        ms.RATE = rate
        suffix = os.path.basename(path)[len("S_Footstep_"):-4]
        peak = max(abs(v) for v in step)
        for surface, make in SURFACES.items():
            # 기본 발소리와 같은 최대 음량
            ms.write("S_Footstep_%s_%s" % (surface, suffix), make(step), peak=peak)

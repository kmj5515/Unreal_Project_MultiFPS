"""능력 · 라운드 알림 소리를 합성해 WAV(44.1kHz 16비트 모노)로 쓴다. 표준 라이브러리만 쓴다. 사용: py -3 make_sounds.py
가져오기 · BP 연결은 build_sounds.py(에디터). 이름이 Loop로 끝나는 것은 끝과 처음을 겹쳐 이음매 없이 반복된다.
"""
import math
import os
import random
import struct
import wave

RATE = 44100
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "Wav")
random.seed(7)


def silence(seconds):
    return [0.0] * int(seconds * RATE)


def mix(base, other, at=0.0, gain=1.0):
    """base의 at초 자리에 other를 더한다. 길이가 모자라면 늘린다."""
    start = int(at * RATE)
    end = start + len(other)
    if end > len(base):
        base.extend([0.0] * (end - len(base)))
    for i, v in enumerate(other):
        base[start + i] += v * gain
    return base


def env(n, attack, release, curve=4.0):
    """빠르게 올라가고 지수로 줄어드는 봉투. attack · release는 초."""
    a = max(1, int(attack * RATE))
    out = []
    for i in range(n):
        if i < a:
            out.append(i / a)
        else:
            t = (i - a) / RATE
            out.append(math.exp(-curve * t / max(release, 1e-4)))
    return out


def bell(n, peak=0.5):
    """가운데가 볼록한 봉투(peak는 0~1 위치)."""
    p = max(1, int(n * peak))
    return [math.sin(0.5 * math.pi * i / p) if i < p else math.cos(0.5 * math.pi * (i - p) / max(1, n - p)) for i in range(n)]


def tone(freq, seconds, wave_shape="sine", phase=0.0):
    """freq는 숫자 또는 시간(초) → Hz 함수."""
    n = int(seconds * RATE)
    out = []
    ph = phase
    for i in range(n):
        f = freq(i / RATE) if callable(freq) else freq
        ph += 2 * math.pi * f / RATE
        if wave_shape == "sine":
            out.append(math.sin(ph))
        elif wave_shape == "square":
            out.append(1.0 if math.sin(ph) >= 0 else -1.0)
        elif wave_shape == "saw":
            out.append(((ph / (2 * math.pi)) % 1.0) * 2 - 1)
        elif wave_shape == "tri":
            x = (ph / (2 * math.pi)) % 1.0
            out.append(4 * abs(x - 0.5) - 1)
    return out


def noise(seconds):
    return [random.uniform(-1, 1) for _ in range(int(seconds * RATE))]


def apply(signal, envelope):
    return [s * e for s, e in zip(signal, envelope)]


def lowpass(signal, cutoff):
    """한 극 저역 통과. cutoff는 Hz 또는 시간 함수."""
    out, y = [], 0.0
    for i, x in enumerate(signal):
        c = cutoff(i / RATE) if callable(cutoff) else cutoff
        a = 1 - math.exp(-2 * math.pi * c / RATE)
        y += a * (x - y)
        out.append(y)
    return out


def highpass(signal, cutoff):
    low = lowpass(signal, cutoff)
    return [x - l for x, l in zip(signal, low)]


def bandpass(signal, center, q=2.0):
    """2차 대역 통과(RBJ). center는 Hz 또는 시간 함수."""
    out = []
    x1 = x2 = y1 = y2 = 0.0
    for i, x in enumerate(signal):
        f = center(i / RATE) if callable(center) else center
        w = 2 * math.pi * min(f, RATE * 0.45) / RATE
        alpha = math.sin(w) / (2 * q)
        b0, b2 = alpha, -alpha
        a0, a1, a2 = 1 + alpha, -2 * math.cos(w), 1 - alpha
        y = (b0 * x + b2 * x2 - a1 * y1 - a2 * y2) / a0
        x2, x1, y2, y1 = x1, x, y1, y
        out.append(y)
    return out


def metal(seconds, partials, decay):
    """금속 울림: 비정수배 부분음이 각자 줄어든다."""
    out = silence(seconds)
    for k, (f, g) in enumerate(partials):
        mix(out, apply(tone(f, seconds), env(len(out), 0.001, decay * (1 - 0.12 * k))), gain=g)
    return out


def thump(freq, seconds, drop=0.5):
    """낮은 쿵: 주파수가 내려가는 사인."""
    return apply(tone(lambda t: freq * (1 + drop * math.exp(-t * 30)), seconds), env(int(seconds * RATE), 0.002, seconds * 0.5))


def click(seconds=0.012, center=3500):
    return apply(bandpass(noise(seconds), center, 1.5), env(int(seconds * RATE), 0.0005, seconds * 0.4))


def normalize(signal, peak=0.89):
    m = max(1e-9, max(abs(x) for x in signal))
    return [x * peak / m for x in signal]


def fade(signal, seconds=0.01):
    n = min(len(signal) // 2, int(seconds * RATE))
    for i in range(n):
        signal[-1 - i] *= i / n
    return signal


def make_loop(signal, overlap=0.25):
    """끝 overlap초를 처음에 겹쳐 반복 이음매를 없앤다."""
    n = int(overlap * RATE)
    body = signal[:-n]
    tail = signal[-n:]
    for i in range(n):
        w = i / n
        body[i] = body[i] * w + tail[i] * (1 - w)
    return body


def write(name, signal, peak=0.89, loop=False):
    signal = normalize(signal, peak)
    if not loop:
        signal = fade(signal)
    os.makedirs(OUT, exist_ok=True)
    with wave.open(os.path.join(OUT, name + ".wav"), "wb") as f:
        f.setnchannels(1)
        f.setsampwidth(2)
        f.setframerate(RATE)
        f.writeframes(b"".join(struct.pack("<h", int(max(-1, min(1, x)) * 32767)) for x in signal))
    print("ok", name, "%.2fs" % (len(signal) / RATE))


def note(name):
    """'A4' 같은 음 이름 → Hz."""
    names = {"C": -9, "D": -7, "E": -5, "F": -4, "G": -2, "A": 0, "B": 2}
    semis = names[name[0]] + (1 if "#" in name else 0) + 12 * (int(name[-1]) - 4)
    return 440.0 * 2 ** (semis / 12)


def chime(freq, seconds):
    """종소리: 기음 + 비정수배 부분음."""
    return metal(seconds, [(freq, 1.0), (freq * 2.0, 0.35), (freq * 2.76, 0.2), (freq * 5.4, 0.08)], seconds * 0.6)


# ── 장비 공용 ─────────────────────────────────────────────

def gear_deploy():
    """장비를 바닥에 놓고 잠금: 금속 딸깍 둘 + 둔탁한 쿵."""
    s = silence(0.45)
    mix(s, metal(0.2, [(1250, 1), (2710, 0.6), (4150, 0.3)], 0.05), 0.0, 0.5)
    mix(s, thump(95, 0.25), 0.02, 0.9)
    mix(s, click(0.015, 4200), 0.16, 0.6)
    mix(s, metal(0.15, [(1900, 1), (3300, 0.5)], 0.03), 0.17, 0.35)
    return s


def grenade_throw():
    """핀 뽑는 쇳소리 + 던지는 바람."""
    s = silence(0.55)
    mix(s, metal(0.12, [(3100, 1), (5200, 0.5)], 0.03), 0.0, 0.4)
    mix(s, click(0.01, 6000), 0.06, 0.5)
    whoosh = apply(bandpass(noise(0.35), lambda t: 500 + 2400 * math.sin(math.pi * t / 0.35), 1.2), bell(int(0.35 * RATE), 0.4))
    mix(s, whoosh, 0.18, 1.0)
    return s


# ── 워든 ─────────────────────────────────────────────────

def barricade_rise():
    """유압으로 강판이 솟고 끝에 철컥."""
    n = 0.75
    hiss = apply(lowpass(noise(n), lambda t: 300 + 2500 * t / n), bell(int(n * RATE), 0.7))
    hum = apply(tone(lambda t: 55 + 50 * t / n, n, "saw"), bell(int(n * RATE), 0.8))
    s = silence(1.0)
    mix(s, hiss, 0.0, 0.6)
    mix(s, lowpass(hum, 400), 0.0, 0.5)
    mix(s, metal(0.4, [(420, 1), (960, 0.7), (1730, 0.4), (2600, 0.2)], 0.12), 0.55, 0.9)
    mix(s, thump(70, 0.3), 0.55, 0.8)
    return s


def barricade_break():
    """강판이 찢어지며 쾅 + 파편 튐."""
    s = silence(1.0)
    mix(s, apply(lowpass(noise(0.4), 3000), env(int(0.4 * RATE), 0.001, 0.12)), 0.0, 0.9)
    mix(s, metal(0.8, [(310, 1), (743, 0.8), (1290, 0.6), (2110, 0.4), (3350, 0.25)], 0.3), 0.0, 0.8)
    mix(s, thump(60, 0.35), 0.0, 0.9)
    for _ in range(9):
        mix(s, metal(0.08, [(random.uniform(1800, 5200), 1)], 0.02), random.uniform(0.08, 0.7), random.uniform(0.15, 0.35))
    return s


def razor_wire_deploy():
    """통이 터지며 철조망이 튀어나옴: 퉁 + 용수철 + 쇠사슬 달그락."""
    s = silence(0.9)
    mix(s, thump(110, 0.2), 0.0, 0.8)
    mix(s, apply(bandpass(noise(0.08), 2000, 1.0), env(int(0.08 * RATE), 0.001, 0.03)), 0.0, 0.6)
    spring = apply(tone(lambda t: 700 * math.exp(-t * 3) + 180 + 60 * math.sin(2 * math.pi * 23 * t), 0.5, "tri"), env(int(0.5 * RATE), 0.002, 0.25))
    mix(s, spring, 0.03, 0.45)
    for k in range(14):
        mix(s, metal(0.05, [(random.uniform(2500, 6000), 1), (random.uniform(4000, 8000), 0.4)], 0.015), 0.05 + k * 0.045 + random.uniform(0, 0.02), 0.4 * (1 - k / 16))
    return s


def medkit_use():
    """벨크로 뜯는 소리 + 주사기 칙."""
    s = silence(0.8)
    rip_len = 0.28
    rip = highpass(noise(rip_len), 1500)
    gate = [1.0 if random.random() < 0.35 else 0.15 for _ in range(int(rip_len * RATE) // 60 + 1)]
    rip = [x * gate[i // 60] for i, x in enumerate(rip)]
    mix(s, apply(rip, bell(len(rip), 0.2)), 0.0, 0.7)
    mix(s, click(0.012, 2500), 0.42, 0.6)
    mix(s, apply(highpass(noise(0.3), 4000), env(int(0.3 * RATE), 0.01, 0.15)), 0.44, 0.45)
    return s


def defib_charge():
    """충전하며 높아지는 윙: 1.5초 시전."""
    n = 1.5
    whine = tone(lambda t: 500 + 2800 * (t / n) ** 1.6, n)
    whine2 = tone(lambda t: 1000 + 5600 * (t / n) ** 1.6, n)
    up = [min(1, (i / RATE) / n * 1.2) ** 1.5 for i in range(int(n * RATE))]
    s = silence(n)
    mix(s, apply(whine, up), 0, 0.6)
    mix(s, apply(whine2, up), 0, 0.15)
    mix(s, apply(lowpass(noise(n), 3000), [0.15 * u for u in up]), 0, 1.0)
    return s


def defib_shock():
    """쿵 하는 전기 충격: 낮은 쿵 + 지직."""
    s = silence(0.7)
    mix(s, thump(55, 0.4, 1.2), 0.0, 1.0)
    zap = apply(bandpass(noise(0.18), 2200, 0.8), env(int(0.18 * RATE), 0.001, 0.06))
    mix(s, zap, 0.0, 0.8)
    buzz = apply(lowpass(tone(120, 0.2, "square"), 2500), env(int(0.2 * RATE), 0.001, 0.08))
    mix(s, buzz, 0.0, 0.35)
    return s


def heal_loop():
    """회복 받는 중(반복): 부드럽게 오르내리는 맑은 화음 + 옅은 숨결. 귀에 거슬리지 않게 낮은 음량."""
    n = 2.0
    s = silence(n)
    swell = [0.55 + 0.45 * math.sin(2 * math.pi * i / RATE / 1.0 - math.pi / 2) for i in range(int(n * RATE))]
    for f, g in ((note("E5"), 0.5), (note("B5"), 0.3), (note("E6"), 0.15)):
        voice = tone(lambda t, base=f: base * (1 + 0.004 * math.sin(2 * math.pi * 5 * t)), n)
        mix(s, apply(voice, swell), 0, g)
    mix(s, apply(highpass(noise(n), 6000), [0.25 * w for w in swell]), 0, 0.3)
    return make_loop(s)


# ── 폭탄 ─────────────────────────────────────────────────

def bomb_plant_loop():
    """설치 중(반복): 장약을 내려놓고 키패드를 두드리는 소리 — 높낮이 다른 짧은 삑 + 버튼 딸깍."""
    n = 2.25
    s = silence(n)
    keys = (1760, 1480, 1975, 1320, 1660, 2090)
    for k in range(9):
        at = 0.05 + k * 0.24 + random.uniform(-0.02, 0.02)
        if at > n - 0.15:
            break
        mix(s, click(0.008, 3800), at, 0.5)
        beep = apply(tone(keys[k % len(keys)], 0.07, "square"), env(int(0.07 * RATE), 0.002, 0.05, 2.0))
        mix(s, lowpass(beep, 5000), at + 0.01, 0.35)
    # 테이프 · 천 부스럭이 바탕에 깔린다
    rustle = bandpass(noise(n), 2400, 0.8)
    mix(s, apply(rustle, [0.15 + 0.1 * math.sin(2 * math.pi * i / RATE * 1.3) for i in range(len(rustle))]), 0, 0.5)
    return make_loop(s)


def bomb_defuse_loop():
    """해체 중(반복): 공구로 선을 다루는 금속 긁힘 · 딸깍 + 낮게 우는 전자음."""
    n = 2.25
    s = silence(n)
    mix(s, lowpass(tone(lambda t: 140 + 8 * math.sin(2 * math.pi * 0.9 * t), n, "saw"), 600), 0, 0.12)
    for k in range(7):
        at = 0.1 + k * 0.3 + random.uniform(-0.04, 0.04)
        if at > n - 0.2:
            break
        scrape = apply(bandpass(noise(0.12), random.uniform(3000, 4500), 3.0), bell(int(0.12 * RATE), 0.3))
        mix(s, scrape, at, 0.6)
        mix(s, metal(0.06, [(random.uniform(2500, 4200), 1), (random.uniform(5000, 6500), 0.4)], 0.015), at + 0.1, 0.45)
    return make_loop(s)


# ── 볼트 ─────────────────────────────────────────────────

def gas_pad_launch():
    """압축 가스가 뿜으며 튕겨 올림."""
    n = 0.5
    burst = apply(lowpass(noise(n), lambda t: 7000 * math.exp(-t * 6) + 600), env(int(n * RATE), 0.002, 0.18))
    s = silence(0.6)
    mix(s, burst, 0, 1.0)
    mix(s, thump(80, 0.25), 0, 0.7)
    mix(s, metal(0.15, [(820, 1), (1530, 0.5)], 0.04), 0, 0.25)
    return s


def flashbang_bang():
    """날카로운 쾅 + 귀울림."""
    s = silence(1.6)
    mix(s, apply(noise(0.25), env(int(0.25 * RATE), 0.0005, 0.05)), 0.0, 1.0)
    mix(s, apply(lowpass(noise(0.6), 1500), env(int(0.6 * RATE), 0.001, 0.2)), 0.0, 0.8)
    mix(s, thump(70, 0.5, 1.0), 0.0, 0.9)
    ring = apply(tone(3800, 1.5), [0.0 if i < 0.05 * RATE else math.exp(-((i / RATE) - 0.05) * 1.6) for i in range(int(1.5 * RATE))])
    mix(s, ring, 0.0, 0.12)
    return s


def breach_dash():
    """짧은 돌진 바람 + 장비 덜컥."""
    n = 0.45
    s = silence(0.55)
    mix(s, apply(bandpass(noise(n), lambda t: 350 + 1900 * math.sin(math.pi * t / n), 1.0), bell(int(n * RATE), 0.35)), 0, 1.0)
    mix(s, click(0.015, 1800), 0.0, 0.5)
    mix(s, metal(0.08, [(2300, 1)], 0.02), 0.03, 0.25)
    return s


def adrenaline():
    """주사 딸깍 + 칙 + 심장 두 번."""
    s = silence(1.0)
    mix(s, click(0.01, 3000), 0.0, 0.7)
    mix(s, apply(highpass(noise(0.22), 3500), env(int(0.22 * RATE), 0.005, 0.1)), 0.01, 0.5)
    for at in (0.38, 0.58):
        mix(s, thump(48, 0.18, 0.8), at, 1.0)
    return s


# ── 아틀라스 ─────────────────────────────────────────────

def smoke_stealth():
    """천이 스치는 부드러운 숨: 연막 속으로 숨어듦."""
    n = 0.7
    s = silence(0.8)
    mix(s, apply(lowpass(noise(n), lambda t: 500 + 1200 * math.sin(math.pi * t / n)), bell(int(n * RATE), 0.3)), 0, 1.0)
    mix(s, apply(highpass(noise(n), 5000), bell(int(n * RATE), 0.3)), 0, 0.15)
    return s


def tear_gas_pop():
    """통이 퐁 터지며 가스가 뿜어짐."""
    s = silence(0.9)
    mix(s, thump(140, 0.15, 0.6), 0.0, 0.9)
    mix(s, apply(bandpass(noise(0.06), 1200, 1.0), env(int(0.06 * RATE), 0.0005, 0.02)), 0.0, 0.7)
    mix(s, apply(highpass(noise(0.8), 2500), env(int(0.8 * RATE), 0.02, 0.4)), 0.03, 0.6)
    return s


def smoke_burst():
    """연막통이 굴러 떨어져 크게 뿜음."""
    s = silence(1.5)
    mix(s, thump(90, 0.2), 0.0, 0.7)
    mix(s, metal(0.12, [(1600, 1), (2900, 0.4)], 0.03), 0.0, 0.3)
    burst = apply(lowpass(noise(1.4), lambda t: 6000 * math.exp(-t * 1.5) + 900), env(int(1.4 * RATE), 0.04, 0.6, 3.0))
    mix(s, burst, 0.05, 1.0)
    return s


def smoke_drop_fall():
    """하늘에서 연막통이 떨어짐: 0.6초 동안 내려가는 휘파람 + 커지는 바람, 끝에 땅에 닿는 둔탁한 쿵(이 순간 S_Smoke_Burst가 이어진다)."""
    lead = 0.6
    s = silence(lead + 0.35)
    n = int(lead * RATE)
    rise = [(i / n) ** 2 for i in range(n)]
    whistle = tone(lambda t: 1900 - 1100 * (t / lead), lead)
    whistle = apply(whistle, [0.35 * r for r in rise])
    mix(s, whistle, 0.0, 0.5)
    air = bandpass(noise(lead), lambda t: 700 + 1600 * (t / lead), 1.2)
    mix(s, apply(air, rise), 0.0, 1.0)
    mix(s, thump(70, 0.3, 0.8), lead - 0.01, 1.0)
    mix(s, click(0.02, 900), lead - 0.01, 0.5)
    return fade(s, 0.05)


def death_body_fall():
    """병사가 쓰러짐: 무릎이 먼저 닿는 쿵, 몸과 장비가 부딪히는 묵직한 털썩 + 총 · 탄창 덜그럭, 흙 스침."""
    s = silence(1.3)
    mix(s, thump(95, 0.22, 0.4), 0.05, 0.6)
    mix(s, apply(lowpass(noise(0.12), 900), env(int(0.12 * RATE), 0.003, 0.05)), 0.05, 0.5)
    mix(s, thump(60, 0.45, 0.6), 0.32, 1.0)
    mix(s, apply(lowpass(noise(0.35), 1400), env(int(0.35 * RATE), 0.004, 0.12)), 0.32, 0.8)
    for at, f in ((0.36, 2300), (0.41, 3100), (0.47, 1800), (0.56, 2600)):
        mix(s, metal(0.09, [(f, 1), (f * 1.7, 0.4)], 0.025), at, 0.18)
    grit = apply(bandpass(noise(0.5), 3000, 0.8), env(int(0.5 * RATE), 0.05, 0.2))
    mix(s, grit, 0.4, 0.15)
    return fade(s, 0.05)


def tear_gas_loop():
    """가스가 새어 나오는 쉬익(반복)."""
    n = 2.25
    hiss = highpass(noise(n), 2200)
    wobble = [0.75 + 0.25 * math.sin(2 * math.pi * 1.5 * i / RATE + math.sin(2 * math.pi * 0.37 * i / RATE)) for i in range(len(hiss))]
    return make_loop(apply(hiss, wobble))


def jammer_loop():
    """전파 방해기 잡음: 웅 + 지직이는 무선 잡음(반복)."""
    n = 2.25
    s = silence(n)
    mix(s, tone(50, n), 0, 0.35)
    mix(s, tone(100, n), 0, 0.15)
    buzz = lowpass(tone(220, n, "square"), 1800)
    trem = [0.5 + 0.5 * math.sin(2 * math.pi * 7 * i / RATE) for i in range(len(buzz))]
    mix(s, apply(buzz, trem), 0, 0.12)
    static = bandpass(noise(n), 1600, 0.7)
    crackle = []
    level = 0.3
    for i in range(len(static)):
        if i % 441 == 0:
            level = random.choice((0.15, 0.3, 0.3, 0.6, 1.0))
        crackle.append(static[i] * level)
    mix(s, crackle, 0, 0.5)
    return make_loop(s)


# ── 맵 환경음 ─────────────────────────────────────────────

def wind_loop():
    """사막 바람(반복): 낮게 깔린 바람 + 천천히 오가는 돌풍 + 가끔 높은 휘파람. 길어야 반복이 덜 들린다."""
    n = 9.0
    gust = lambda t: 0.55 + 0.3 * math.sin(2 * math.pi * t / 4.5) + 0.15 * math.sin(2 * math.pi * t / 1.7 + 1.0)
    base = lowpass(noise(n), lambda t: 300 + 500 * gust(t))
    s = apply(base, [gust(i / RATE) for i in range(len(base))])
    whistle = bandpass(noise(n), lambda t: 900 + 400 * math.sin(2 * math.pi * t / 3.0), 8.0)
    swell = [max(0.0, math.sin(2 * math.pi * i / RATE / 4.5 - 0.6)) ** 3 for i in range(len(whistle))]
    mix(s, apply(whistle, swell), 0, 0.5)
    return make_loop(s, overlap=1.0)


# ── 라운드 알림 ───────────────────────────────────────────

def announce_buy():
    s = silence(1.0)
    mix(s, chime(note("E5"), 0.8), 0.0, 0.8)
    mix(s, chime(note("B5"), 0.8), 0.14, 0.7)
    return s


def announce_match_point():
    s = silence(1.4)
    for k in range(3):
        mix(s, chime(note("A5"), 0.25), k * 0.13, 0.5)
    for f in ("A4", "C#5", "E5"):
        mix(s, chime(note(f), 1.0), 0.42, 0.45)
    return s


def announce_round_start():
    """짧은 금관 같은 화음."""
    n = 0.9
    s = silence(1.0)
    for f in ("C4", "G4", "C5", "E5"):
        voice = lowpass(tone(note(f), n, "saw"), lambda t: 900 + 2600 * math.exp(-t * 4))
        mix(s, apply(voice, env(int(n * RATE), 0.03, 0.45, 3.0)), 0, 0.3)
    return s


def announce_round_won():
    s = silence(1.4)
    for k, f in enumerate(("C5", "E5", "G5", "C6")):
        mix(s, chime(note(f), 0.9), k * 0.09, 0.6)
    return s


def announce_round_lost():
    s = silence(1.4)
    for k, f in enumerate(("A4", "F4", "D4")):
        voice = apply(tone(note(f), 0.9, "tri"), env(int(0.9 * RATE), 0.02, 0.4))
        mix(s, lowpass(voice, 1800), k * 0.16, 0.6)
    return s


def announce_bomb_planted():
    s = silence(1.3)
    for k in range(4):
        f = 880 if k % 2 == 0 else 660
        beep = apply(lowpass(tone(f, 0.22, "square"), 3500), env(int(0.22 * RATE), 0.005, 0.18, 2.0))
        mix(s, beep, k * 0.27, 0.5)
    return s


def announce_bomb_defused():
    s = silence(1.2)
    for k, f in enumerate((1320, 990, 660)):
        beep = apply(tone(f, 0.15, "tri"), env(int(0.15 * RATE), 0.004, 0.1, 2.0))
        mix(s, beep, k * 0.13, 0.6)
    mix(s, chime(note("G5"), 0.7), 0.42, 0.6)
    return s


def announce_victory():
    n = 2.6
    s = silence(n)
    for f in ("C4", "E4", "G4", "C5", "E5"):
        voice = lowpass(tone(note(f), n, "saw"), 2200)
        mix(s, apply(voice, bell(int(n * RATE), 0.25)), 0, 0.22)
    mix(s, chime(note("C6"), 1.6), 0.1, 0.4)
    return s


def announce_defeat():
    n = 2.6
    s = silence(n)
    for f in ("A3", "C4", "E4"):
        voice = lowpass(tone(lambda t, base=note(f): base * (1 - 0.03 * t / n), n, "saw"), 1200)
        mix(s, apply(voice, bell(int(n * RATE), 0.2)), 0, 0.3)
    return s


def flash_tinnitus():
    """섬광 맞은 본인 귀울림(2D): 높은 순음 둘이 맞물려 떨리고, 그 둘레 가는 잡음 띠가 함께 천천히 잦아든다.
    끝은 UWDFlashEffectComponent가 실명 시간에 맞춰 줄이므로 길게 둔다."""
    n = 4.0
    count = int(n * RATE)
    fade_out = [math.exp(-0.55 * i / RATE) for i in range(count)]
    s = silence(n)
    mix(s, apply(tone(4150, n), fade_out), 0, 0.6)
    # 4150과 4157이 초당 7번 맞물려 떤다
    mix(s, apply(tone(4157, n), fade_out), 0, 0.35)
    mix(s, apply(tone(lambda t: 2900 - 120 * t / n, n), fade_out), 0, 0.12)
    mix(s, apply(bandpass(noise(n), 4150, 12.0), fade_out), 0, 0.5)
    return s


def bomb_explosion():
    """폭탄 폭발의 낮은 울림 · 파편(3D, 녹음된 로켓 폭발음 위에 겹침): 아래로 꺼지는 쾅 · 건물에 되울리는 메아리 ·
    길게 깔리는 땅울림 · 한동안 후두둑 떨어지는 파편 · 큰 덩이 몇 개가 쿵."""
    n = 6.0
    s = silence(n)
    mix(s, normalize(thump(42, 2.5, 1.5), 1.0), 0, 1.0)
    blast = apply(lowpass(noise(1.5), lambda t: 4000 * math.exp(-t * 4) + 150), env(int(1.5 * RATE), 0.002, 0.6))
    mix(s, normalize(blast, 1.0), 0, 0.6)
    rumble = apply(lowpass(lowpass(noise(n), 90), 90), env(int(n * RATE), 0.03, 5.0, 3.0))
    mix(s, normalize(rumble, 1.0), 0, 0.7)
    # 주변 건물에서 되돌아오는 낮은 쾅
    echo = normalize(lowpass(thump(42, 1.5, 1.0), 300), 1.0)
    mix(s, echo, 0.35, 0.3)
    mix(s, echo, 0.8, 0.15)
    for _ in range(90):
        at = 0.35 + 3.0 * random.random() ** 2
        length = random.uniform(0.006, 0.03)
        mix(s, normalize(click(length, random.uniform(1200, 5000)), 1.0), at, random.uniform(0.05, 0.25) * math.exp(-(at - 0.35) * 0.6))
    for _ in range(12):
        at = random.uniform(0.5, 2.5)
        chunk = apply(lowpass(noise(0.08), 500), env(int(0.08 * RATE), 0.002, 0.04))
        mix(s, normalize(chunk, 1.0), at, random.uniform(0.15, 0.3))
    return s


# 저격총 노리쇠. 시각은 Tools/Weapons/set_sniper_bolt.py의 단계(CYCLE 0.9초 기준)에 맞춘다:
# 열기 = 들기 0.108초 → 당기기 0.162초, 닫기 = 밀기 0.144초 → 내리기 0.108초

def bolt_clack(gain=1.0, pitch=1.0):
    """노리쇠 금속 부딪힘: 짧은 고음 울림 + 딸깍."""
    s = metal(0.09, [(1450 * pitch, 1.0), (2630 * pitch, 0.7), (4100 * pitch, 0.45), (6200 * pitch, 0.2)], 0.025)
    mix(s, click(0.01, 5000 * pitch), 0.0, 1.2)
    return [x * gain for x in s]


def bolt_slide(seconds, rising=True):
    """노리쇠가 몸통 안을 미끄러지는 금속 긁힘(대역이 움직임 따라 오르내림)."""
    n = int(seconds * RATE)
    lo, hi = (1800, 3200) if rising else (3000, 2000)
    scrape = bandpass(noise(seconds), lambda t: lo + (hi - lo) * t / seconds, 3.0)
    return apply(scrape, bell(n, 0.35))


def sniper_bolt_open():
    s = silence(0.4)
    mix(s, bolt_clack(0.7, 0.9), 0.0)
    mix(s, bolt_slide(0.16, True), 0.108, 0.5)
    mix(s, bolt_clack(1.0, 1.0), 0.27)
    return s


def sniper_bolt_close():
    s = silence(0.4)
    mix(s, bolt_slide(0.14, False), 0.0, 0.5)
    # 탄을 약실로 밀어 넣는 둔탁한 소리
    mix(s, thump(180, 0.06, 0.3), 0.13, 0.5)
    mix(s, bolt_clack(0.8, 1.1), 0.144)
    mix(s, bolt_clack(1.0, 0.8), 0.252)
    return s


# ── 맞힘 확인(본인만, 2D) ─────────────────────────────────
# 연사 중 수십 번 들리므로 짧고 낮게. 몸통 < 머리 < 처치 순으로 또렷하게.


def hit_body():
    """몸통: 둔탁하고 짧은 툭."""
    out = apply(lowpass(noise(0.05), 1800), env(int(0.05 * RATE), 0.001, 0.02))
    return mix(out, thump(170, 0.06, 0.8), gain=0.9)


def hit_head():
    """머리: 헬멧을 때린 듯 맑은 팅 + 짧은 딸깍."""
    out = metal(0.16, [(2350, 1.0), (3720, 0.45), (5100, 0.2)], 0.06)
    return mix(out, click(0.01, 5000), gain=0.6)


def hit_kill():
    """처치: 낮게 쿵 + 두 음이 내려앉는 확인음."""
    out = thump(120, 0.25, 0.6)
    mix(out, apply(tone(note("E5"), 0.09), env(int(0.09 * RATE), 0.002, 0.05)), at=0.0, gain=0.35)
    mix(out, apply(tone(note("A4"), 0.2), env(int(0.2 * RATE), 0.002, 0.1)), at=0.07, gain=0.4)
    return out


def hit_head_kill():
    """머리 처치: 처치음 위에 맑은 팅을 얹는다."""
    return mix(hit_kill(), metal(0.3, [(2350, 1.0), (3720, 0.5), (5100, 0.25)], 0.12), gain=0.5)


# ── 메뉴(2D) ─────────────────────────────────────────────

def ui_press():
    """버튼 누름: 짧고 단단한 딸깍 + 아주 작은 톡."""
    s = click(0.01, 2600)
    mix(s, apply(tone(1150, 0.035), env(int(0.035 * RATE), 0.0005, 0.012)), 0.0, 0.5)
    return s


def ui_hover():
    """가리킴: 거슬리지 않는 가벼운 틱."""
    return apply(tone(2100, 0.03), env(int(0.03 * RATE), 0.0008, 0.008))


def ui_confirm():
    """되돌릴 수 없는 확정: 장비 잠금 철컥 뒤 낮게 울리는 두 음(아래→위)."""
    s = silence(0.9)
    mix(s, click(0.014, 1800), 0.0, 1.0)
    mix(s, thump(180, 0.12, 0.4), 0.0, 0.7)
    mix(s, metal(0.08, [(2400, 1), (3900, 0.4)], 0.02), 0.045, 0.35)
    mix(s, chime(note("D5"), 0.55), 0.08, 0.35)
    mix(s, chime(note("A5"), 0.7), 0.2, 0.4)
    return fade(s, 0.08)


# ── 손놀림 · 무기 ─────────────────────────────────────────

def rustle(seconds, center=1500, q=0.7):
    """옷 · 끈 스침: 대역 통과한 잡음을 볼록하게, 결이 거칠게."""
    n = int(seconds * RATE)
    grain = [0.6 + 0.4 * random.random() for _ in range(n // 200 + 1)]
    shaped = [grain[i // 200] for i in range(n)]
    return apply(apply(bandpass(noise(seconds), center, q), bell(n, 0.35)), shaped)


def weapon_dry_fire():
    """빈 탄창 격발: 공이가 헛치는 마른 딸깍."""
    s = click(0.008, 3200)
    mix(s, metal(0.05, [(1800, 1.0), (4200, 0.4)], 0.015), 0.0, 0.6)
    return fade(s, 0.01)


def shell_drop():
    """탄피가 바닥에 닿는 짧은 팅."""
    s = metal(0.22, [(4200, 1.0), (6900, 0.5), (9800, 0.25)], 0.05)
    mix(s, click(0.005, 6000), 0.0, 0.5)
    return fade(s, 0.03)


def aim_in():
    """조준: 개머리를 어깨에 붙이는 옷 스침 + 멜빵 고리 톡."""
    s = rustle(0.22, 1400)
    mix(s, metal(0.05, [(2900, 1.0), (4700, 0.3)], 0.012), 0.13, 0.25)
    return fade(s, 0.03)


def weapon_pickup():
    """무기 줍기: 손에 쥐는 스침 + 금속 딸깍 둘."""
    s = rustle(0.3, 1700)
    mix(s, click(0.012, 2400), 0.08, 0.9)
    mix(s, metal(0.09, [(2100, 1.0), (3500, 0.4)], 0.03), 0.2, 0.6)
    return fade(s, 0.03)


def weapon_drop():
    """총이 땅에 떨어짐: 둔탁한 쿵 + 금속 덜그럭 셋 + 흙 스침."""
    s = silence(0.6)
    mix(s, thump(140, 0.15, 0.5), 0.0, 0.8)
    for at, f, g in ((0.0, 1900, 0.7), (0.09, 2600, 0.45), (0.17, 2200, 0.3)):
        mix(s, metal(0.12, [(f, 1.0), (f * 1.63, 0.5), (f * 2.4, 0.2)], 0.035), at, g)
    mix(s, apply(lowpass(noise(0.25), 2500), env(int(0.25 * RATE), 0.003, 0.08)), 0.0, 0.35)
    return fade(s, 0.05)


def gear_draw():
    """장비 꺼내기: 파우치 찍찍이 뜯는 소리 + 꺼내 쥐는 딸깍."""
    n = int(0.18 * RATE)
    rip = bandpass(noise(0.18), 2600, 0.6)
    teeth = [0.3 + 0.7 * (random.random() > 0.5) for _ in range(n // 90 + 1)]
    rip = apply(apply(rip, [teeth[i // 90] for i in range(n)]), env(n, 0.01, 0.1, 2.0))
    s = silence(0.35)
    mix(s, rip, 0.0, 1.0)
    mix(s, click(0.01, 2000), 0.22, 0.8)
    return fade(s, 0.04)


# ── 폭탄 ─────────────────────────────────────────────────

def bomb_plant_done():
    """설치 완료: 무거운 잠금 철컥 + 삑 두 번(작동 시작)."""
    s = silence(0.75)
    mix(s, thump(110, 0.2, 0.5), 0.0, 0.8)
    mix(s, click(0.015, 1500), 0.0, 1.0)
    mix(s, metal(0.12, [(900, 1.0), (1600, 0.5)], 0.04), 0.01, 0.5)
    beep = apply(lowpass(tone(1800, 0.08, "square"), 4000), env(int(0.08 * RATE), 0.002, 0.06, 1.0))
    mix(s, beep, 0.28, 0.35)
    mix(s, beep, 0.45, 0.35)
    return fade(s, 0.05)


def bomb_pickup():
    """폭탄 줍기: 멜빵 스침 + 장약 케이스 딸깍."""
    s = rustle(0.32, 1200)
    mix(s, metal(0.12, [(2600, 1.0), (4100, 0.4)], 0.04), 0.15, 0.6)
    mix(s, thump(160, 0.08, 0.3), 0.14, 0.5)
    return fade(s, 0.04)


def bomb_drop():
    """폭탄이 땅에 떨어짐: 묵직한 털썩 + 케이스 덜그럭."""
    s = silence(0.7)
    mix(s, thump(80, 0.3, 0.5), 0.0, 1.0)
    mix(s, apply(lowpass(noise(0.2), 1200), env(int(0.2 * RATE), 0.003, 0.07)), 0.0, 0.6)
    mix(s, metal(0.15, [(1300, 1.0), (2300, 0.5)], 0.05), 0.02, 0.35)
    mix(s, metal(0.1, [(1700, 1.0), (2900, 0.4)], 0.03), 0.13, 0.2)
    return fade(s, 0.05)


# ── 능력 상태 ─────────────────────────────────────────────

def razor_wire_step():
    """철조망에 걸림: 철사가 긁히고 가시가 짤랑대는 소리."""
    s = silence(0.5)
    scrape = apply(bandpass(noise(0.4), lambda t: 3200 + 900 * math.sin(2 * math.pi * t * 6), 3.0), bell(int(0.4 * RATE), 0.3))
    mix(s, scrape, 0.0, 0.7)
    for _ in range(9):
        f = random.uniform(2500, 6000)
        mix(s, metal(0.08, [(f, 1.0), (f * 1.47, 0.4)], 0.02), random.uniform(0.0, 0.35), random.uniform(0.15, 0.35))
    return fade(s, 0.05)


def smoke_dissipate():
    """연막이 걷힘: 길게 잦아드는 쉬익."""
    n = int(2.0 * RATE)
    hiss = bandpass(noise(2.0), lambda t: 1800 - 600 * t / 2.0, 0.8)
    return fade(apply(hiss, env(n, 0.25, 1.4, 3.0)), 0.3)


def jammer_end():
    """방해기 꺼짐: 내려가는 전자음 + 지직 + 끝의 딸깍."""
    s = silence(1.0)
    sweep = lowpass(tone(lambda t: 900 * math.exp(-t * 2.6) + 90, 0.8, "square"), 2500)
    mix(s, apply(sweep, env(len(sweep), 0.005, 0.6, 2.5)), 0.0, 0.45)
    crackle = [random.uniform(-1, 1) if random.random() < 0.02 else 0.0 for _ in range(int(0.6 * RATE))]
    mix(s, apply(bandpass(crackle, 3000, 1.0), env(int(0.6 * RATE), 0.01, 0.4)), 0.05, 0.6)
    mix(s, click(0.012, 1600), 0.78, 0.8)
    return fade(s, 0.05)


def revive():
    """되살아남: 숨을 크게 들이켬 + 맑은 두 음."""
    s = silence(1.1)
    n = int(0.45 * RATE)
    breath = bandpass(noise(0.45), lambda t: 700 + 900 * t / 0.45, 1.2)
    mix(s, apply(breath, [math.sin(math.pi * min(1.0, i / n)) ** 0.6 * (i / n) for i in range(n)]), 0.0, 0.9)
    mix(s, chime(note("E5"), 0.6), 0.25, 0.3)
    mix(s, chime(note("B5"), 0.7), 0.37, 0.3)
    return fade(s, 0.1)


def heal_end():
    """회복 끝: 부드럽게 맺는 두 음(위→아래)."""
    s = silence(0.8)
    mix(s, chime(note("A5"), 0.5), 0.0, 0.5)
    mix(s, chime(note("E5"), 0.6), 0.1, 0.5)
    return fade(s, 0.1)


# ── 알림(2D) ─────────────────────────────────────────────

def ui_tick():
    """카운트다운 틱: 짧은 나무 · 시계 톡."""
    s = apply(tone(1600, 0.05), env(int(0.05 * RATE), 0.0005, 0.015))
    mix(s, click(0.006, 3500), 0.0, 0.6)
    return s


def ui_buy():
    """구매됨: 탄창 끼우는 딸깍 + 짧게 오르는 두 음."""
    s = silence(0.35)
    mix(s, click(0.01, 2200), 0.0, 0.8)
    mix(s, apply(tone(note("E6"), 0.08), env(int(0.08 * RATE), 0.002, 0.04)), 0.02, 0.45)
    mix(s, apply(tone(note("A6"), 0.14), env(int(0.14 * RATE), 0.002, 0.07)), 0.08, 0.45)
    return fade(s, 0.03)


def ui_buy_fail():
    """안 됨: 낮은 버저 두 번."""
    s = silence(0.32)
    buzz = apply(lowpass(tone(170, 0.1, "square"), 1400), env(int(0.1 * RATE), 0.003, 0.08, 1.0))
    mix(s, buzz, 0.0, 1.0)
    mix(s, buzz, 0.15, 1.0)
    return fade(s, 0.03)


def ui_chat():
    """채팅 도착: 부드러운 두 음 블립."""
    s = silence(0.2)
    mix(s, apply(tone(1320, 0.06), env(int(0.06 * RATE), 0.002, 0.03)), 0.0, 1.0)
    mix(s, apply(tone(1760, 0.09), env(int(0.09 * RATE), 0.002, 0.05)), 0.06, 1.0)
    return fade(s, 0.02)


def ability_ready():
    """능력 충전 완료: 반짝이며 오르는 두 음."""
    s = silence(0.6)
    mix(s, chime(note("C6"), 0.4), 0.0, 0.6)
    mix(s, chime(note("G6"), 0.45), 0.07, 0.6)
    return fade(s, 0.06)


def stinger(notes, seconds, step):
    """짧은 금관 화음: 톱니파를 거르고 음마다 조금씩 늦게 들어온다."""
    s = silence(seconds)
    for k, name in enumerate(notes):
        dur = seconds - k * step
        f = note(name)
        voice = mix(lowpass(tone(f, dur, "saw"), 1800), lowpass(tone(f * 1.003, dur, "saw"), 1800), gain=0.8)
        mix(s, apply(voice, env(len(voice), 0.04, dur * 0.7, 2.5)), k * step, 0.35)
    mix(s, thump(70, 0.4, 0.3), 0.0, 0.6)
    return fade(s, 0.2)


def round_end_win():
    """라운드 이김: 장조로 오르는 짧은 금관."""
    return stinger(["D4", "F#4", "A4", "D5"], 1.6, 0.08)


def round_end_lose():
    """라운드 짐: 단조로 내려앉는 낮은 금관."""
    return stinger(["A3", "F3", "D3"], 1.6, 0.12)


# ── 환경(반복) ────────────────────────────────────────────

def amb_birds_loop():
    """먼 사막 새: 드문드문 짧게 지저귀는 소리(바람 위에 얇게)."""
    n = 20.0
    s = silence(n)
    t = 0.5
    while t < n - 1.5:
        base = random.uniform(2600, 4200)
        for k in range(random.randint(2, 4)):
            chirp = apply(tone(lambda x, b=base: b * (1 + 0.35 * x / 0.07), 0.07), bell(int(0.07 * RATE), 0.3))
            mix(s, chirp, t + k * random.uniform(0.09, 0.14), random.uniform(0.3, 0.6))
        t += random.uniform(1.8, 4.5)
    return make_loop(lowpass(s, 6000), overlap=1.0)


def amb_distant_loop():
    """먼 기지 소음: 낮게 깔린 발전기 웅웅 + 가끔 먼 쇳소리."""
    n = 24.0
    hum = tone(lambda x: 55 + 0.6 * math.sin(2 * math.pi * x / 7.0), n)
    mix(hum, tone(110, n), 0.0, 0.35)
    s = apply(hum, [0.5 + 0.2 * math.sin(2 * math.pi * i / RATE / 11.0) for i in range(len(hum))])
    mix(s, lowpass(noise(n), 160), 0.0, 1.5)
    t = 2.0
    while t < n - 2.0:
        f = random.uniform(500, 900)
        clank = lowpass(metal(0.9, [(f, 1.0), (f * 1.6, 0.5), (f * 2.3, 0.3)], 0.3), 1400)
        mix(s, clank, t, random.uniform(0.15, 0.3))
        t += random.uniform(4.0, 8.0)
    return make_loop(s, overlap=1.5)


SOUNDS = {
    "S_Gear_Deploy": gear_deploy,
    "S_Grenade_Throw": grenade_throw,
    "S_Barricade_Rise": barricade_rise,
    "S_Barricade_Break": barricade_break,
    "S_RazorWire_Deploy": razor_wire_deploy,
    "S_MedKit_Use": medkit_use,
    "S_Defib_Charge": defib_charge,
    "S_Defib_Shock": defib_shock,
    "S_GasPad_Launch": gas_pad_launch,
    "S_Flashbang_Bang": flashbang_bang,
    "S_BreachDash": breach_dash,
    "S_Adrenaline": adrenaline,
    "S_SmokeStealth": smoke_stealth,
    "S_TearGas_Pop": tear_gas_pop,
    "S_Smoke_Burst": smoke_burst,
    "S_TearGas_Loop": tear_gas_loop,
    "S_Jammer_Loop": jammer_loop,
    "S_Amb_Wind_Loop": wind_loop,
    "S_Announce_Buy": announce_buy,
    "S_Announce_MatchPoint": announce_match_point,
    "S_Announce_RoundStart": announce_round_start,
    "S_Announce_RoundWon": announce_round_won,
    "S_Announce_RoundLost": announce_round_lost,
    "S_Announce_BombPlanted": announce_bomb_planted,
    "S_Announce_BombDefused": announce_bomb_defused,
    "S_Announce_Victory": announce_victory,
    "S_Announce_Defeat": announce_defeat,
    # 새 소리는 끝에 더한다: 난수 순서가 바뀌면 앞의 소리들이 다시 만들어질 때 달라진다
    "S_Heal_Loop": heal_loop,
    "S_Bomb_Plant_Loop": bomb_plant_loop,
    "S_Bomb_Defuse_Loop": bomb_defuse_loop,
    "S_Flash_Tinnitus": flash_tinnitus,
    "S_Bomb_Explosion": bomb_explosion,
    "S_Sniper_Bolt_Open": sniper_bolt_open,
    "S_Sniper_Bolt_Close": sniper_bolt_close,
    "S_Hit_Body": hit_body,
    "S_Hit_Head": hit_head,
    "S_Hit_Kill": hit_kill,
    "S_Hit_HeadKill": hit_head_kill,
    "S_SmokeDrop_Fall": smoke_drop_fall,
    "S_Death_BodyFall": death_body_fall,
    "S_UI_Press": ui_press,
    "S_UI_Hover": ui_hover,
    "S_UI_Confirm": ui_confirm,
    "S_Weapon_DryFire": weapon_dry_fire,
    "S_Shell_Drop": shell_drop,
    "S_Aim_In": aim_in,
    "S_Weapon_Pickup": weapon_pickup,
    "S_Weapon_Drop": weapon_drop,
    "S_Gear_Draw": gear_draw,
    "S_Bomb_PlantDone": bomb_plant_done,
    "S_Bomb_Pickup": bomb_pickup,
    "S_Bomb_Drop": bomb_drop,
    "S_RazorWire_Step": razor_wire_step,
    "S_Smoke_Dissipate": smoke_dissipate,
    "S_Jammer_End": jammer_end,
    "S_Revive": revive,
    "S_Heal_End": heal_end,
    "S_UI_Tick": ui_tick,
    "S_UI_Buy": ui_buy,
    "S_UI_BuyFail": ui_buy_fail,
    "S_UI_Chat": ui_chat,
    "S_Ability_Ready": ability_ready,
    "S_Round_End_Win": round_end_win,
    "S_Round_End_Lose": round_end_lose,
    "S_Amb_Birds_Loop": amb_birds_loop,
    "S_Amb_Distant_Loop": amb_distant_loop,
}
# 기본(0.89)보다 작게 쓸 것: 귀를 찌르는 높은 음
PEAKS = {"S_Flash_Tinnitus": 0.4, "S_Hit_Body": 0.3, "S_Hit_Head": 0.4, "S_Hit_Kill": 0.55, "S_Hit_HeadKill": 0.6,
         "S_UI_Press": 0.35, "S_UI_Hover": 0.12, "S_UI_Confirm": 0.6,
         # 자주 나거나 귀 가까이 나는 소리
         "S_Weapon_DryFire": 0.5, "S_Shell_Drop": 0.45, "S_Aim_In": 0.3, "S_Weapon_Pickup": 0.6, "S_Gear_Draw": 0.55,
         "S_RazorWire_Step": 0.6, "S_Smoke_Dissipate": 0.45, "S_Heal_End": 0.45,
         "S_UI_Tick": 0.3, "S_UI_Buy": 0.35, "S_UI_BuyFail": 0.3, "S_UI_Chat": 0.22, "S_Ability_Ready": 0.35,
         "S_Round_End_Win": 0.6, "S_Round_End_Lose": 0.6,
         # 바람(0.5 반복)보다 옅게 깔린다. 액터 음량에서 한 번 더 줄인다
         "S_Amb_Birds_Loop": 0.4, "S_Amb_Distant_Loop": 0.45}

if __name__ == "__main__":
    for name, make in SOUNDS.items():
        # 반복음은 주변에 깔리므로 작게
        write(name, make(), peak=PEAKS.get(name, 0.5 if name.endswith("Loop") else 0.89), loop=name.endswith("Loop"))

"""메뉴 · 로비 배경 음악(임시, 직접 합성): 근엄한 D단조 관현악 반복곡 → Wav/Music/S_Music_Menu.wav (48kHz 16비트 스테레오).
사용: python -I make_music.py   (numpy 필요). 가져오기 · 연결은 build_music.py(에디터).
64BPM 4/4, 24마디(약 90초)가 이음매 없이 반복된다: 끝의 잔향 꼬리를 곡 처음에 겹친다.
악기는 모두 배음을 더해 만든다(현 · 호른 · 금관 합창 · 합창 '아' · 팀파니 · 낮은 지속음), 공간감은 합성 잔향(지수로 줄어드는 잡음)으로.
"""
import os
import wave

import numpy as np

RATE = 48000
BPM = 64
BEAT = 60.0 / BPM
BAR = 4 * BEAT
BARS = 24
LENGTH = BARS * BAR
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "Wav", "Music")
rng = np.random.default_rng(11)

NOTE = {"C": 0, "C#": 1, "Db": 1, "D": 2, "D#": 3, "Eb": 3, "E": 4, "F": 5, "F#": 6, "Gb": 6, "G": 7, "G#": 8, "Ab": 8, "A": 9, "A#": 10, "Bb": 10, "B": 11}


def hz(name):
    """'D3' 같은 음 이름 → Hz."""
    pitch, octave = name[:-1], int(name[-1])
    return 440.0 * 2 ** ((NOTE[pitch] + 12 * (octave + 1) - 69) / 12)


def adsr(n, attack, release, sustain=1.0, decay=0.0):
    t = np.arange(n) / RATE
    e = np.minimum(1.0, t / max(attack, 1e-4))
    if decay > 0:
        e = np.where(t > attack, sustain + (1 - sustain) * np.exp(-(t - attack) / decay), e)
    rel = int(release * RATE)
    if rel > 0 and rel < n:
        e[-rel:] *= np.linspace(1, 0, rel) ** 1.5
    return e


def additive(freq, seconds, amps, vibrato=0.0, vib_rate=5.0, vib_delay=0.4, detune_cents=0.0):
    """배음 합. amps(k) → k번째 배음 크기. 나이퀴스트와 너무 높은 배음은 뺀다. vibrato는 반음 단위 깊이."""
    n = int(seconds * RATE)
    t = np.arange(n) / RATE
    vib_env = np.clip((t - vib_delay) / 0.6, 0, 1)
    ratio = 2 ** ((detune_cents / 100.0 + vibrato * vib_env * np.sin(2 * np.pi * vib_rate * t + rng.uniform(0, 6.28))) / 12)
    phase = 2 * np.pi * np.cumsum(freq * ratio) / RATE
    out = np.zeros(n)
    k = 1
    while k * freq < min(9000, RATE * 0.45):
        a = amps(k)
        if a > 1e-4:
            out += a * np.sin(k * phase + rng.uniform(0, 6.28))
        k += 1
    return out


def strings(freq, seconds):
    """현 합주: 톱니에 가까운 배음, 높은 쪽은 부드럽게 깎고, 조금씩 어긋난 세 줄을 겹친다."""
    amps = lambda k: (1.0 / k) * np.exp(-k * freq / 2600.0)
    s = sum(additive(freq, seconds, amps, vibrato=0.08, detune_cents=c) for c in (-7, 0, 6)) / 3
    return s * adsr(len(s), 0.7, 0.9)


def horn(freq, seconds, attack=0.12):
    """호른: 둥근 배음(높은 쪽이 빨리 줄어듦), 느린 떨림."""
    amps = lambda k: (1.0 / k ** 1.4) * np.exp(-k * freq / 1800.0)
    s = additive(freq, seconds, amps, vibrato=0.06, vib_rate=4.6, vib_delay=0.5)
    return s * adsr(len(s), attack, 0.5)


def choir(freq, seconds):
    """합창 '아': 배음을 모음 '아'의 공명(700 · 1150 · 2600Hz) 근처에서 키운다."""
    def amps(k):
        f = k * freq
        formant = sum(g * np.exp(-((f - c) / w) ** 2) for c, w, g in ((700, 160, 1.0), (1150, 200, 0.55), (2600, 300, 0.2)))
        return (0.25 / k + formant) * np.exp(-f / 4000.0)
    s = sum(additive(freq, seconds, amps, vibrato=0.12, vib_rate=5.2, vib_delay=0.3, detune_cents=c) for c in (-9, 8)) / 2
    return s * adsr(len(s), 1.2, 1.2)


def timpani(freq, gain=1.0):
    """팀파니 한 번: 막의 비정수배 부분음 + 처음의 둔탁한 잡음."""
    seconds = 2.8
    n = int(seconds * RATE)
    t = np.arange(n) / RATE
    s = np.zeros(n)
    for ratio, g, d in ((1.0, 1.0, 1.1), (1.5, 0.45, 0.7), (1.98, 0.25, 0.5), (2.44, 0.12, 0.35)):
        s += g * np.sin(2 * np.pi * freq * ratio * t * (1 + 0.02 * np.exp(-t * 20))) * np.exp(-t / d)
    hit = rng.uniform(-1, 1, n) * np.exp(-t / 0.03)
    s += 0.5 * np.convolve(hit, np.ones(24) / 24, mode="same")
    return gain * s * adsr(n, 0.002, 0.05)


def roll(freq, seconds, start_gain, end_gain):
    """팀파니 연타(초당 12번), 크기가 바뀐다."""
    n = int((seconds + 2.8) * RATE)
    s = np.zeros(n)
    hits = int(seconds * 12)
    for i in range(hits):
        g = start_gain + (end_gain - start_gain) * i / max(1, hits - 1)
        at = int(i / 12.0 * RATE)
        h = timpani(freq, g * rng.uniform(0.8, 1.0)) * 0.45
        s[at:at + len(h)] += h[: n - at]
    return s


class Track:
    def __init__(self):
        # 끝의 잔향 · 꼬리를 담을 여유
        self.l = np.zeros(int((LENGTH + 8) * RATE))
        self.r = np.zeros_like(self.l)

    def add(self, signal, at, gain=1.0, pan=0.0):
        """pan -1 왼쪽 ~ 1 오른쪽(같은 크기 법칙)."""
        i = int(at * RATE)
        n = min(len(signal), len(self.l) - i)
        a = (pan + 1) * np.pi / 4
        self.l[i:i + n] += signal[:n] * gain * np.cos(a)
        self.r[i:i + n] += signal[:n] * gain * np.sin(a)


# 마디마다 화음(낮은 음부터). A 마디는 단조의 딸림화음이라 C#을 쓴다
CHORDS = [
    ["D2", "A2", "D3", "F3", "A3"], ["Bb1", "F2", "D3", "F3", "Bb3"], ["G1", "D2", "D3", "G3", "Bb3"], ["A1", "E2", "C#3", "E3", "A3"],
    ["D2", "A2", "D3", "F3", "A3"], ["F1", "C2", "C3", "F3", "A3"], ["C2", "G2", "C3", "E3", "G3"], ["A1", "E2", "C#3", "E3", "A3"],
    ["D2", "A2", "D3", "F3", "A3"], ["Bb1", "F2", "D3", "F3", "Bb3"], ["G1", "D2", "D3", "G3", "Bb3"], ["D2", "A2", "D3", "F3", "A3"],
    ["Bb1", "F2", "D3", "F3", "Bb3"], ["F1", "C2", "C3", "F3", "A3"], ["G1", "D2", "D3", "G3", "Bb3"], ["A1", "E2", "C#3", "E3", "A3"],
    ["Bb1", "F2", "D3", "F3", "Bb3"], ["F1", "C2", "C3", "F3", "A3"], ["G1", "D2", "D3", "G3", "Bb3"], ["D2", "A2", "D3", "F3", "A3"],
    ["Bb1", "F2", "D3", "F3", "Bb3"], ["C2", "G2", "C3", "E3", "G3"], ["A1", "E2", "C#3", "E3", "A3"], ["A1", "E2", "C#3", "E3", "A3"],
]
# 호른 선율(마디, 박, 길이(박), 음). 9마디부터 들어와 17마디부터는 한 옥타브 아래 금관이 같이 분다
MELODY = [
    (8, 0, 3, "A3"), (8, 3, 1, "D4"), (9, 0, 2, "F4"), (9, 2, 2, "D4"), (10, 0, 3, "G4"), (10, 3, 1, "F4"), (11, 0, 4, "E4"),
    (12, 0, 3, "D4"), (12, 3, 1, "F4"), (13, 0, 2, "A4"), (13, 2, 2, "F4"), (14, 0, 3, "Bb4"), (14, 3, 1, "A4"), (15, 0, 4, "A4"),
    (16, 0, 3, "D5"), (16, 3, 1, "C5"), (17, 0, 2, "A4"), (17, 2, 2, "F4"), (18, 0, 3, "Bb4"), (18, 3, 1, "A4"), (19, 0, 4, "F4"),
    (20, 0, 3, "F4"), (20, 3, 1, "G4"), (21, 0, 2, "E4"), (21, 2, 2, "G4"), (22, 0, 4, "E4"), (23, 0, 4, "C#4"),
]


def compose():
    track = Track()
    for bar, chord in enumerate(CHORDS):
        start = bar * BAR
        section = bar // 8
        # 현: 첫 두 음은 첼로 · 베이스, 나머지는 위 현. 뒤로 갈수록 크게
        loud = (0.55, 0.75, 1.0)[section]
        for i, name in enumerate(chord):
            pan = (-0.5, -0.3, 0.1, 0.3, 0.5)[i]
            track.add(strings(hz(name), BAR + 0.9), start, 0.16 * loud, pan)
        # 낮은 지속음(근음 한 옥타브 아래 사인)으로 바닥을 받친다
        root = hz(chord[0]) / 2 if hz(chord[0]) > 50 else hz(chord[0])
        sub = np.sin(2 * np.pi * root * np.arange(int((BAR + 0.5) * RATE)) / RATE)
        track.add(sub * adsr(len(sub), 0.5, 0.5), start, 0.10 * loud)
        # 합창은 가운데 부분부터, 금관 합창은 마지막 부분
        if section >= 1:
            for name in chord[2:]:
                track.add(choir(hz(name), BAR + 1.2), start, 0.07 * loud, 0.0)
        if section == 2:
            for name in chord[1:4]:
                track.add(horn(hz(name), BAR * 0.98, attack=0.25), start, 0.10, 0.25)
        # 팀파니: 부분 첫 마디는 연타로 부풀고, 그 밖엔 첫 박(마지막 부분은 셋째 박도)
        timp = hz("D2") if chord[0][0] in "DBG" else hz("A1")
        if bar in (0, 8, 16):
            track.add(roll(hz("D2"), BAR * 0.95, 0.1, 0.9 if bar else 0.5), start, 0.5)
        elif bar % 2 == 0 or section == 2:
            track.add(timpani(timp), start, 0.45 * loud)
            if section == 2:
                track.add(timpani(timp, 0.6), start + 2 * BEAT, 0.45)
    for bar, beat, beats, name in MELODY:
        at = bar * BAR + beat * BEAT
        seconds = beats * BEAT + 0.25
        track.add(horn(hz(name), seconds), at, 0.22, 0.2)
        if bar >= 16:
            track.add(horn(hz(name) / 2, seconds, attack=0.18), at, 0.16, -0.2)
    # 반복 마지막 두 마디(A 화음)에서 연타로 처음 D 화음을 부른다
    track.add(roll(hz("A1"), BAR * 1.9, 0.2, 1.0), 22 * BAR, 0.45)
    return track


def reverb(l, r, seconds=3.2, wet=0.32):
    """지수로 줄어드는 잡음을 잔향 응답으로 쓰는 합성곱(좌우 응답을 달리해 넓게). 높은 음은 빨리 사라지게 저역 통과."""
    n = int(seconds * RATE)
    t = np.arange(n) / RATE
    out = []
    for ch in (l, r):
        ir = rng.standard_normal(n) * np.exp(-t * 6.9 / seconds)
        ir = np.convolve(ir, np.ones(6) / 6, mode="same")
        ir[: int(0.02 * RATE)] *= np.linspace(0, 1, int(0.02 * RATE))
        ir /= np.sqrt(np.sum(ir ** 2))
        size = 1 << int(np.ceil(np.log2(len(ch) + n)))
        y = np.fft.irfft(np.fft.rfft(ch, size) * np.fft.rfft(ir, size), size)[: len(ch)]
        out.append(ch * (1 - wet) + y * wet * 1.6)
    return out


def main():
    track = compose()
    l, r = reverb(track.l, track.r)
    n = int(LENGTH * RATE)
    # 끝을 넘친 꼬리를 처음에 겹쳐 이음매 없이 반복
    tail = len(l) - n
    l[:tail] += l[n:]
    r[:tail] += r[n:]
    l, r = l[:n], r[:n]
    stereo = np.stack([l, r], axis=1)
    stereo *= 10 ** (-1.0 / 20) / np.max(np.abs(stereo))
    os.makedirs(OUT, exist_ok=True)
    path = os.path.join(OUT, "S_Music_Menu.wav")
    with wave.open(path, "wb") as w:
        w.setnchannels(2)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes((stereo * 32767).astype("<i2").tobytes())
    rms = 20 * np.log10(np.sqrt(np.mean(stereo ** 2)))
    print("ok %s %.1fs rms %.1f dB" % (path, LENGTH, rms))


if __name__ == "__main__":
    main()

# 요원 대사 임시 음성: voice_lines.json의 en을 Microsoft Edge 신경망 음성(온라인)으로 읽어 Wav/Voice/<id>.wav (48kHz 16bit 모노).
# 실행: python -I make_voice.py   (필요: pip install edge-tts miniaudio truststore, 다음 단계: 에디터에서 build_voice.py)
# Edge 읽어주기 경로는 공식 API가 아니라 정식 출시 전엔 녹음이나 Azure 음성으로 바꿀 것 — 같은 이름의 wav로 덮어쓰고 build_voice.py만 다시 돌린다.
import array
import asyncio
import json
import os
import sys
import wave

import truststore

# 사내망처럼 TLS를 다시 서명하는 환경에서도 Windows 인증서 저장소로 검증한다
truststore.inject_into_ssl()

import edge_tts  # noqa: E402
import miniaudio  # noqa: E402

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "Wav", "Voice")
RATE = 48000


async def synth(text, style):
    communicate = edge_tts.Communicate(text, style["voice"], rate=style.get("rate", "+0%"), pitch=style.get("pitch", "+0Hz"))
    mp3 = bytearray()
    async for chunk in communicate.stream():
        if chunk["type"] == "audio":
            mp3 += chunk["data"]
    return bytes(mp3)


def write_wav(path, mp3):
    decoded = miniaudio.decode(mp3, output_format=miniaudio.SampleFormat.SIGNED16, nchannels=1, sample_rate=RATE)
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(array.array("h", decoded.samples).tobytes())


async def main(only):
    with open(os.path.join(HERE, "voice_lines.json"), encoding="utf-8") as f:
        data = json.load(f)
    os.makedirs(OUT, exist_ok=True)
    for agent, abilities in data["agents"].items():
        style = data["voices"][agent]
        for lines in list(abilities.values()) + [data.get("select", {}).get(agent, []), data.get("death", {}).get(agent, []),
                                                data.get("hurt", {}).get(agent, [])]:
            for line in lines:
                if only and not line["id"].startswith(only):
                    continue
                write_wav(os.path.join(OUT, line["id"] + ".wav"), await synth(line["en"], style))
                print(line["id"], style["voice"])


if __name__ == "__main__":
    # 인자로 id 앞부분(예: Volt_)을 주면 그 대사만 다시 만든다
    asyncio.run(main(sys.argv[1] if len(sys.argv) > 1 else ""))

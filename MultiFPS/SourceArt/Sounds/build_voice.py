"""요원 대사 · 능력 설명 · F1 입력을 에셋에 넣는다. 다시 돌려도 된다.
  에디터 꺼진 상태: UnrealEditor-Cmd <uproject> -run=pythonscript -script="<이 파일>" -unattended -nopause

  1. make_voice.py가 만든 Wav/Voice/<id>.wav → 크기 맞춤(normalize_wav, 파일을 덮어씀) → /Game/Audio/Voice (SC_Voice, 감쇠 없음 — 2D/3D는 UWDVoiceComponent가 정함)
  2. voice_lines.json → DA_Agent_*.Abilities[i].VoiceLines (자막은 en, 한국어는 Game.po)
  3. DESCRIPTIONS → BP_Ability_* Description (F1 능력 설명)
  4. IA_AbilityHelp + IMC_Player F1 + DA_Input_Player.AbilityHelpAction
"""
import json
import os
import unreal as ue

HERE = os.path.dirname(os.path.abspath(__file__))
VOICE_WAV = os.path.join(HERE, "Wav", "Voice")
VOICE = "/Game/Audio/Voice"
SC_VOICE = "/Game/Audio/SC_Voice"
ATT_VOICE = "/Game/Audio/ATT_Voice"
AGENTS = "/Game/Data/Agents/DA_Agent_"
ABILITIES = "/Game/Blueprints/Abilities/"
assets = ue.EditorAssetLibrary
tools = ue.AssetToolsHelpers.get_asset_tools()

DESCRIPTIONS = {
    "BP_Ability_GasPad": "Place a gas pad on the ground within 8m. Anyone who steps on it, allies included, is launched into the air. Lasts 15 seconds.",
    "BP_Ability_Flashbang": "Throw a flashbang that goes off after 2 seconds and blinds everyone within 15m who can see it. Facing it blinds longer. Right click for a short toss.",
    "BP_Ability_BreachDash": "Instantly dash in the direction you are moving. The path leaves a sensor trail that reveals enemies crossing it. Recharges in 20 seconds.",
    "BP_Ability_Adrenaline": "Inject adrenaline: move faster and reload faster for 8 seconds. Each kill adds 3 seconds.",
    "BP_Ability_Barricade": "Raise a steel barricade within 12m that blocks bullets and movement for both teams for 30 seconds. Right click rotates it.",
    "BP_Ability_RazorWire": "Throw a coil of razor wire. Anyone inside the area moves and jumps slower for 6 seconds.",
    "BP_Ability_MedKit": "Left click heals the teammate you are aiming at within 25m. Right click heals yourself. Recharges in 40 seconds.",
    "BP_Ability_Defibrillator": "Aim at a fallen teammate within 10m and hold to revive them with full health. You move slowly while charging.",
    "BP_Ability_SmokeStealth": "Move faster and make no footstep sounds for 12 seconds.",
    "BP_Ability_TearGas": "Throw a tear gas grenade. Enemies in the gas have their vision narrowed for 6 seconds.",
    "BP_Ability_SmokeDrop": "Open the map and call a smoke screen anywhere within 60m. It blocks sight for 25 seconds.",
    "BP_Ability_Jammer": "Deploy a jammer. Enemies inside its 12m field lose the minimap, pings and footstep sounds for 15 seconds.",
}

saved = []


def loc_text(namespace, key, source):
    """번역되는 FText. 파이썬 str을 그대로 넣으면 INVTEXT(번역 수집 안 됨)가 되므로 구조체 import_text로 키를 붙인다."""
    holder = ue.WDVoiceLine()
    escaped = source.replace("\\", "\\\\").replace('"', '\\"')
    holder.import_text('(Subtitle=NSLOCTEXT("%s", "%s", "%s"))' % (namespace, key, escaped))
    return holder.get_editor_property("subtitle")


def normalize_wav(path, target_rms_db=-13.0, peak_db=-1.0):
    """TTS 출력은 줄마다 크기가 달라(최대 RMS -12~-18dB) 50ms 창 최대 RMS를 맞추고, 앞뒤 무음을 자른다
    (자막 시간이 소리 길이라 꼬리 무음 0.6~0.9초가 그대로 남지 않게). 다시 돌려도 결과가 같다."""
    import array, math, wave
    with wave.open(path) as w:
        rate = w.getframerate()
        a = array.array("h", w.readframes(w.getnframes()))
    win = int(rate * 0.05)
    loudest = max(sum(x * x for x in a[i:i + win]) / len(a[i:i + win]) for i in range(0, len(a), win))
    rms_db = 20 * math.log10(max(math.sqrt(loudest), 1) / 32768)
    gain = min(10 ** ((target_rms_db - rms_db) / 20), 32768 * 10 ** (peak_db / 20) / max(map(abs, a)))
    threshold = 300
    first = next(i for i, x in enumerate(a) if abs(x) > threshold)
    last = len(a) - next(i for i, x in enumerate(reversed(a)) if abs(x) > threshold)
    start, end = max(0, first - int(rate * 0.04)), min(len(a), last + int(rate * 0.15))
    out = array.array("h", (max(-32767, min(32767, int(x * gain))) for x in a[start:end]))
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(rate)
        w.writeframes(out.tobytes())

# 사운드 클래스: Interface를 복제해 부모 · 음량 정책(-5dB)을 그대로 이어받는다
if not assets.does_asset_exist(SC_VOICE):
    assets.duplicate_asset("/Game/Audio/SC_Interface", SC_VOICE)
    saved.append(SC_VOICE)
sc_voice = ue.load_asset(SC_VOICE)

# 적 목소리 감쇠: 3m 안은 그대로, 25m에 걸쳐 줄어든다
if not assets.does_asset_exist(ATT_VOICE):
    tools.create_asset("ATT_Voice", "/Game/Audio", ue.SoundAttenuation, ue.SoundAttenuationFactory())
att = ue.load_asset(ATT_VOICE)
s = att.get_editor_property("attenuation")
s.set_editor_property("attenuation_shape_extents", ue.Vector(300, 0, 0))
s.set_editor_property("falloff_distance", 2500.0)
att.set_editor_property("attenuation", s)
saved.append(ATT_VOICE)

with open(os.path.join(HERE, "voice_lines.json"), encoding="utf-8") as f:
    data = json.load(f)

def import_line(line, subtitle=True):
    """wav 하나를 크기 맞춰 S_Voice_<id>로 가져와 소리 + 자막(번역 키 WDVoice,<id>) 한 줄로."""
    task = ue.AssetImportTask()
    task.filename = os.path.join(VOICE_WAV, line["id"] + ".wav")
    normalize_wav(task.filename)
    task.destination_path = VOICE
    task.destination_name = "S_Voice_" + line["id"]
    task.replace_existing = True
    task.automated = True
    task.save = False
    tools.import_asset_tasks([task])
    path = VOICE + "/S_Voice_" + line["id"]
    sound = ue.load_asset(path)
    assert sound, path
    sound.set_editor_property("sound_class_object", sc_voice)
    saved.append(path)
    v = ue.WDVoiceLine()
    v.set_editor_property("sound", sound)
    # 신음 같은 짧은 소리는 자막 없이(빈 자막은 화면에 안 뜬다)
    if subtitle:
        v.set_editor_property("subtitle", loc_text("WDVoice", line["id"], line["en"]))
    return v


for agent, abilities in data["agents"].items():
    da = ue.load_asset(AGENTS + agent)
    entries = list(da.get_editor_property("abilities"))
    for i, entry in enumerate(entries):
        cls = entry.get_editor_property("weapon_class")
        bp_name = cls.get_name()[:-2] if cls else ""
        lines = [import_line(line) for line in abilities.get(bp_name, [])]
        entry.set_editor_property("voice_lines", lines)
        entries[i] = entry
        ue.log("%s %s: %d lines" % (agent, bp_name, len(lines)))
    da.set_editor_property("abilities", entries)
    # 요원 선택 화면 · 죽을 때
    for key, prop in (("select", "select_lines"), ("death", "death_lines"), ("hurt", "hurt_lines")):
        lines = [import_line(line, key != "hurt") for line in data.get(key, {}).get(agent, [])]
        da.set_editor_property(prop, lines)
        ue.log("%s %s: %d lines" % (agent, key, len(lines)))
    saved.append(AGENTS + agent)

for bp_name, text in DESCRIPTIONS.items():
    bp = ue.load_asset(ABILITIES + bp_name)
    cdo = ue.get_default_object(bp.generated_class())
    cdo.set_editor_property("description", loc_text("WDAbility", bp_name + "_Description", text))
    ue.BlueprintEditorLibrary.compile_blueprint(bp)
    saved.append(ABILITIES + bp_name)

# F1 능력 설명 입력: 점수판(누르는 동안 보기)과 같은 성격이라 그것을 복제
IA = "/Game/Input/Actions/IA_AbilityHelp"
if not assets.does_asset_exist(IA):
    assets.duplicate_asset("/Game/Input/Actions/IA_Scoreboard", IA)
ia = ue.load_asset(IA)
keys = ia.get_editor_property("player_mappable_key_settings")
if keys:
    keys.set_editor_property("name", "AbilityHelp")
    keys.set_editor_property("display_name", loc_text("WDInput", "AbilityHelp", "Ability info"))
    ue.log("IA keys category: %s" % keys.get_editor_property("display_category"))
saved.append(IA)

imc = ue.load_asset("/Game/Input/IMC_Player")
mapped = False
mappings = imc.get_editor_property("default_key_mappings").get_editor_property("mappings")
for m in mappings:
    if m.get_editor_property("action") == ia:
        mapped = True
if not mapped:
    key = ue.Key()
    key.set_editor_property("key_name", "F1")
    imc.map_key(ia, key)
saved.append("/Game/Input/IMC_Player")

da_input = ue.load_asset("/Game/Input/DA_Input_Player")
da_input.set_editor_property("ability_help_action", ia)
saved.append("/Game/Input/DA_Input_Player")

for path in dict.fromkeys(saved):
    assets.save_asset(path, only_if_is_dirty=False)
ue.log("Voice built: %d assets" % len(saved))

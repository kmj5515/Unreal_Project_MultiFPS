"""make_sounds.py가 만든 WAV를 가져와 능력 BP에 넣는다(에디터 콘솔 `py "<이 파일>"`). 다시 돌려도 된다.

  /Game/Audio/Abilities  능력 소리(SC_Effects, 3D 감쇠)
  /Game/Audio/Announcer  라운드 알림(SC_Interface, 2D) — 연결은 DefaultGame.ini [/Script/MultiFPS.WDRoundAnnouncer]
  /Game/Audio/Bomb       폭탄 설치 · 해체 반복음(SC_Effects, 감쇠는 AWDBomb의 오디오 컴포넌트) — 연결은 AWDBomb 생성자
  /Game/Audio/Hits       맞힘 확인음(SC_Interface, 2D) — 연결은 DefaultGame.ini [/Script/MultiFPS.WDHitFeedbackComponent]
  /Game/Audio/UI       메뉴 버튼(SC_Interface, 2D) — 연결은 DefaultGame.ini [/Script/MultiFPS.WDAudioSettings]
  /Game/Audio/Weapons    무기 손놀림(SC_Effects, 3D) — 저격총 노리쇠는 Tools/Weapons/set_sniper_bolt.py가 애니메이션 알림에 넣는다
  S_Heal_Loop은 UWDHealCueComponent, S_Flash_Tinnitus(SC_Interface, 2D — 섬광 먹먹함이 Effects만 줄이므로)는 UWDFlashEffectComponent 생성자가 찾는다
환경 변수 SOUNDS_ONLY="S_A,S_B"면 그 소리만 가져오고 BP 연결은 건너뛴다(안 바뀐 에셋을 다시 저장하지 않게).
"""
import os
import unreal as ue

HERE = os.path.dirname(os.path.abspath(__file__))
WAV = os.path.join(HERE, "Wav")
ABILITY_SOUNDS = "/Game/Audio/Abilities"
ANNOUNCER_SOUNDS = "/Game/Audio/Announcer"
HIT_SOUNDS = "/Game/Audio/Hits"
BOMB_SOUNDS = "/Game/Audio/Bomb"
WEAPON_SOUNDS = "/Game/Audio/Weapons"
UI_SOUNDS = "/Game/Audio/UI"
AMBIENT_SOUNDS = "/Game/Audio/Ambient"
ABILITIES = "/Game/Blueprints/Abilities/"
WEAPONS = "/Game/Blueprints/Weapons/"
ATTENUATION = "/Game/MilitaryWeapSilver/Sound/Attenuation/"
assets = ue.EditorAssetLibrary
ONLY = set(filter(None, os.environ.get("SOUNDS_ONLY", "").split(",")))


def wanted(name):
    return not ONLY or name in ONLY

# 소리 → 감쇠. 터지는 소리는 멀리, 손에서 나는 소리는 가까이
ABILITY = {
    "S_Gear_Deploy": "WeaponHandling_att",
    "S_Grenade_Throw": "WeaponHandling_att",
    "S_Barricade_Rise": "WeaponHandling_att",
    "S_Barricade_Break": "Explosion_att",
    "S_RazorWire_Deploy": "ProjectileImpact_att",
    "S_MedKit_Use": "WeaponHandling_att",
    "S_Defib_Charge": "WeaponHandling_att",
    "S_Defib_Shock": "ProjectileImpact_att",
    "S_Heal_Loop": "WeaponHandling_att",
    "S_GasPad_Launch": "ProjectileImpact_att",
    "S_Flashbang_Bang": "Explosion_att",
    "S_BreachDash": "WeaponHandling_att",
    "S_Adrenaline": "WeaponHandling_att",
    "S_SmokeStealth": "WeaponHandling_att",
    "S_TearGas_Pop": "ProjectileImpact_att",
    "S_Smoke_Burst": "ProjectileImpact_att",
    "S_TearGas_Loop": "WeaponHandling_att",
    "S_Jammer_Loop": "WeaponHandling_att",
    "S_SmokeDrop_Fall": "ProjectileImpact_att",
    "S_Death_BodyFall": "ProjectileImpact_att",
    "S_RazorWire_Step": "WeaponHandling_att",
    "S_Smoke_Dissipate": "ProjectileImpact_att",
    "S_Jammer_End": "ProjectileImpact_att",
    "S_Revive": "WeaponHandling_att",
    "S_Heal_End": "WeaponHandling_att",
}
WEAPON = {"S_Sniper_Bolt_Open": "WeaponHandling_att", "S_Sniper_Bolt_Close": "WeaponHandling_att",
          "S_Weapon_DryFire": "WeaponHandling_att", "S_Shell_Drop": "WeaponHandling_att", "S_Aim_In": "WeaponHandling_att",
          "S_Weapon_Pickup": "WeaponHandling_att", "S_Weapon_Drop": "WeaponHandling_att", "S_Gear_Draw": "WeaponHandling_att"}
BOMB = ["S_Bomb_Plant_Loop", "S_Bomb_Defuse_Loop"]
# 폭탄 상태 한 번 소리(C++ AWDBomb 생성자 기본값이 이 경로)
BOMB_ONESHOT = {"S_Bomb_PlantDone": "ProjectileImpact_att", "S_Bomb_Drop": "ProjectileImpact_att", "S_Bomb_Pickup": "WeaponHandling_att"}
# 폭탄 폭발 울림: 라운드 끝이라 맵 어디서나 들리게 따로 만든 감쇠(BLAST_ATTENUATION)
BLAST = ["S_Bomb_Explosion"]
BLAST_ATTENUATION = BOMB_SOUNDS + "/ATT_BombExplosion"
# 본인 귀에만 나는 소리(2D, Interface)
SCREEN = ["S_Flash_Tinnitus"]
# 맞힘 확인(2D, Interface — 섬광 먹먹함 중에도 들리게). 연결은 DefaultGame.ini [/Script/MultiFPS.WDHitFeedbackComponent]
HITS = ["S_Hit_Body", "S_Hit_Head", "S_Hit_Kill", "S_Hit_HeadKill"]
UI = ["S_UI_Press", "S_UI_Hover", "S_UI_Confirm", "S_UI_Tick", "S_UI_Buy", "S_UI_BuyFail", "S_UI_Chat", "S_Ability_Ready"]
# 맵 배경 반복음(2D). 배치는 Tools/Map/dress_details.py ambience()
AMBIENT = ["S_Amb_Birds_Loop", "S_Amb_Distant_Loop"]
ANNOUNCER = ["S_Announce_Buy", "S_Announce_MatchPoint", "S_Announce_RoundStart", "S_Announce_RoundWon", "S_Announce_RoundLost",
             "S_Announce_BombPlanted", "S_Announce_BombDefused", "S_Announce_Victory", "S_Announce_Defeat",
             "S_Round_End_Win", "S_Round_End_Lose"]

# BP → {속성: 소리}
WIRING = {
    ABILITIES + "BP_Ability_Barricade": {"fire_sound": "S_Gear_Deploy"},
    ABILITIES + "BP_Barricade": {"rise_sound": "S_Barricade_Rise", "break_sound": "S_Barricade_Break"},
    ABILITIES + "BP_Ability_RazorWire": {"fire_sound": "S_Grenade_Throw"},
    ABILITIES + "BP_RazorWireProjectile": {"detonation_sound": "S_RazorWire_Deploy", "bounce_sound": "/Game/MilitaryWeapSilver/Sound/GrenadeLauncher/Cues/GrenadeLauncher_Bounce_Cue"},
    ABILITIES + "BP_Ability_MedKit": {"fire_sound": "S_MedKit_Use"},
    ABILITIES + "BP_Ability_Defibrillator": {"cast_sound": "S_Defib_Charge", "fire_sound": "S_Defib_Shock"},
    ABILITIES + "BP_Ability_GasPad": {"fire_sound": "S_Gear_Deploy"},
    ABILITIES + "BP_GasPad": {"launch_sound": "S_GasPad_Launch"},
    ABILITIES + "BP_Ability_Flashbang": {"fire_sound": "S_Grenade_Throw"},
    ABILITIES + "BP_FlashbangProjectile": {"detonation_sound": "S_Flashbang_Bang"},
    ABILITIES + "BP_Ability_BreachDash": {"fire_sound": "S_BreachDash"},
    ABILITIES + "BP_Ability_Adrenaline": {"fire_sound": "S_Adrenaline"},
    ABILITIES + "BP_Ability_SmokeStealth": {"fire_sound": "S_SmokeStealth"},
    ABILITIES + "BP_Ability_TearGas": {"fire_sound": "S_Grenade_Throw"},
    ABILITIES + "BP_TearGasProjectile": {"detonation_sound": "S_TearGas_Pop", "gas_sound": "S_TearGas_Loop"},
    WEAPONS + "BP_SmokeGrenadeProjectile": {"detonation_sound": "S_Smoke_Burst", "placed_sound": "S_SmokeDrop_Fall",
                                            "dissipate_sound": "S_Smoke_Dissipate"},
    ABILITIES + "BP_Ability_Jammer": {"fire_sound": "S_Gear_Deploy"},
    ABILITIES + "BP_JamZone": {"loop_sound": "S_Jammer_Loop", "end_sound": "S_Jammer_End"},
    ABILITIES + "BP_SlowZone_RazorWire": {"step_sound": "S_RazorWire_Step"},
    "/Game/Blueprints/Characters/BP_Character": {"death_sound": "S_Death_BodyFall", "aim_sound": WEAPON_SOUNDS + "/S_Aim_In"},
}
# 꺼낼 때 소리가 비어 있는 능력은 파우치에서 꺼내는 소리로 채운다(이미 있는 건 그대로)
GEAR_DRAW = WEAPON_SOUNDS + "/S_Gear_Draw"
ABILITY_BPS = ["Adrenaline", "Barricade", "BreachDash", "Defibrillator", "Flashbang", "GasPad", "Jammer", "MedKit",
               "RazorWire", "SmokeDrop", "SmokeStealth", "TearGas"]


def import_wav(name, folder):
    task = ue.AssetImportTask()
    task.filename = os.path.join(WAV, name + ".wav")
    task.destination_path = folder
    task.destination_name = name
    task.replace_existing = True
    task.automated = True
    task.save = False
    ue.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    sound = ue.load_asset(folder + "/" + name)
    assert sound, name
    return sound


effects = ue.load_asset("/Game/Audio/SC_Effects")
interface = ue.load_asset("/Game/Audio/SC_Interface")
saved = []
for name, attenuation in ABILITY.items():
    if not wanted(name):
        continue
    sound = import_wav(name, ABILITY_SOUNDS)
    sound.set_editor_property("looping", name.endswith("Loop"))
    sound.set_editor_property("sound_class_object", effects)
    sound.set_editor_property("attenuation_settings", ue.load_asset(ATTENUATION + attenuation))
    saved.append(sound.get_path_name())
for name, attenuation in WEAPON.items():
    if not wanted(name):
        continue
    sound = import_wav(name, WEAPON_SOUNDS)
    sound.set_editor_property("sound_class_object", effects)
    sound.set_editor_property("attenuation_settings", ue.load_asset(ATTENUATION + attenuation))
    saved.append(sound.get_path_name())
for name, attenuation in BOMB_ONESHOT.items():
    if not wanted(name):
        continue
    sound = import_wav(name, BOMB_SOUNDS)
    sound.set_editor_property("sound_class_object", effects)
    sound.set_editor_property("attenuation_settings", ue.load_asset(ATTENUATION + attenuation))
    saved.append(sound.get_path_name())
for name in filter(wanted, BOMB):
    sound = import_wav(name, BOMB_SOUNDS)
    sound.set_editor_property("looping", True)
    sound.set_editor_property("sound_class_object", effects)
    saved.append(sound.get_path_name())
for name in filter(wanted, BLAST):
    if not assets.does_asset_exist(BLAST_ATTENUATION):
        ue.AssetToolsHelpers.get_asset_tools().create_asset("ATT_BombExplosion", BOMB_SOUNDS, ue.SoundAttenuation, ue.SoundAttenuationFactory())
    attenuation = ue.load_asset(BLAST_ATTENUATION)
    settings = attenuation.get_editor_property("attenuation")
    # 반경 안은 그대로, 그 뒤 150m에 걸쳐 줄어든다(맵 끝에서 끝이 약 140m)
    settings.set_editor_property("attenuation_shape_extents", ue.Vector(2000, 0, 0))
    settings.set_editor_property("falloff_distance", 15000.0)
    attenuation.set_editor_property("attenuation", settings)
    saved.append(attenuation.get_path_name())
    sound = import_wav(name, BOMB_SOUNDS)
    sound.set_editor_property("sound_class_object", effects)
    sound.set_editor_property("attenuation_settings", attenuation)
    saved.append(sound.get_path_name())
for name in filter(wanted, SCREEN):
    sound = import_wav(name, ABILITY_SOUNDS)
    sound.set_editor_property("sound_class_object", interface)
    saved.append(sound.get_path_name())
for name in filter(wanted, HITS):
    sound = import_wav(name, HIT_SOUNDS)
    sound.set_editor_property("sound_class_object", interface)
    saved.append(sound.get_path_name())
for name in filter(wanted, UI):
    sound = import_wav(name, UI_SOUNDS)
    sound.set_editor_property("sound_class_object", interface)
    saved.append(sound.get_path_name())
for name in filter(wanted, ANNOUNCER):
    sound = import_wav(name, ANNOUNCER_SOUNDS)
    sound.set_editor_property("sound_class_object", interface)
    saved.append(sound.get_path_name())
for name in filter(wanted, AMBIENT):
    sound = import_wav(name, AMBIENT_SOUNDS)
    sound.set_editor_property("looping", True)
    sound.set_editor_property("sound_class_object", effects)
    saved.append(sound.get_path_name())

for bp_path, props in ({} if ONLY else WIRING).items():
    bp = ue.load_asset(bp_path)
    cdo = ue.get_default_object(bp.generated_class())
    for prop, sound in props.items():
        path = sound if sound.startswith("/Game/") else ABILITY_SOUNDS + "/" + sound
        cdo.set_editor_property(prop, ue.load_asset(path))
    ue.BlueprintEditorLibrary.compile_blueprint(bp)
    saved.append(bp_path)
for ability in ([] if ONLY else ABILITY_BPS):
    bp_path = ABILITIES + "BP_Ability_" + ability
    bp = ue.load_asset(bp_path)
    cdo = ue.get_default_object(bp.generated_class())
    if cdo.get_editor_property("equip_sound"):
        continue
    cdo.set_editor_property("equip_sound", ue.load_asset(GEAR_DRAW))
    ue.BlueprintEditorLibrary.compile_blueprint(bp)
    if bp_path not in saved:
        saved.append(bp_path)

for path in saved:
    assets.save_asset(path, only_if_is_dirty=False)
ue.log("Sounds built: %d assets" % len(saved))

"""세 요원 수치표. 이 파일이 기준이고, 에디터 콘솔 `py "<이 파일>"`로 BP · 요원 데이터에 그대로 넣는다. 다시 돌려도 된다.

맞춘 기준(2026-11-04)
  - 구매 능력 총액은 요원마다 700(가득 채울 때). 무료 능력 1개 + 궁극기 7점.
  - 무료 능력: 워든은 회복(40초 재충전), 볼트는 이동(20초 재충전), 아틀라스는 연막 2개(재충전 없음).
  - 시야 방해는 짧게: 섬광 최대 3초, 최루 가스는 머무는 동안 1.5초씩 갱신.
  - 길이 단위는 cm, 시간은 초, 배율은 1 = 그대로.

능력 줄: 슬롯 순서(C · Q · E · X) = 요원 데이터 Abilities 순서.
  charges: 라운드마다 무료로 채우는 수, max: 최대 보유(MagazineSize), price: 1개 값(0 = 못 삼),
  recharge: 무료분이 돌아오는 초(0 = 다음 라운드), ult: 궁극기 점수.
"""
import unreal as ue

ABILITIES = "/Game/Blueprints/Abilities/"
WEAPONS = "/Game/Blueprints/Weapons/"

AGENTS = {
    "/Game/Data/Agents/DA_Agent_Guardian": [  # 워든 · 수비
        dict(bp="BP_Ability_Barricade", charges=0, max=1, price=300, recharge=0, ult=0),
        dict(bp="BP_Ability_RazorWire", charges=0, max=2, price=200, recharge=0, ult=0),
        dict(bp="BP_Ability_MedKit", charges=1, max=1, price=0, recharge=40, ult=0),
        dict(bp="BP_Ability_Defibrillator", charges=0, max=1, price=0, recharge=0, ult=7),
    ],
    "/Game/Data/Agents/DA_Agent_Entry": [  # 볼트 · 돌격
        dict(bp="BP_Ability_GasPad", charges=0, max=1, price=200, recharge=0, ult=0),
        dict(bp="BP_Ability_Flashbang", charges=0, max=2, price=250, recharge=0, ult=0),
        dict(bp="BP_Ability_BreachDash", charges=1, max=1, price=0, recharge=20, ult=0),
        dict(bp="BP_Ability_Adrenaline", charges=0, max=1, price=0, recharge=0, ult=7),
    ],
    "/Game/Data/Agents/DA_Agent_Strategist": [  # 아틀라스 · 제어
        dict(bp="BP_Ability_SmokeStealth", charges=0, max=1, price=200, recharge=0, ult=0),
        dict(bp="BP_Ability_TearGas", charges=0, max=2, price=250, recharge=0, ult=0),
        dict(bp="BP_Ability_SmokeDrop", charges=2, max=2, price=0, recharge=0, ult=0),
        dict(bp="BP_Ability_Jammer", charges=0, max=1, price=0, recharge=0, ult=7),
    ],
}

# 효과 수치(BP 기본값). 능력 BP와 그 능력이 만드는 액터 BP.
EFFECTS = {
    # 워든
    ABILITIES + "BP_Ability_Barricade": dict(place_range=1200, lifetime=30, cast_time=0),
    ABILITIES + "BP_Barricade": dict(segments=4, segment_health=800, rise_time=0.5),
    ABILITIES + "BP_SlowZone_RazorWire": dict(move_speed_scale=0.5, jump_scale=0.6, radius=550, duration=6),
    ABILITIES + "BP_Ability_MedKit": dict(heal_amount=60, self_heal_amount=30, heal_time=4, target_range=2500),
    ABILITIES + "BP_Ability_Defibrillator": dict(range=1000, cast_time=1.5, cast_move_speed_scale=0.3),
    # 볼트
    ABILITIES + "BP_GasPad": dict(launch_speed=1000, lifetime=15),
    ABILITIES + "BP_FlashbangProjectile": dict(flash_radius=1500, max_blind_time=3, min_blind_time=0.5, fuse_time=2),
    ABILITIES + "BP_Ability_BreachDash": dict(dash_speed=1800, dash_lift=250),
    ABILITIES + "BP_Ability_Adrenaline": dict(duration=8, move_speed_scale=1.15, kill_extension=3),
    # 아틀라스
    ABILITIES + "BP_Ability_SmokeStealth": dict(duration=12, move_speed_scale=1.2),
    ABILITIES + "BP_TearGasProjectile": dict(nearsight_radius=450, nearsight_time=1.5, gas_time=6, fuse_time=1.2),
    WEAPONS + "BP_SmokeGrenadeProjectile": dict(cloud_duration=25, cloud_radius=500),
    ABILITIES + "BP_Ability_SmokeDrop": dict(map_range=6000),
    ABILITIES + "BP_JamZone": dict(radius=1200, duration=15),
}


def cdo(path):
    return ue.get_default_object(ue.load_asset(path).generated_class())


saved = []
for agent_path, rows in AGENTS.items():
    agent = ue.load_asset(agent_path)
    abilities = agent.get_editor_property("abilities")
    assert len(abilities) == len(rows), agent_path
    for ability, row in zip(abilities, rows):
        bp_path = ABILITIES + row["bp"]
        assert ability.get_editor_property("weapon_class") == ue.load_asset(bp_path).generated_class(), (agent_path, row["bp"])
        ability.set_editor_property("charges_per_round", row["charges"])
        ability.set_editor_property("price", row["price"])
        ability.set_editor_property("recharge_time", float(row["recharge"]))
        ability.set_editor_property("ultimate_cost", row["ult"])
        cdo(bp_path).set_editor_property("magazine_size", row["max"])
        saved.append(bp_path)
    agent.set_editor_property("abilities", abilities)
    saved.append(agent_path)

for path, values in EFFECTS.items():
    target = cdo(path)
    for key, value in values.items():
        target.set_editor_property(key, value)
    saved.append(path)

for path in dict.fromkeys(saved):
    asset = ue.load_asset(path)
    if isinstance(asset, ue.Blueprint):
        ue.BlueprintEditorLibrary.compile_blueprint(asset)
    ue.EditorAssetLibrary.save_asset(path, only_if_is_dirty=False)
ue.log("Agent balance applied: %d assets" % len(dict.fromkeys(saved)))

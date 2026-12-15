"""무기 수치표. 이 파일이 기준이고, 에디터 콘솔 `py "<이 파일>"`로 무기 BP · 카탈로그 값에 그대로 넣는다. 다시 돌려도 된다.
에디터 밖에서 `py -3 weapon_balance.py`로 돌리면 넣지 않고 몇 발에 죽는지 · TTK 표만 찍는다.

맞춘 기준(2026-11-12, 가격은 2026-12-15에 약 15% 내림 — 라운드 소득은 그대로라 풀바이 · 포스바이가 쉬워짐)
  - 체력 100, 방어구 경 25($400) · 중 50($1000). 방어구는 피해를 먼저 다 받는다(실질 체력 100 / 125 / 150).
  - 소총($2500)이 기준: 머리 한 발(거리 상관없음), 중장갑 몸통 4발 300ms.
  - 기관총은 소총보다 약하고 느린 대신 싸다($1900): 60발 · 깊은 관통으로 버티기.
  - 산탄총은 8m 안에서 다 맞히면 160으로 중장갑도 한 방, 20m에선 64로 떨어진다.
  - 반동(킥 · 패턴)은 손맛이라 여기 두지 않고 BP에서 맞춘다.

단위: 거리 cm, 시간 초, 각도 도, 배율 1 = 그대로.
  falloff = (줄기 시작, 끝, 끝에서 배율). spread = (첫 발, 발마다 늘어남, 최대 늘어남).
"""

WEAPONS = "/Game/Blueprints/Weapons/"
CATALOG = "/Game/Data/DA_WeaponCatalog"

# name: 값, BP 속성
TABLE = {
    "Pistol": dict(price=0, rpm=400, damage=26, head=3.0, pellets=1, falloff=(3000, 5000, 0.8),
                   mag=12, reserve=48, reload=1.7, move=1.0, spread=(0.4, 0.6, 3.0), moving=1.5, pen=20),
    "HeavyPistol": dict(price=700, rpm=220, damage=55, head=3.0, pellets=1, falloff=(2500, 4500, 0.8),
                        mag=7, reserve=21, reload=2.0, move=1.0, spread=(0.3, 1.2, 4.0), moving=1.5, pen=35),
    "SMG": dict(price=1300, rpm=800, damage=26, head=3.0, pellets=1, falloff=(1500, 3000, 0.75),
                mag=30, reserve=90, reload=2.25, move=1.0, spread=(0.4, 0.22, 2.5), moving=1.2, pen=25),
    "Shotgun": dict(price=1400, rpm=70, damage=20, head=2.0, pellets=8, falloff=(800, 2000, 0.4),
                    mag=6, reserve=24, reload=3.0, move=0.96, spread=(5.0, 0.0, 0.0), moving=0.5, pen=10),
    "Rifle": dict(price=2500, rpm=600, damage=40, head=4.0, pellets=1, falloff=(5000, 5000, 1.0),
                  mag=30, reserve=90, reload=2.2, move=0.94, spread=(0.2, 0.3, 3.0), moving=3.0, pen=50),
    "MachineGun": dict(price=1900, rpm=700, damage=36, head=3.5, pellets=1, falloff=(3000, 6000, 0.85),
                       mag=60, reserve=120, reload=4.5, move=0.85, spread=(0.45, 0.18, 4.0), moving=4.0, pen=80),
    "SniperRifle": dict(price=3900, rpm=45, damage=150, head=2.0, pellets=1, falloff=(5000, 5000, 1.0),
                        mag=5, reserve=20, reload=3.0, move=0.88, spread=(4.0, 0.0, 0.0), moving=5.0, pen=120, bolt=0.9),
}

HEALTH = 100
ARMORS = (0, 25, 50)
LEG = 0.85


def damage_at(row, distance):
    start, end, scale = row["falloff"]
    if distance <= start or end <= start:
        return row["damage"]
    if distance >= end:
        return row["damage"] * scale
    return row["damage"] * (1 + (scale - 1) * (distance - start) / (end - start))


def print_table():
    import math
    print("%-12s %5s | 몸통 몇 발 10m (방어구 0/25/50) | 머리 몇 발 10/30/50m (0/50) | 중장갑 몸통 TTK ms 10/30/50m" % ("무기", "$"))
    for name, row in TABLE.items():
        interval = max(60.0 / row["rpm"], row.get("bolt", 0.0))
        shot = lambda d, mult=1.0: damage_at(row, d) * mult * row["pellets"]
        body = [math.ceil((HEALTH + a) / shot(1000)) for a in ARMORS]
        head = ["%d/%d" % (math.ceil(HEALTH / shot(d, row["head"])), math.ceil((HEALTH + 50) / shot(d, row["head"]))) for d in (1000, 3000, 5000)]
        ttk = ["%4.0f" % ((math.ceil((HEALTH + 50) / shot(d)) - 1) * interval * 1000) for d in (1000, 3000, 5000)]
        print("%-12s %5d | %-31s | %-27s | %s" % (name, row["price"], body, " ".join(head), " ".join(ttk)))


def apply():
    import unreal as ue
    saved = []
    classes = {}
    for name, row in TABLE.items():
        path = WEAPONS + "BP_Weapon_" + name
        bp = ue.load_asset(path)
        classes[bp.generated_class()] = row["price"]
        weapon = ue.get_default_object(bp.generated_class())
        start, end, scale = row["falloff"]
        first, per_shot, bloom = row["spread"]
        values = dict(rounds_per_minute=row["rpm"], damage=row["damage"], headshot_multiplier=row["head"],
                      bullets_per_shot=row["pellets"], damage_falloff_start=start, damage_falloff_end=end,
                      min_range_damage_scale=scale, magazine_size=row["mag"], starting_reserve_ammo=row["reserve"],
                      reload_time=row["reload"], held_move_speed_scale=row["move"], spread_angle=first,
                      spread_per_shot=per_shot, max_spread_bloom=bloom, moving_spread_angle=row["moving"],
                      penetration_depth=row["pen"])
        if "bolt" in row:
            values["bolt_cycle_time"] = row["bolt"]
        for key, value in values.items():
            weapon.set_editor_property(key, type(weapon.get_editor_property(key))(value))
        saved.append(path)

    catalog = ue.load_asset(CATALOG)
    items = catalog.get_editor_property("items")
    # 배열에서 꺼낸 구조체는 복사본이라 고친 뒤 다시 넣어야 한다
    for index in range(len(items)):
        item = items[index]
        weapon_class = item.get_editor_property("weapon_class")
        if weapon_class in classes:
            item.set_editor_property("price", classes.pop(weapon_class))
            items[index] = item
    assert not classes, "카탈로그에 없는 무기: %s" % [c.get_name() for c in classes]
    catalog.set_editor_property("items", items)
    saved.append(CATALOG)

    for path in saved:
        asset = ue.load_asset(path)
        if isinstance(asset, ue.Blueprint):
            ue.BlueprintEditorLibrary.compile_blueprint(asset)
        ue.EditorAssetLibrary.save_asset(path, only_if_is_dirty=False)
    ue.log("Weapon balance applied: %d assets" % len(saved))


try:
    import unreal  # noqa: F401
except ImportError:
    print_table()
else:
    apply()

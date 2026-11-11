# L_Outpost 배치. build_outpost.py(그레이박스)와 dress_outpost.py(꾸미기)가 같이 쓴다.
# +X는 공격(지도 아래)에서 수비(위)로, +Y는 A(왼쪽)에서 B(오른쪽)로 간다.

HALF_X = 7500.0
HALF_Y = 6000.0
BUILDING = 800.0
WALL = 600.0

# name: (x0, x1, y0, y1, height). Buildings and walls fill what is not floor.
BLOCKS = {
    # Attackers' spawn: a room open towards the lanes
    "AttackCorner_A": (-7500, -5500, -6000, -3000, BUILDING),
    "AttackCorner_B": (-7500, -5500, 3000, 6000, BUILDING),
    # Between the lanes. 스폰 앞 7m(x -5500~-4800)를 비워 세 길이 거기서 꺾여 나간다
    "Block_AMid": (-4800, -500, -3500, -1500, BUILDING),
    "Block_BMid": (-4800, 500, 1500, 3500, BUILDING),
    # 미드 입구는 8m 문, 그 앞을 미드 건물이 가려 스폰에서 미드 끝까지 곧게 보이지 않는다. 미드는 건물 양옆 7m 골목 둘
    "MidGate_A": (-4800, -4200, -1500, -300, BUILDING),
    "MidGate_B": (-4800, -4200, 500, 1500, BUILDING),
    "Mid_Building": (-2800, -1400, -800, 800, BUILDING),
    "Narrow_AMain": (-4000, -1000, -6000, -5000, BUILDING),
    "Narrow_BMain": (-3500, -1500, 5000, 6000, BUILDING),
    # Chokes onto the sites
    "Choke_A_Outer": (500, 1500, -6000, -4800, BUILDING),
    "Choke_A_Inner": (500, 1500, -3800, -1500, BUILDING),
    "Choke_B_Outer": (500, 1500, 4800, 6000, BUILDING),
    "Choke_B_Inner": (500, 1500, 1500, 3800, BUILDING),
    "Tower": (2000, 4000, -1000, 1000, BUILDING),
    # Site walls: short doors from the Courtyard, back doors from the Back Hall
    "Wall_AShort_1": (1500, 2500, -2000, -1700, WALL),
    "Wall_AShort_2": (3200, 4800, -2000, -1700, WALL),
    "Wall_ABack_1": (4500, 4800, -6000, -3500, WALL),
    "Wall_ABack_2": (4500, 4800, -2800, -2000, WALL),
    "Wall_BShort_1": (1500, 2200, 1700, 2000, WALL),
    "Wall_BShort_2": (2900, 4300, 1700, 2000, WALL),
    "Wall_BBack_1": (4000, 4300, 2000, 2800, WALL),
    "Wall_BBack_2": (4000, 4300, 3500, 6000, WALL),
    # Defenders' spawn. 가운데 가림벽이 미드 골목 → 코트야드 → 수비 스폰으로 이어지는 긴 시야를 끊는다
    "DefenseSpawn_Wall": (5900, 6300, -1500, 1500, BUILDING),
    "DefenseCorner_A": (5500, 7500, -6000, -3000, BUILDING),
    "DefenseCorner_B": (5500, 7500, 3000, 6000, BUILDING),
}

# name: (x, y, size, height). Crates and low walls to fight from.
COVER = {
    "Crate_AMain_1": (-2500, -4200, 200, 200),
    "Crate_AMain_2": (-200, -4400, 300, 300),
    "Crate_ALink": (0, -2500, 200, 150),
    "Crate_Mid_1": (-3500, -1100, 200, 120),
    "Crate_Mid_2": (-500, 900, 200, 200),
    "Crate_Mid_3": (1000, -700, 300, 300),
    "Crate_BMain_1": (-2500, 4300, 200, 200),
    "Crate_BMain_2": (0, 4500, 300, 300),
    "Crate_ASite_1": (2600, -4600, 200, 200),
    "Crate_ASite_2": (3400, -3400, 300, 300),
    "Crate_ASite_3": (2200, -3000, 200, 150),
    "Crate_ASite_4": (3800, -5200, 200, 200),
    "Crate_BSite_1": (2400, 3300, 300, 300),
    "Crate_BSite_2": (3200, 4600, 200, 200),
    "Crate_BSite_3": (2000, 5000, 200, 150),
    "Crate_BSite_4": (3100, 3000, 200, 200),
    "Crate_Courtyard": (4500, 0, 200, 200),
    "Crate_BackHall_A": (5100, -4000, 200, 200),
    "Crate_BackHall_B": (5100, 4000, 200, 200),
}

SITES = {
    "BombSite_A": ((3000, -4000), (1200, 1500)),
    "BombSite_B": ((2750, 4000), (1000, 1500)),
}

SPAWN_YS = (-800, -400, 0, 400, 800)

# key, English name, centre, half extent
CALLOUTS = [
    ("ASite", "A Site", (3000, -4000), (1500, 2000)),
    ("BSite", "B Site", (2750, 4000), (1250, 2000)),
    ("AMain", "A Main", (-2500, -4750), (3000, 1250)),
    ("BMain", "B Main", (-2500, 4750), (3000, 1250)),
    ("ALink", "A Link", (0, -2500), (500, 1000)),
    ("Mid", "Mid", (-2500, 0), (3000, 1500)),
    ("MidDoor", "Mid Door", (-4500, 100), (300, 400)),
    ("Courtyard", "Courtyard", (2750, 0), (2250, 1700)),
    ("Tower", "Tower", (3000, 0), (1000, 1000)),
    ("AChoke", "A Choke", (1000, -4300), (500, 500)),
    ("BChoke", "B Choke", (1000, 4300), (500, 500)),
    ("BackHall", "Back Hall", (5000, 0), (500, 6000)),
    ("AttackerSpawn", "Attacker Spawn", (-6500, 0), (1000, 3000)),
    ("DefenderSpawn", "Defender Spawn", (6500, 0), (1000, 3000)),
]

# 사이트 뒤쪽의 단상: (x0, x1, y0, y1, 높이). 공격 쪽(-X)으로 계단이 붙는다(STAIR_STEPS칸, 칸마다 STAIR_DEPTH).
# 높이를 칸 수로 나눈 한 칸 높이가 내비메시 최대 턱(35cm) 아래여야 봇이 오른다.
PLATFORMS = {
    "Deck_A": (3900, 4500, -4600, -3700, 130),
    "Deck_B": (3400, 4000, 3700, 4400, 130),
}
STAIR_STEPS = 4
STAIR_DEPTH = 50.0

# 사이트로 들어오는 길(바닥 x, y). 봇 자리가 겨누는 곳
ENTRANCES = {
    "A_Main": (1500, -4300),    # A Choke
    "A_Short": (2850, -1850),   # 코트야드에서 들어오는 짧은 문
    "A_Back": (4650, -3150),    # Back Hall 뒷문(수비가 돌아오는 길)
    "B_Main": (1500, 4300),
    "B_Short": (2550, 1850),
    "B_Back": (4150, 3150),
}

# 봇이 설 자리(AWDTacticalSpot): (종류, 사이트, x, y, 바닥 높이, 겨눌 입구, 우선순위 0~3).
# Defend는 설치 전 수비가 공격이 들어오는 길을, PostPlant는 설치 뒤 공격이 수비가 돌아오는 길을 지킨다.
# Stage는 공격이 들어가기 전 모이는 곳이고 화살표는 들어갈 입구다.
# 처음 값은 지형 배치에서 고른 것이라 에디터에서 끌어 옮겨 다듬는다(다시 실행하면 이 값으로 되돌아감).
BOT_SPOTS = [
    ("Defend", "BombSite_A", 4300, -4150, 130, "A_Main", 2),     # 단상 위 긴 각
    ("Defend", "BombSite_A", 3800, -2250, 0, "A_Short", 2),      # 짧은 문 옆벽에 붙은 비낀 각
    ("Defend", "BombSite_A", 2450, -3050, 0, "A_Main", 1),       # 상자 옆 가까운 각
    ("Defend", "BombSite_B", 3800, 4050, 130, "B_Main", 2),
    ("Defend", "BombSite_B", 3300, 2250, 0, "B_Short", 2),
    ("Defend", "BombSite_B", 2700, 3500, 0, "B_Main", 1),
    ("PostPlant", "BombSite_A", 1900, -4750, 0, "A_Back", 2),    # 들어온 초크 옆에서 뒷문
    ("PostPlant", "BombSite_A", 2100, -2300, 0, "A_Short", 2),   # 짧은 문 옆벽 뒤
    ("PostPlant", "BombSite_A", 2900, -5300, 0, "A_Back", 1),
    ("PostPlant", "BombSite_B", 1900, 4750, 0, "B_Back", 2),
    ("PostPlant", "BombSite_B", 2000, 2300, 0, "B_Short", 2),
    ("PostPlant", "BombSite_B", 3500, 5200, 0, "B_Main", 1),
    # 공격 진입 대기: 메인 초크 앞(초크 바깥 블록 · 상자 뒤라 사이트에서 안 보임)과 짧은 문 앞 코트야드(사이트 벽 뒤).
    # 메인과 짧은 문에 나눠 모이므로 신호가 나면 두 길로 함께 들어간다
    ("Stage", "BombSite_A", 200, -4950, 0, "A_Main", 2),
    ("Stage", "BombSite_A", -600, -4400, 0, "A_Main", 1),
    ("Stage", "BombSite_A", -700, -4800, 0, "A_Main", 1),
    ("Stage", "BombSite_A", 1800, -1300, 0, "A_Short", 1),
    ("Stage", "BombSite_B", 200, 4950, 0, "B_Main", 2),
    ("Stage", "BombSite_B", -600, 4400, 0, "B_Main", 1),
    ("Stage", "BombSite_B", -700, 4800, 0, "B_Main", 1),
    ("Stage", "BombSite_B", 1800, 1300, 0, "B_Short", 1),
]


def platform_boxes():
    """단상과 계단 상자: (이름, x0, x1, y0, y1, 높이). 계단은 칸마다 바닥부터 쌓은 상자다."""
    boxes = []
    for name, (x0, x1, y0, y1, height) in PLATFORMS.items():
        boxes.append((name, x0, x1, y0, y1, height))
        for step in range(STAIR_STEPS):
            sx1 = x0 - step * STAIR_DEPTH
            boxes.append(("%s_Step%d" % (name, step + 1), sx1 - STAIR_DEPTH, sx1, y0, y1, height * (STAIR_STEPS - step) / (STAIR_STEPS + 1)))
    return boxes

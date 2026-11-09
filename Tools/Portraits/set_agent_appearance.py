"""요원 데이터(DA_Agent_*)의 Appearance를 초상화 렌더(render_portraits.py의 AGENTS)와 같은 조합으로 넣는다.
에디터 콘솔에서: py "<이 파일>"  (다시 돌리면 덮어씀)
"""
import os
import sys

import unreal as ue

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

MODULES = "/Game/QuantumCharacter/Mesh/Modules/"
CAP = MODULES + "SM_Cap_Bege"
# 초상화 이름 → 요원 데이터. render_portraits.py를 불러오면 렌더가 돌아서 조합만 여기 다시 적는다(바꿀 땐 둘 다)
AGENTS = {
    "DA_Agent_Entry": (["Head", "Arms", "Shirt_RolledUp_Blue", "Jeans", "Bulletproof_Bege"], False),
    "DA_Agent_Strategist": (["Head", "Arms", "Shirt_RolledUp_Blue", "Jeans", "Bulletproof_Bege", "Drops_1_Bege"], True),
    "DA_Agent_Guardian": (["Head", "Arms", "Shirt_RolledUp_Blue", "Jeans", "Bulletproof_Bege", "Drops_1_Bege",
                           "Holster_Hard_Bege", "Patch_Back"], False),
}
# 부위 색(리니어 RGB). 빠진 부위는 원래 텍스처. Tools/Character/add_recolor_params.py가 머티리얼에 넣은 파라미터로 들어간다
# 요원 스킬 아이콘(SourceArt/SkillIcons) 주색에 맞추되 채도를 낮춰 전술 장비 느낌을 남긴다:
# 볼트 앰버 #85712e → 장비, 아틀라스 보라 #574678 → 셔츠, 워든 청록 강철 #3a667c → 셔츠
COLORS = {
    "DA_Agent_Entry": {"top_color": (0.012, 0.012, 0.013), "gear_color": (0.16, 0.11, 0.03),
                       "skin_tone": (0.30, 0.17, 0.10)},
    "DA_Agent_Strategist": {"top_color": (0.05, 0.034, 0.085), "gear_color": (0.03, 0.028, 0.035)},
    "DA_Agent_Guardian": {"top_color": (0.03, 0.075, 0.105), "gear_color": (0.018, 0.018, 0.02),
                          "skin_tone": (0.11, 0.055, 0.032)},
}
COLOR_FIELDS = ("skin_tone", "top_color", "bottom_color", "gear_color")

for asset_name, (modules, cap) in AGENTS.items():
    path = "/Game/Data/Agents/" + asset_name
    agent = ue.load_asset(path)
    if not agent:
        ue.log_warning("APPEARANCE missing %s" % path)
        continue
    appearance = agent.get_editor_property("appearance")
    appearance.set_editor_property("body_parts", [ue.load_asset(MODULES + "SKM_" + name) for name in modules])
    appearance.set_editor_property("headwear", ue.load_asset(CAP) if cap else None)
    colors = COLORS.get(asset_name, {})
    for field in COLOR_FIELDS:
        rgb = colors.get(field)
        # A가 섞는 정도: 정한 색은 1, 안 정한 부위는 0(원래 텍스처)
        value = ue.LinearColor(rgb[0], rgb[1], rgb[2], 1.0) if rgb else ue.LinearColor(1.0, 1.0, 1.0, 0.0)
        appearance.set_editor_property(field, value)
    agent.set_editor_property("appearance", appearance)
    ue.EditorAssetLibrary.save_asset(path, only_if_is_dirty=False)
    ue.log("APPEARANCE %s parts=%d cap=%s colors=%s" % (asset_name, len(modules), cap, sorted(colors)))

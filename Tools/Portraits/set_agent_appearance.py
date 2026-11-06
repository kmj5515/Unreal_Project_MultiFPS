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

for asset_name, (modules, cap) in AGENTS.items():
    path = "/Game/Data/Agents/" + asset_name
    agent = ue.load_asset(path)
    if not agent:
        ue.log_warning("APPEARANCE missing %s" % path)
        continue
    appearance = agent.get_editor_property("appearance")
    appearance.set_editor_property("body_parts", [ue.load_asset(MODULES + "SKM_" + name) for name in modules])
    appearance.set_editor_property("headwear", ue.load_asset(CAP) if cap else None)
    agent.set_editor_property("appearance", appearance)
    ue.EditorAssetLibrary.save_asset(path, only_if_is_dirty=False)
    ue.log("APPEARANCE %s parts=%d cap=%s" % (asset_name, len(modules), cap))

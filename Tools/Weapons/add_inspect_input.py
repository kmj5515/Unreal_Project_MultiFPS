"""살펴보기 입력: IA_Inspect(설정 화면에서 바꿀 수 있는 키) → IMC_Character에 Y → DA_Input_Character.InspectAction.
에디터 콘솔에서: py "<이 파일>"  (다시 돌려도 같음)
"""
import unreal as ue

ACTIONS = "/Game/Input/Actions/"
ACTION_PATH = ACTIONS + "IA_Inspect"
KEY = "Y"

action = ue.load_asset(ACTION_PATH) if ue.EditorAssetLibrary.does_asset_exist(ACTION_PATH) else None
if not action:
    action = ue.AssetToolsHelpers.get_asset_tools().create_asset("IA_Inspect", ACTIONS[:-1], ue.InputAction, None)
action.set_editor_property("value_type", ue.InputActionValueType.BOOLEAN)
# 재장전과 같은 칸(Combat)에 같은 식으로: 이름은 설정 저장 키, 표시 이름은 번역 대상
settings = action.get_editor_property("player_mappable_key_settings")
if not settings:
    settings = ue.new_object(ue.PlayerMappableKeySettings, outer=action)
    action.set_editor_property("player_mappable_key_settings", settings)
settings.set_editor_property("name", "Inspect")
# set_editor_property로 넣은 글은 키 없는 FromString이라 번역 수집에서 빠진다. 이 함수는 번역 키를 붙인다
ue.TextLibrary.edit_text_property_source_string(settings, "DisplayName", "Inspect")
ue.TextLibrary.edit_text_property_source_string(settings, "DisplayCategory", "Combat")
ue.EditorAssetLibrary.save_asset(ACTION_PATH, only_if_is_dirty=False)

context = ue.load_asset("/Game/Input/IMC_Character")
mapped = [m for m in context.get_editor_property("default_key_mappings").get_editor_property("mappings")
          if m.get_editor_property("action") == action]
if not mapped:
    key = ue.Key()
    key.set_editor_property("key_name", KEY)
    context.map_key(action, key)
ue.EditorAssetLibrary.save_asset("/Game/Input/IMC_Character", only_if_is_dirty=False)

config = ue.load_asset("/Game/Input/DA_Input_Character")
config.set_editor_property("inspect_action", action)
ue.EditorAssetLibrary.save_asset("/Game/Input/DA_Input_Character", only_if_is_dirty=False)
ue.log("INSPECTINPUT done, mapped before=%d" % len(mapped))

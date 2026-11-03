# Run inside the editor: console `py "<this file>"`.
# Builds Atlas's (DA_Agent_Strategist) abilities from existing blueprints and points the agent at them. Running it
# again re-applies the settings; blueprints that already exist are kept.
#
#   C  BP_Ability_FogStep       AWDFogStepDevice   step to another of your own smokes
#   Q  BP_Ability_BlindOrb      thrown, BP_NearsightProjectile (AWDNearsightProjectile) narrows enemies' sight
#   E  BP_Ability_FogOrb        AWDFogOrbDevice    smoke on a spot picked on the map
#   X  BP_Ability_DenseFog      AWDFogZoneDevice   BP_FogZone cuts enemies' information
import unreal

ABILITIES = "/Game/Blueprints/Abilities"
ICONS = "/Game/UI/SkillIcons"
assets = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
mat_lib = unreal.MaterialEditingLibrary
saved = []


def native(name):
    return unreal.load_class(None, "/Script/MultiFPS." + name)


def blueprint_from(source, name, parent=None):
    """Duplicates source into ABILITIES/name unless it exists, then reparents it to the native parent."""
    path = ABILITIES + "/" + name
    bp = unreal.load_asset(path) if assets.does_asset_exist(path) else assets.duplicate_asset(source, path)
    if parent and unreal.BlueprintEditorLibrary.get_blueprint_parent_class(bp) != parent:
        unreal.BlueprintEditorLibrary.reparent_blueprint(bp, parent)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    saved.append(path)
    return bp


def blueprint_new(name, parent):
    path = ABILITIES + "/" + name
    if assets.does_asset_exist(path):
        bp = unreal.load_asset(path)
    else:
        factory = unreal.BlueprintFactory()
        factory.set_editor_property("parent_class", parent)
        bp = tools.create_asset(name, ABILITIES, unreal.Blueprint, factory)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    saved.append(path)
    return bp


def defaults(bp):
    return unreal.get_default_object(bp.generated_class())


def ability(bp, slot, display_name, icon, magazine):
    cdo = defaults(bp)
    cdo.set_editor_property("slot", slot)
    # Python text carries no localization key. The shipped names are NSLOCTEXT("WDWeapon", <Name>, ...) set through
    # the editor's property import (MCP set_properties); keep them once the source string matches
    if str(cdo.get_editor_property("display_name")) != display_name:
        cdo.set_editor_property("display_name", display_name)
    cdo.set_editor_property("icon", unreal.load_asset(ICONS + "/T_SkillIcon_Atlas_" + icon))
    cdo.set_editor_property("magazine_size", magazine)
    # the duplicated sources may be used at once; Atlas's devices are held (C) or picked on the map (E)
    if isinstance(cdo, unreal.WDDeviceWeapon):
        cdo.set_editor_property("use_at_once", False)
    return cdo


def fog_material():
    """Translucent, two-sided grey-blue that thins out where it meets walls and floors."""
    path = "/Game/Materials/Abilities/M_FogZone"
    if assets.does_asset_exist(path):
        material = unreal.load_asset(path)
        mat_lib.delete_all_material_expressions(material)
    else:
        material = tools.create_asset("M_FogZone", "/Game/Materials/Abilities", unreal.Material, unreal.MaterialFactoryNew())
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    material.set_editor_property("two_sided", True)
    colour = mat_lib.create_material_expression(material, unreal.MaterialExpressionConstant3Vector, -500, 0)
    colour.set_editor_property("constant", unreal.LinearColor(0.32, 0.36, 0.46, 1.0))
    mat_lib.connect_material_property(colour, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    density = mat_lib.create_material_expression(material, unreal.MaterialExpressionConstant, -700, 200)
    density.set_editor_property("r", 0.45)
    fade = mat_lib.create_material_expression(material, unreal.MaterialExpressionDepthFade, -450, 200)
    fade.set_editor_property("fade_distance_default", 250.0)
    mat_lib.connect_material_expressions(density, "", fade, "Opacity")
    mat_lib.connect_material_property(fade, "", unreal.MaterialProperty.MP_OPACITY)
    mat_lib.recompile_material(material)
    saved.append(path)
    return material


Slot = unreal.WDWeaponSlot
smoke_effect = unreal.load_asset("/Game/Realistic_Starter_VFX_Pack_Vol2/Particles/Smoke/P_Smoke_A")

# C: fog step
step = blueprint_from(ABILITIES + "/BP_Ability_Thruster", "BP_Ability_FogStep", native("WDFogStepDevice"))
cdo = ability(step, Slot.ABILITY1, "Fog Step", "FogStep", 1)
cdo.set_editor_property("cast_time", 1.0)
cdo.set_editor_property("cast_move_speed_scale", 0.0)
cdo.set_editor_property("step_effect", smoke_effect)

# Q: blind orb, thrown like a flash
orb_projectile = blueprint_from(ABILITIES + "/BP_LightningFlashProjectile", "BP_NearsightProjectile", native("WDNearsightProjectile"))
cdo = defaults(orb_projectile)
cdo.set_editor_property("lightning_class", None)
cdo.set_editor_property("detonation_effect", unreal.load_asset("/Game/Realistic_Starter_VFX_Pack_Vol2/Particles/Explosion/P_Explosion_Smoke"))
blind = blueprint_from(ABILITIES + "/BP_Ability_LightningFlash", "BP_Ability_BlindOrb")
cdo = ability(blind, Slot.ABILITY2, "Blind Orb", "BlindOrb", 2)
cdo.set_editor_property("projectile_class", orb_projectile.generated_class())

# E: fog orb, placed from the map
fog_orb = blueprint_from(ABILITIES + "/BP_Ability_Thruster", "BP_Ability_FogOrb", native("WDFogOrbDevice"))
cdo = ability(fog_orb, Slot.SIGNATURE, "Fog Orb", "FogOrb", 2)
cdo.set_editor_property("smoke_class", unreal.load_asset("/Game/Blueprints/Weapons/BP_SmokeGrenadeProjectile").generated_class())

# X: dense fog
zone = blueprint_new("BP_FogZone", native("WDFogZone"))
volume = defaults(zone).get_editor_property("volume")
volume.set_material(0, fog_material())
dense = blueprint_from(ABILITIES + "/BP_Ability_WideSweep", "BP_Ability_DenseFog", native("WDFogZoneDevice"))
cdo = ability(dense, Slot.ULTIMATE, "Dense Fog", "DenseFog", 1)
cdo.set_editor_property("zone_class", zone.generated_class())

# Agent: C bought, Q bought, E free each round, X at 7 points
agent_path = "/Game/Data/Agents/DA_Agent_Strategist"
agent = unreal.load_asset(agent_path)
rows = []
for bp, charges, price, recharge, ultimate in [(step, 0, 200, 0.0, 0), (blind, 0, 250, 0.0, 0), (fog_orb, 2, 0, 0.0, 0), (dense, 0, 0, 0.0, 7)]:
    row = unreal.WDAgentAbility()
    row.set_editor_property("weapon_class", bp.generated_class())
    row.set_editor_property("charges_per_round", charges)
    row.set_editor_property("price", price)
    row.set_editor_property("recharge_time", recharge)
    row.set_editor_property("ultimate_cost", ultimate)
    rows.append(row)
agent.set_editor_property("abilities", rows)
saved.append(agent_path)

for bp_path in saved:
    bp = unreal.load_asset(bp_path)
    if isinstance(bp, unreal.Blueprint):
        unreal.BlueprintEditorLibrary.compile_blueprint(bp)
for path in saved:
    assets.save_asset(path, only_if_is_dirty=False)
unreal.log("Atlas assets built: " + ", ".join(p.split("/")[-1] for p in saved))

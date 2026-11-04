# Run inside the editor: console `py "<this file>"`.
# Sets how fast each weapon lets you move while held (AWDWeapon::HeldMoveSpeedScale) and saves the blueprints.
# Base run speed is 540 cm/s (UWDCharacterMovementComponent). Weapons not listed (grenades, ability devices) stay 1.
import unreal

WEAPONS = "/Game/Blueprints/Weapons"
SCALES = {
    "BP_Weapon_Knife": 1.10,        # 594
    "BP_Weapon_Pistol": 1.0,        # 540
    "BP_Weapon_HeavyPistol": 1.0,
    "BP_Weapon_SMG": 1.0,
    "BP_Weapon_Shotgun": 0.96,      # 518
    "BP_Weapon_Rifle": 0.94,        # 508
    "BP_Weapon_SniperRifle": 0.88,  # 475
    "BP_Weapon_MachineGun": 0.85,   # 459
}

for name, scale in SCALES.items():
    path = WEAPONS + "/" + name
    blueprint = unreal.load_asset(path)
    unreal.get_default_object(blueprint.generated_class()).set_editor_property("held_move_speed_scale", scale)
    # Spawned instances copy only the properties the last compile saw as changed, so a CDO edit needs a compile
    unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
    unreal.EditorAssetLibrary.save_asset(path, only_if_is_dirty=False)
    unreal.log("move speed %s x%.2f" % (name, scale))

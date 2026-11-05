"""무기를 FPS_Weapon_Bundle 모델로 바꾼다(에디터 콘솔 `py "<이 파일>"`, 또는 에디터를 끄고 커맨드릿 -run=pythonscript). 다시 돌려도 된다.

손잡이(Grip, 1인칭 · 3인칭 공용)는 화면 보고 찍지 않고 본 위치로 계산했다: 소총(Assault_Rifle_A)은 원점이 손잡이이고
방아쇠 본이 그보다 앞 7.5 · 위 6.9cm. 번들 총도 방아쇠 본에서 같은 만큼 뒤 · 아래를 손잡이로 둔다.
  SK_SMG11_Y  방아쇠 (y 3.7, z 6.2), +Y가 앞 → 손잡이 (0, -3.8, -0.7)
  SK_KA47_X   방아쇠 (x 4.9, z 5.8), +X가 앞 → 손잡이 (-2.6, 0, -1.1), 요 -90으로 +Y 앞 공간에 맞춘다
  SK_AR4      방아쇠 (y 6.8, z 6.0), +Y가 앞 → 손잡이 (0, -0.7, -0.9)
  SK_M9_Knife 날이 -Z · 폭이 X라 원래 칼(Knife_A: 날 +Z · 폭 Y)과 맞추려 요 90 · 롤 180, 손잡이 가운데 (0, 0, 3)
base는 손(그립)이 올 1인칭 위치 · 방향(원래 모델이 쓰던 값, 요 -90). 1인칭 메시 변환은 Grip⁻¹ × base로 계산해
손이 원래 자리에 오고, 3인칭은 손 소켓에 붙을 때 코드가 Grip⁻¹을 넣는다.
왼손(LeftHandGripLocation)은 손잡이 공간(+Y 앞): 소총 · 기관총은 총열 덮개, 기관단총은 앞쪽 몸통 밑.
"""
import unreal as ue

BUNDLE = "/Game/FPS_Weapon_Bundle/Weapons/Meshes"
WEAPONS = "/Game/Blueprints/Weapons"


def rot(yaw=0.0, roll=0.0):
    # unreal.Rotator 인자 순서는 (roll, pitch, yaw)
    return ue.Rotator(roll, 0, yaw)


GUNS = {
    "SMG": dict(mesh=BUNDLE + "/SMG11/SK_SMG11_Y", base=(20, 13, -21.7), grip=((0, -3.8, -0.7), rot()),
                left_hand=(0, 17.8, 0.7), muzzle="b_gun_muzzleflash"),
    "MachineGun": dict(mesh=BUNDLE + "/Ka47/SK_KA47_X", base=(20, 10, -26), grip=((-2.6, 0, -1.1), rot(-90)),
                       left_hand=(0, 30, 3), muzzle="Muzzle"),
    "Rifle": dict(mesh=BUNDLE + "/AR4/SK_AR4", base=(20, 10, -26), grip=((0, -0.7, -0.9), rot()),
                  left_hand=(0, 24, 2), muzzle="b_gun_muzzleflash"),
    "Knife": dict(mesh=BUNDLE + "/M9_Knife/SK_M9_Knife", base=(42, 16, -24), grip=((0, 0, 3), rot(90, 180))),
}

for name, g in GUNS.items():
    path = "%s/BP_Weapon_%s" % (WEAPONS, name)
    bp = ue.load_asset(path)
    cdo = ue.get_default_object(bp.generated_class())
    mesh = ue.load_asset(g["mesh"])
    for component in ("first_person_mesh", "third_person_mesh"):
        cdo.get_editor_property(component).set_skeletal_mesh_asset(mesh)
    location, rotation = g["grip"]
    grip = ue.Transform(ue.Vector(*location), rotation, ue.Vector(1, 1, 1))
    cdo.set_editor_property("grip", grip)
    # 팔 애님은 Grip × 메시 변환에 손을 맞춘다 → 메시 변환 = Grip⁻¹ × base
    base = ue.Transform(ue.Vector(*g["base"]), rot(-90), ue.Vector(1, 1, 1))
    fp_transform = grip.inverse().multiply(base)
    fp = cdo.get_editor_property("first_person_mesh")
    fp.set_editor_property("relative_location", fp_transform.translation)
    fp.set_editor_property("relative_rotation", fp_transform.rotation.rotator())
    if "muzzle" in g:
        cdo.set_editor_property("left_hand_grip_location", ue.Vector(*g["left_hand"]))
        cdo.set_editor_property("muzzle_socket", g["muzzle"])
        cdo.set_editor_property("shell_eject_socket", "b_gun_shelleject")
    # 원래 모델의 쏘기 · 재장전 애니메이션은 뼈대가 달라 번들 모델에 안 맞는다
    cdo.set_editor_property("fire_animation", None)
    cdo.set_editor_property("reload_animation", None)
    ue.BlueprintEditorLibrary.compile_blueprint(bp)
    ue.EditorAssetLibrary.save_asset(path, only_if_is_dirty=False)
    ue.log("Weapon model %s: fp %s %s" % (name, fp_transform.translation, fp_transform.rotation.rotator()))
ue.log("Weapon models built: " + ", ".join(GUNS))

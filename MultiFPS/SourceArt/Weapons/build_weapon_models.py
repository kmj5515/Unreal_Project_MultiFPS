"""기관단총 · 기관총을 FPS_Weapon_Bundle 모델로 바꾼다(에디터 콘솔 `py "<이 파일>"`). 다시 돌려도 된다.

손잡이(Grip, 1인칭 · 3인칭 공용)는 화면 보고 찍지 않고 본 위치로 계산했다: 소총(Assault_Rifle_A)은 원점이 손잡이이고
방아쇠 본이 그보다 앞 7.5 · 위 6.9cm. 번들 총도 방아쇠 본에서 같은 만큼 뒤 · 아래를 손잡이로 둔다.
  SK_SMG11_Y  방아쇠 (y 3.7, z 6.2), +Y가 앞 → 손잡이 (0, -3.8, -0.7)
  SK_KA47_X   방아쇠 (x 4.9, z 5.8), +X가 앞 → 손잡이 (-2.6, 0, -1.1), 요 -90으로 +Y 앞 공간에 맞춘다
1인칭 메시 위치는 소총 (20, 10, -26)에서 손잡이만큼 옮겨 손이 소총과 같은 곳에 오게 한다.
왼손(LeftHandGripLocation)은 손잡이 공간(+Y 앞): 기관총은 총열 덮개, 기관단총은 앞쪽 몸통 밑.
"""
import unreal as ue

BUNDLE = "/Game/FPS_Weapon_Bundle/Weapons/Meshes"
WEAPONS = "/Game/Blueprints/Weapons"

GUNS = {
    "SMG": dict(mesh=BUNDLE + "/SMG11/SK_SMG11_Y", yaw=-90, fp_location=(23.8, 13, -21),
                grip=((0, -3.8, -0.7), 0), left_hand=(0, 17.8, 0.7), muzzle="b_gun_muzzleflash"),
    "MachineGun": dict(mesh=BUNDLE + "/Ka47/SK_KA47_X", yaw=0, fp_location=(22.6, 10, -24.9),
                       grip=((-2.6, 0, -1.1), -90), left_hand=(0, 30, 3), muzzle="Muzzle"),
}

for name, g in GUNS.items():
    path = "%s/BP_Weapon_%s" % (WEAPONS, name)
    bp = ue.load_asset(path)
    cdo = ue.get_default_object(bp.generated_class())
    mesh = ue.load_asset(g["mesh"])
    for component in ("first_person_mesh", "third_person_mesh"):
        cdo.get_editor_property(component).set_skeletal_mesh_asset(mesh)
    # 3인칭은 손 소켓에 붙을 때 Grip으로 놓이므로 1인칭만 위치 · 방향을 준다
    fp = cdo.get_editor_property("first_person_mesh")
    fp.set_editor_property("relative_location", ue.Vector(*g["fp_location"]))
    fp.set_editor_property("relative_rotation", ue.Rotator(0, 0, g["yaw"]))
    location, yaw = g["grip"]
    cdo.set_editor_property("grip", ue.Transform(ue.Vector(*location), ue.Rotator(0, 0, yaw), ue.Vector(1, 1, 1)))
    cdo.set_editor_property("left_hand_grip_location", ue.Vector(*g["left_hand"]))
    cdo.set_editor_property("muzzle_socket", g["muzzle"])
    cdo.set_editor_property("shell_eject_socket", "b_gun_shelleject")
    # 원래 총의 쏘기 · 재장전 애니메이션은 뼈대가 달라 번들 총에 안 맞는다
    cdo.set_editor_property("fire_animation", None)
    cdo.set_editor_property("reload_animation", None)
    ue.BlueprintEditorLibrary.compile_blueprint(bp)
    ue.EditorAssetLibrary.save_asset(path, only_if_is_dirty=False)
ue.log("Weapon models built: " + ", ".join(GUNS))

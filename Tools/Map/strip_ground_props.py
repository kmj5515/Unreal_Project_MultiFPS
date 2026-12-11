# 에디터 안에서 실행: L_Outpost를 연 채로 에디터 Cmd에 py "<이 파일>".
# 맵을 다시 꾸미지 않고(다른 배치가 바뀜) 바닥 잔해 중 dress_outpost.GROUND_PROPS에 없는 메시만 지운다.
# 서 있는데 충돌이 없는 소품(말뚝 · 상자 · 불탄 나무)은 엄폐물처럼 보여 헷갈린다. 지운 뒤 저장하고 조명을 다시 구울 것.
import os
import sys

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import dress_outpost  # noqa: E402

GROUND_FOLDER = dress_outpost.FOLDER + "/Ground"
KEEP = set(dress_outpost.GROUND_PROPS)

actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
removed = 0
for actor in actors.get_all_level_actors():
    if not isinstance(actor, unreal.StaticMeshActor) or str(actor.get_folder_path()) != GROUND_FOLDER:
        continue
    mesh = actor.static_mesh_component.static_mesh
    name = mesh.get_name()[3:] if mesh and mesh.get_name().startswith("SM_") else ""
    if name not in KEEP:
        actors.destroy_actor(actor)
        removed += 1
unreal.log("strip_ground_props: removed %d" % removed)

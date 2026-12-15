# 에디터 안에서 실행: L_Outpost를 연 채로 에디터 Cmd에 py "<이 파일>".
# 맵을 다시 꾸미지 않고(다른 배치가 바뀜) 벽 소품 중 dress_outpost.WALL_PROPS에 없는 메시만 지운다.
# 무릎 높이 모래주머니처럼 봇 길을 막아 목록에서 뺀 소품을 맵에서도 치울 때 쓴다. 지운 뒤 저장하고 조명을 다시 구울 것.
import os
import sys

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import dress_outpost  # noqa: E402

WALL_FOLDER = dress_outpost.FOLDER + "/Walls"
KEEP = set(name for name, _ in dress_outpost.WALL_PROPS)

actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
removed = 0
for actor in actors.get_all_level_actors():
    if not isinstance(actor, unreal.StaticMeshActor) or str(actor.get_folder_path()) != WALL_FOLDER:
        continue
    mesh = actor.static_mesh_component.static_mesh
    name = mesh.get_name()[3:] if mesh and mesh.get_name().startswith("SM_") else ""
    if name not in KEEP:
        actors.destroy_actor(actor)
        removed += 1
unreal.log("strip_wall_props: removed %d" % removed)

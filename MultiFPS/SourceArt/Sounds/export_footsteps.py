"""기본 발소리(/Game/Audio/Footsteps/S_Footstep_L/R_01~06)를 WAV로 꺼낸다(에디터 · 커맨드릿). 다시 돌려도 된다.
make_footsteps.py가 이것을 바탕으로 표면별 발소리를 만든다. 결과 Wav/FootstepBase/는 git 제외.
"""
import os
import unreal as ue

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "Wav", "FootstepBase")
os.makedirs(OUT, exist_ok=True)

count = 0
for side in "LR":
    for i in range(1, 7):
        name = "S_Footstep_%s_%02d" % (side, i)
        task = ue.AssetExportTask()
        task.object = ue.load_asset("/Game/Audio/Footsteps/" + name)
        task.filename = os.path.join(OUT, name + ".wav")
        task.exporter = ue.SoundExporterWAV()
        task.automated = True
        task.prompt = False
        task.replace_identical = True
        assert task.object and ue.Exporter.run_asset_export_task(task), name
        count += 1
ue.log("Footsteps exported: %d" % count)

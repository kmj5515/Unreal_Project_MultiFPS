# AI로 개발하며 알게 된 점

이 프로젝트를 Claude(Claude Code)와 같이 만들면서, AI가 잘하는 일과 못하는 일을 정리한 문서. 사람은 일을 나눌 때, AI는 새 세션을 시작할 때 읽는다. 새로 알게 된 점이 있으면 계속 덧붙인다.

## 잘하는 것 — 맡겨도 됨

- **C++ 게임 시스템 설계 · 구현**: GAS 속성, 복제(Replication), 서버 권한 로직, 이벤트 기반 UI 갱신. 기존 코드의 이름 · 주석 · 구조를 따라 맞춘다.
  - 예: 방어구(메타 속성 `IncomingDamage`로 방어구가 먼저 받음), 요원 능력 충전, 손에 드는 폭탄
- **여러 파일 일괄 수정**: 정해진 패턴의 치환 · 이름 변경 · 호출부 정리를 스크립트로 한 번에.
  - 예: 피해 부호를 음수에서 양수로 바꾸면서 호출부 4곳을 함께 수정
- **눈으로 안 봐도 되는 검증**: 서버 로직은 콘솔과 로그로 확인할 수 있다.
  - `getall 클래스 속성`: 값을 로그로 출력
  - `ke * 함수 인자`: 서버 RPC 직접 호출
  - Verbose 로그 숫자 세기
  - 예: 방어구 구매 · 흡수 · 교체 환불 · 되팔기 · 교대 초기화, 봇 발소리 466회
- **빌드 오류 해결**: 경고를 에러로 보는 빌드, 이름 가림, 엔진 함수와 이름 충돌 같은 컴파일 문제.
- **데이터 · 블루프린트 기본값 편집 (MCP)**: 데이터 에셋 배열, BP 컴포넌트 기본값, 입력 매핑, 에셋 이동 · 복제 · 삭제.
- **다국어 작업**: GatherText → ko 번역 → .locres 생성까지 반복 작업.
- **스크립트로 레벨 만들기**: 에디터를 끈 채 커맨드릿 Python(`-run=pythonscript`)으로 그레이박스 맵 · 스폰 · 설치 구역 · 콜아웃을 만든다.
  - 예: `Tools/Map/build_outpost.py`. 다시 돌리면 같은 맵이 나온다.
  - 커맨드릿 로그는 에디터가 켜져 있으면 `MultiFPS_2.log`에 쌓인다. Python에서 `unreal.NSLOCTEXT`로 번역 가능한 글을 넣을 수 있다.
- **두 사람 네트워크 확인**: Play 인원을 2(Standalone)로 두면 PIE 창이 둘 뜬다. 한 창에서 호스트, 다른 창에서 방 찾기 · 참가까지 로그와 창별 스크린샷으로 확인한다.
- **문서 · 커밋 정리**: 개발 계획 갱신, 규칙에 맞는 커밋 메시지.

## 못하거나 약한 것 — 사람이 봐야 함

- **보는 것 (시각 판단)**
  - 스크린샷 없이는 화면을 못 본다. 에디터 창이 최소화돼 있으면 스크린샷도, Slate 클릭도 안 된다.
  - 스크린샷이 있어도 다음 판단은 약하다: 메시 크기 · 위치 · 각도, 3인칭 자세, UI 배치가 보기 좋은지.
  - 아직 미확인: 폭탄 메시 크기, 3인칭 사격 · 재장전 · 앉기 · 조준 자세, 방어구 HUD 막대.
- **듣는 것**: 소리를 못 듣는다. 발소리는 수식으로 합성한 임시 소리이고, 음량 · 거리는 숫자로만 정했다.
- **손맛 · 밸런스**: 반동, 이동 속도, 피해 수치가 재밌는지는 판단 못 한다. 그럴듯한 첫 값만 정하고, 조정은 직접 플레이한 사람의 피드백이 필요하다.
- **실제 입력 흉내**: 키를 누르고 있기(Shift 걷기, 좌클릭 길게 눌러 설치)나 UButton 클릭은 합성 입력으로 잘 안 된다. 그래서 치트나 RPC 직접 호출로 우회해 확인한다.
  - 같은 이유로 실제 키 조작은 미확인으로 남는 경우가 많다.
- **에셋 만들기**: 모델 · 애니메이션 · 소리는 직접 만들 수 없다. 단순한 2D(아이콘처럼 도형으로 그릴 수 있는 것)는 Python(Pillow) 스크립트로 그려 가져올 수 있다(`SourceArt/SkillIcons`). 그림체 판단은 사람이 본다.
  - 임시로 할 수 있는 것: 기본 도형 조합, 수식으로 합성한 소리.
  - MCP에 가져오기(import) 기능이 없어서, 에디터를 끄고 `-run=ImportAssets` 커맨드릿으로 넣어야 한다.
- **빠른 실시간 테스트**: MCP 호출 한 번에 2~3초가 걸려서, 짧은 구매 시간(15초) 안에 여러 단계를 하다 보면 라운드가 넘어간다. 테스트할 때는 시간을 늘리거나(`bt.py`), 결과 해석에 이 점을 감안한다.
- **긴 작업의 기억**: 대화가 길어지면 앞부분이 요약되면서 세부 내용이 빠진다. 그래서 진행 상황 · 미검증 항목 · 결정 사항은 `DevelopmentPlan.md`에 적어 둔다.
- **스스로 놓치기 쉬운 것**
  - 엔진에 이미 있는 이름과 충돌 (예: `IsWalking`)
  - 긴 bash heredoc이 잘림 (파일 쓰기 도구로 대신 씀)
  - MCP 배열 편집 제약 (요소 변경과 크기 변경을 한 번에 못 함)
  - 결과를 확인하지 않고 "됐다"고 하기 쉽다. 그래서 확인한 것과 못 한 것을 나눠서 보고한다.
- **엔진 · 에디터 함정** (해 보고 알게 된 것)
  - 설치판(런처) 엔진은 데디케이티드 서버 타깃을 빌드하지 못한다. 소스 빌드 엔진이 필요하다.
  - PIE는 심리스 이동이 기본으로 꺼져 있다(`net.AllowPIESeamlessTravel 1`). 켜도 매치 → 로비 심리스 이동은 PIE에서 엔진이 크래시했다.
  - Live Coding 패치는 에디터를 다시 켜면 사라진다. 작업 끝에 전체 빌드를 한다.
  - 메시지 로그 창은 닫지 말고 최소화한다(닫다가 크래시가 난 적 있음).
  - 에디터 Play 설정(인원 수 등)은 Python으로도 `set` 명령으로도 안 바뀐다. 에디터를 끄고 `Saved/Config/WindowsEditor/EditorPerProjectUserSettings.ini`의 원래 줄을 고친다. 같은 키를 위에 새로 넣으면 아래 원래 줄이 이긴다.
  - Slate `PressKey`는 지금 포커스된 위젯으로 간다. PIE 창이 여럿이면 다른 창의 버튼이 눌릴 수 있다(로비 START가 눌려 매치가 시작된 적 있음).
  - 설정 고르기 위젯처럼 칸 너비가 정해진 UI는 좁은 곳에 넣으면 겹친다. 화면으로 꼭 확인한다.
  - Live Coding 패치 뒤 PIE를 멈추다 에디터가 크래시한 적이 있고, 에디터 스크린샷이 빈 이미지로만 온 적도 있다. 둘 다 에디터 재시작(전체 빌드)으로 풀렸다.
  - 에디터가 앞 창이 아니면 PIE가 3fps 정도로 느려진다. `EditorPerformanceSettings`의 `bThrottleCPUWhenNotForeground`를 메모리에서만 끈다(재시작하면 다시).
  - 휘두르기 · 던지기처럼 1초 안에 끝나는 동작은 스크린샷 한 장이 2초 넘게 걸려 못 잡는다. `slomo 0.1`로 늦추고 연달아 찍는다.
  - 재시작 절차는 에셋을 모두 저장한다. 테스트용으로 메모리에서 바꾼 값(구매 시간 등)이 BP에 저장되므로 재시작 전에 원래 값으로 돌린다. Python으로 BP 하나를 저장할 때도 같다(게임모드 BP를 저장하다 시험용 구매 시간 40초가 커밋된 적 있음).
  - PIE 시험용 Python 틱 콜백(`register_slate_post_tick_callback`)이 예외를 내면 등록이 풀리지 않고 매 프레임 에러를 쏟는다. 콜백 몸통을 try/except로 감싸 예외 때 스스로 해제하게 한다(이미 새면 `gc`로 그 함수를 찾아 `__globals__`의 핸들로 해제).
  - PIE 게임 화면(뷰포트)은 SlateInspector 트리에 나오지 않아 클릭으로 쏘거나 능력을 쓸 수 없다. 봇 동작은 `ServerExec WDFillAbilities 1`(봇 충전도 채움) · `WDKill` · `WDDamageSelf`로 상황을 만들고 라운드 시작(모두 스폰에 모여 있을 때)에 맞춰 로그(`Log LogMultiFPS Verbose`, "uses" · "revived")로 확인한다. 라운드를 빨리 넘기려면 상대를 `WDKill`로 전멸시킨다.
  - Python으로 BP 기본값(CDO)을 바꾸면 에디터에서 읽으면 바뀌어 보여도 PIE에서 생성된 액터에는 안 들어갈 수 있다. `blueprint.generated_class()`의 CDO를 바꾸고 `BlueprintEditorLibrary.compile_blueprint` 후 `save_asset(..., only_if_is_dirty=False)`. 자식 BP는 부모 값을 물려받으니 다르게 할 것은 자식에도 직접 넣는다.
  - 소스는 CRLF인데 셸 `sed`나 편집 도구가 LF 줄을 섞을 수 있다. 고친 뒤 줄 끝을 맞춘다.
  - 파일을 나눌 때 include를 "타입 이름이 코드에 보이는지"로 골라내면 빌드가 깨진다. `GetEquipment()->`처럼 이름 없이 쓰는 타입도 정의가 필요하기 때문이다. 나눈 파일에는 원본 include를 그대로 둔다.
  - Quixel(스캔) 팩의 텍스처는 가상 텍스처이고 메시마다 한 장짜리 아틀라스다. 월드 정렬 재질의 샘플러는 가상 텍스처 종류로 두고 노드의 기본 텍스처도 가상 텍스처를 넣어야 컴파일되며, 반복해 깔 수 있는 건 Surfaces(땅) 텍스처뿐이다.
  - Git Bash로 `Build.bat`을 부를 때 프로젝트 경로에 공백이 있으면 깨진다. PowerShell로 부른다. 파이썬이 만든 목록을 셸 `read`로 읽으면 CRLF의 `
`이 마지막 항목에 붙는다.
  - 에디터 전체 스크린샷(1MB 이상)은 바로 못 읽는다. PowerShell `System.Drawing`으로 뷰포트만 잘라 JPEG로 본다(PIL 없음).

  - Live Coding을 한 번이라도 쓰면 `LiveCodingConsole`이 에디터를 닫아도 남아 에디터 타깃 빌드가 실패한다(출력에 "error"가 없어 걸러 보면 `Result: Failed`만 보인다). 재시작 전에 그 프로세스도 끈다.
  - PIE는 클라이언트로 돈다. 로컬 예측 어빌리티에 기다림(시전)이 있으면 클라이언트가 먼저 끝나고, 그 끝을 서버로 보내면 서버 쪽이 아직 기다리다 취소된다. 호스트만 보던 시험에서는 안 보인다.
  - 콘솔 변수(`WD.BotsPassive` 등)는 에디터 프로세스에 남아 PIE를 다시 켜도 그대로다. 시험이 끝나면 PIE를 끄기 전에 원래 값으로 되돌린다(구매 시간과 같이).
  - 봇끼리 싸우는 판에서 "팀원 시체"를 기다리는 시험은 라운드 끝 · 구매 시간 · 내 사망과 엇갈려 자주 헛돈다. `WD.BotsPassive 1` + 치트(`WDKill`)로 상황을 직접 만든다.
  - 새 재질을 인스턴스 메시(번개 조각 등)에 쓰려면 재질의 `used_with_instanced_static_meshes`를 켜야 한다. 안 켜면 PIE에서 경고 한 줄과 함께 회색 기본 재질로 그려진다(로그 "missing usage flag").
  - 밟는 것(발판 · 흔적) 시험은 `ServerExec WDTeleport X Y Z [이름]`으로 병사를 그 자리에 둔다. 봇은 `WD.BotsPassive 1`이어도 걸어 다니고 명령 하나가 2초 넘게 걸리므로, 옮긴 봇은 판정 전에 자리를 뜬다. 내 병사를 옮기거나 봇끼리 싸우게 두고 로그로 본다.
  - L_TestRange 라운드는 구매 15초 뒤 30초 남짓이면 봇이 설치 · 해체해 끝난다. 시험은 "Round N:" 로그를 기다렸다 15초 뒤 한 번에 보낸다. 6라운드면 경기가 끝나 PIE를 다시 켠다.
  - 직접 던진 섬광은 내 화면이 하얘져 터지는 연출을 못 본다. 연출만 보려면 치트(`WDLightning`)로 띄운다.
  - 세션 시작 때 `unreal` MCP 연결이 실패하면(에디터가 꺼져 있었음) 세션 안에서는 도구가 안 생긴다. HTTP(`localhost:8001/mcp`)로 `initialize` → `tools/call` `call_tool`을 직접 부르면 된다. `ObjectTools.set_properties`의 `values`는 JSON **문자열**, `instance`는 `{"refPath": ...}`이다(형식이 틀려도 에러 없이 false만 돌려줌).
  - 데이터 에셋의 구조체 배열을 `set_properties`로 통째로 다시 넣으면 FText 번역 키가 새로 생겨 번역이 끊긴다. FText 칸은 `NSLOCTEXT("", "<원래 키>", "원문")` 문자열로 넣으면 원래 키가 유지된다(키는 ko `Game.po`의 msgctxt).
  - 에디터에서 `UTexture2D::GetSizeX/Y`는 텍스처가 비동기로 준비되는 동안 임시값(정사각형)을 돌려줄 수 있다. UI 크기를 텍스처 크기에서 계산하지 말 것.
  - Live Coding 뒤 SlateInspector 스크린샷이 빈 이미지로 온다(재현됨, 2026-11-03). 화면 확인이 필요하면 Live Coding 말고 재시작.
  - 구매 메뉴(CommonUI) 버튼은 SlateInspector `Click`(좌 · 우)도, 포커스 후 `Enter`도 안 눌린다. 구매 · 되팔기 화면 시험은 사람이 한다. 메뉴는 콘솔 `ToggleShop`으로 열 수 있다.
  - `EditorPerformanceSettings`의 백그라운드 절전 속성은 Python `set_editor_property`로 못 바꾼다(노출 안 됨, 2026-11-03).
  - 블루프린트 CDO 값을 `set_properties`로 바꿔도 이미 기본값과 같던 칸(예: 0이던 회전)은 새로 스폰한 인스턴스에 안 들어간다. BP 클래스는 "네이티브 기본값과 다른 칸" 목록을 컴파일 때 만들어 그것만 복사하기 때문. CDO를 바꾼 뒤엔 BP를 컴파일(`BlueprintEditorLibrary.compile_blueprint`)하고 PIE를 새로 시작한다(2026-11-03).
  - 손 회전처럼 축이 헷갈리는 값은 화면 보고 찍지 말고, 본 위치(손 · 손가락 뿌리)를 Python으로 읽어 계산한다. 찍어 맞추기는 열 번 넘게 걸렸고 계산은 한 번에 맞았다.
  - 메시의 본 기준 자세 위치는 `unreal.AnimPoseExtensions.get_reference_pose(mesh.skeleton)` → `get_bone_pose(pose, 본, AnimPoseSpaces.WORLD)`. MCP `get_socket_transform`은 본 기준이라 절대 위치를 못 준다. 새 총 손잡이를 소총 방아쇠 본과 맞춰 계산했더니 첫 화면에서 거의 맞았다(2026-11-05).
  - 에디터 Python은 창이 최소화되면 콘솔로 못 돌린다. 에디터를 꺼도 되는 일(에셋 가져오기 · BP 값 저장)은 커맨드릿 `UnrealEditor-Cmd ... -run=pythonscript -script=...`로 돌린다(GameFeatures 에러로 종료 코드 1이 나와도 스크립트는 돈다, 로그에서 확인). MCP `StaticMeshTools.import_file`은 OBJ 재질 슬롯을 하나로 합친다.
  - 레벨을 고치는 스크립트도 커맨드릿으로 돌릴 수 있다: `unreal.EditorLoadingAndSavingUtils.load_map(...)` → 작업 → `save_current_level()`. 화면 확인은 창이 최소화돼 있어도 MCP `CaptureViewport`(captureTransform으로 카메라 지정, `annotations`는 값 0으로라도 꼭 넘김)로 된다(2026-11-05).
  - C++ 생성자 기본값(손 위치 등)은 MCP `set_properties`로 `/Script/MultiFPS.Default__클래스` CDO에 넣으면 재시작 없이 PIE에서 시험해 볼 수 있다. 정한 값은 생성자에 옮겨 적는다.
  - 재질 그래프 Python: `MaterialExpressionNoise`의 입력 이름 "Position"은 연결이 조용히 실패한다(빈 이름 ""은 됨). `connect_material_expressions`의 반환값을 꼭 확인할 것. Fresnel 속성은 `base_reflect_fraction_in`이 아니다.
  - OBJ 가져오기는 파일 좌표를 Z-up 그대로 쓰고 Y만 뒤집는다. Y-up으로 쓰면 메시가 누워서 들어온다.
  - 콘솔 `py "<파일>"`로 에디터 안 Python을 돌릴 수 있고, `unreal.register_slate_post_tick_callback`으로 여러 프레임에 걸친 순서(능력 꺼내기 → 설치될 때까지 쏘기 → 피해)를 엔진 안에서 빠르게 돌릴 수 있다. MCP로 명령을 하나씩 치면 한 번에 몇 초씩 걸려 라운드가 먼저 끝난다.
  - `WD.BotsPassive 1`은 PIE를 꺼도 에디터를 다시 켤 때까지 남는다. 테스트가 끝나면 꼭 `WD.BotsPassive 0`으로 되돌린다(안 끄고 넘겨서 사용자가 "봇이 서로 안 쏜다"를 두 번 겪음, 2026-11-03).
  - 로그 파일(`MultiFPS.log`)은 늦게 써질 때가 있다. 방금 일을 확인할 땐 MCP `LogsToolset.GetLogEntries`가 정확하다.
  - 메뉴 버튼(CommonUI)을 못 누를 때는 PIE 콘솔 `py "<파일>"`에서 `unreal.ObjectIterator(위젯 클래스)`로 위젯을 찾아 `call_method("HandleXxxClicked")`로 클릭 처리 함수를 부르면 된다. UFUNCTION이면 private여도 불린다. 메인 메뉴 → 매칭 → 로비 → 봇 추가 → 매치 시작을 이렇게 확인했다(2026-11-03).
  - 에디터 아래 콘솔 입력칸의 x 위치는 레이아웃마다 바뀐다. 위치로 찾을 땐 y(화면 맨 아래)로 찾는다.
  - Python `unreal.Rotator(0, 0, 90)`은 yaw가 아니라 다른 축이 바뀐다(시선이 하늘로 감). `unreal.Rotator(roll=, pitch=, yaw=)` 키워드로 쓴다(2026-11-03).
  - UI 재질의 Custom 노드에서 벡터 파라미터는 float3로 들어온다(`.a`를 쓰면 컴파일 실패, 로그에 "swizzle 'a' is out of bounds"). 재질을 만든 뒤 로그에서 `Failed to compile Material`을 꼭 확인한다.
  - 이미지 렌더(초상화 등)는 렌더링 커맨드릿으로 창 없이 된다: `-AllowCommandletRendering` + 빈 레벨에 SceneCapture2D → `RenderingLibrary.read_render_target`. 첫 캡처는 셰이더가 아직 없어 기본 체커 재질로 나오므로 `AutomationLibrary.finish_loading_before_screenshot()` 뒤 다시 찍는다. 씬 캡처는 후처리 노출 설정이 먹지 않아(노출 1) 조명 세기로 밝기를 맞춘다. Static 메시 액터는 움직이는 부모에 안 붙으니 Movable로. `-script=` 경로에 공백이 있으면 못 읽어 공백 없는 곳의 중계 스크립트로 돌린다(2026-11-05).
  - 봇 3인칭 모습 찍기: Python으로 봇을 내 앞에 세울 때 몸 방향만 바꾸면 AI 컨트롤러 시점이 덮어써서 `controller.set_control_rotation`도 같이, 세운 즉시 `slomo 0.0001`로 멈춘다. 그래도 라운드 흐름(구매 시간 · 라운드 끝)에 따라 봇이 벽 뒤로 가 있는 등 4번 중 2번만 제대로 찍혔다 — 가만히 선 자세만 볼 수 있고 사격 · 재장전처럼 봇이 직접 해야 하는 동작은 이 방법으로 못 본다(2026-11-05).
  - 재질 · 메시 모양은 PIE 대신 에디터 레벨에 임시 액터를 두고 `CaptureViewport`(카메라 위치 지정)로 보면 빠르다. 끝나면 지우고 레벨은 저장하지 않는다.
  - 에디터 창이 최소화되면 SlateInspector `Windows`가 빈 목록, `Snapshot`이 빈 글, 스크린샷이 실패하고 콘솔 입력칸도 못 찾는다. MCP 자체(속성 · 저장 · PIE 켜고 끄기)는 된다(2026-11-03).
  - MCP `save_assets`는 PIE가 도는 동안 모든 에셋에 "Asset does not exist"로 실패한다. PIE를 끄고 저장한다.
  - Python으로 넣은 FText(`set_editor_property("display_name", "...")`)에는 번역 키가 없어 GatherText에 안 잡힌다. MCP `set_properties`에 `NSLOCTEXT("WDWeapon", "Key", "글")` 문자열을 주면 키가 붙는다.
  - 라운드가 빨리 넘어가서 콘솔로 순서대로 시험하기 어려운 상태(구매 시간 · 팀 이동 · 라운드 끝)는 그 상태를 바로 만드는 치트(`WDEnemyFog`, `WDNearsight`)를 먼저 만드는 편이 빠르다.
  - 에디터가 뒤에 있으면 3fps쯤으로 돌아, MCP 콘솔 명령 하나(10초 안팎) 사이에 봇이 폭탄을 설치 · 해체해 라운드가 끝난다(`WD.BotsPassive`는 쏘지만 않음). 능력 모양 시험은 PIE 전에 Python으로 게임 모드 CDO의 `bot_fill_team_size`를 0으로(저장 안 함, 끝나면 되돌림) 봇 없이 띄우고, 명령 순서는 에디터 Python `register_slate_post_tick_callback`으로 초 단위로 실행하면 어긋나지 않는다(2026-11-03).
  - `SelectSlot N`을 이미 든 슬롯에 다시 보내면 이전 무기로 돌아간다. 엔진 `Summon`으로 만든 능력 액터는 초기화(`Init` · 끝 시각)가 없어 바로 사라진다. 엔진 `Pause`는 늦게 걸려 순서가 꼬인다 — 멈춤은 `slomo 0.0001`.
  - Git Bash에서 `/Game/...` 인자는 `C:/Program Files/Git/Game/...`로 바뀐다. `MSYS_NO_PATHCONV=1`을 켠다.
  - Python `EditorAssetLibrary.delete_asset`은 git이 추적하는 uasset에 True를 돌려줘도 파일이 디스크에 남았다(추적 안 되는 파일은 지워짐). 지운 뒤 `git status`로 확인하고 남았으면 `git rm`(2026-11-04).
  - MCP `editor_toolset ... AssetTools`(창 없이 됨): `find_assets` · `get_referencers` · `exists`는 PIE 중엔 모든 에셋이 없다고 답한다 — PIE를 끄고 부를 것. `delete`는 true를 돌려주고도 에셋이 그대로 남는 경우가 있어 `exists`로 다시 확인한다. 창이 최소화되면 `CaptureEditorImage` · Slate 스크린샷 · 콘솔 입력이 모두 안 되지만, `ObjectTools.get_properties`/`set_properties`와 에셋 조회는 된다(2026-11-04).
  - 효과 고르기: Realistic Starter VFX의 `P_Steam_A`는 크기를 키워도 거의 안 보이고, `P_Explosion_Smoke`는 흙먼지 구름으로 잘 보인다. 붙여 둔 Cascade 컴포넌트를 `Deactivate`하면 떠 있던 입자까지 바로 사라지는 듯해 짧은 분출은 `SpawnEmitterAtLocation` 한 번으로 낸다. 효과는 이름 말고 화면으로 골라야 한다.
  - UMG 글의 말줄임(`SetTextOverflowPolicy`)은 잘림 영역 기준이라 글 위젯에 `ClipToBounds`를 같이 켜야 동작한다(`WDUIStyle::ClipWithEllipsis`). 버튼 안이면 버튼 슬롯도 `HAlign_Fill`이어야 남은 너비로 줄어든다. 여러 줄 말줄임은 칸 높이가 줄 높이의 배수보다 조금이라도 작으면 한 줄 앞에서 잘리고, 한글 14pt 한 줄은 약 27px.
  - SlateInspector `Click` · `PressKey`(Enter · Space · 게임패드)로는 구매 메뉴 UButton이 안 눌렸다. 같은 서버 경로를 부르는 치트(`WDBuy`)로 시험하고, 짧은 구매 시간은 메뉴가 켜진 걸 본 순간 `slomo 0.02`로 늘린다(끝나면 `slomo 1`).
  - 물리 재질: 머티리얼 인스턴스의 `phys_material`만 넣으면 무시된다. `override_phys_material`도 켜야 한다. 표면 이름 ini 섹션은 `[/Script/Engine.PhysicsSettings]`(PhysicsCore 아님). 파이썬은 이름 붙인 표면(SurfaceType1~)을 열거 값으로도 맵 키로도 못 쓰니 C++ 에디터 도우미를 둔다. 파이썬 `line_trace_single` 결과로는 물리 재질을 확인할 수 없었다(항상 None). 확인은 C++ 치트(`WDSurface`)로 한다(2026-11-05).
  - C++ 생성자(`ConstructorHelpers`)가 찾는 에셋은 시작 때 불려 루트가 된다. 그 에셋(재질)을 파이썬으로 다시 만들면(`delete_all_material_expressions`) 커맨드릿이 `!IsRooted` 단언으로 멈춘다. 스크립트로 만드는 에셋은 BP에 넣고 생성자에서 찾지 않는다(2026-11-05).
  - PIE 콘솔 `py "<파일>"`로 PIE 월드에 효과를 띄워 비교할 수 있다(`get_game_world()`, 카메라 앞 300cm). 경로를 sed로 스크립트에 넣으면 역슬래시가 깨진다. 스크립트 옆 파일을 `__file__` 기준으로 읽는다.
  - 재질을 바꾼 직후의 스크린샷은 셰이더가 비동기로 컴파일되는 중이라 재질이 아예 안 보일 수 있다(오류도 없음). "안 보인다"고 판단하기 전에 30초쯤 기다린다(2026-11-05, 먼지 재질에서 헛디버깅).
  - 파이썬으로 나이아가라 시스템을 새로 만들 수 없다. 넓은 대기 효과(먼지 등)는 큰 상자에 시선을 따라 샘플링하는 커스텀 HLSL 재질로 만든다(`Tools/Map/place_dust.py`).
  - MCP `load_level`은 에디터가 막 켜진 직후나 PIE 중에는 조용히 실패하거나 "level does not exist"라고 답한다. PIE를 끄고 다시 부른다.
  - `build_warden_assets.py`를 에디터 콘솔에서 다시 돌리면 `MaterialEditingLibrary.delete_all_material_expressions`(M_TacticalGear 다시 만들기)에서 `!IsRooted()`로 에디터가 죽었다. 이미 있는 재질을 지우고 다시 만드는 스크립트 전체를 돌리지 말고, 바꿀 부분만 작은 스크립트로 돌린다(예: `build_barricade_kit.py`, 2026-11-06).
  - UE Python `unreal.Rotator(a, b, c)` 위치 인자는 (roll, pitch, yaw) 순서다. `Rotator(0, 0, 90)`은 yaw 90. 늘 이름(`roll=`, `pitch=`, `yaw=`)으로 넣는다(2026-11-06).
  - 손에 든 장치 위치 맞추기: PIE 중 게임 월드의 능력 액터를 찾아 `FirstPersonDeviceMesh`의 상대 위치 · 회전 · 크기를 Python으로 바로 바꾸고 SlateInspector `Screenshot`(결과 `returnValue.data`가 base64 PNG)으로 보며 맞춘다. CDO를 바꿔도 이미 생긴 무기에는 안 들어간다. 정한 값은 빌드 스크립트에 옮긴다(2026-11-06).
  - 스켈레탈 메시 소켓: UE Python `SkeletalMeshSocket`의 `socket_name` 등이 읽기 전용이라 파이썬으로 소켓을 못 만든다. MCP `SkeletalMeshTools.add_socket` → `set_socket_transform`(본 기준)으로 넣고 `AssetTools.save_assets`. 무기 팩 메시 루트 본은 기준 자세가 돌아가 있다(`Root_Bone1` 요 90, `b_gun_Root` 롤 90 · KA47은 요 −90 롤 90) — 메시 공간 값을 그대로 넣으면 손이 엉뚱한 데 간다. 본 변환은 `AnimPoseExtensions.get_bone_pose(..., WORLD)`로 읽어 `목표 × 본⁻¹`(2026-11-06). 파이썬으로 `relative_location` · `relative_rotation`을 바꾸면 화면엔 바로 보이지만 패키지가 변경됨으로 안 잡혀 `save_assets`가 true를 돌려주고도 안 씀 — 저장 전엔 MCP `set_socket_transform`으로 다시 넣고 `git status`로 파일이 바뀌었는지 확인.
  - 손 자세를 회전값 찍어 맞추기로 잡지 말 것: 왼손 소켓 회전을 롤 · 피치로 여러 번 돌려 봐도 손가락 모양(클립에서 옴)과 안 맞아 엄지가 뚫거나 손이 떠서 사용자가 "총 잡는 법 모르냐"고 함. 손가락을 주는 클립의 손목 회전을 코드로 재서(`WD.LogClipLeftGrip`) 쓰니 한 번에 맞았고 높이만 고치면 됐음. 손 · 무기 자세는 원본 애니메이션 값부터 재고 시작(2026-11-06).
  - 메시 본 기준 자세는 `AnimPoseExtensions.get_reference_pose(mesh.skeleton)`(스켈레톤 것)을 믿지 말 것: 저격총은 스켈레톤 루트가 회전 0인데 메시 루트는 요 90이라 소켓이 총 옆으로 갔음. 게임이 쓰는 값은 시뮬레이트 중 `comp.get_socket_transform(본, RTS_COMPONENT)`로 잼(2026-11-06).
  - UE 파이썬 `Vector`/`Transform` 연산자(`-v`, `a * b`)가 원본을 바꾸는 일이 있었음(칼 계산에서 회전 중심 부호가 뒤집힘). 성분으로 새 값을 만들고 `Transform.multiply`를 쓸 것.
  - `EditDefaultsOnly` 속성(`Grip` 등)은 파이썬으로 실행 중 인스턴스에 못 넣음. CDO에 넣고 시뮬레이트를 새로 켜서 비교.
  - 시뮬레이트(PIE `bSimulate`)는 플레이어가 없어 `OnlyOwnerSee` · `OwnerNoSee`가 안 먹는다(1인칭 팔 · 무기가 몸에 겹쳐 그려짐). 또 `CaptureViewport`로 에디터 뷰포트 밖 시점을 찍으면 캐릭터가 렌더된 적 없어 애님이 안 돌아 맨손 기준 자세나 안 보이는 몸이 찍힌다 — 찍을 캐릭터는 `VisibilityBasedAnimTickOption`을 `AlwaysTickPoseAndRefreshBones`로(2026-11-06). 카메라를 순간이동해 바로 찍으면 이전 시점의 가림 판정이 남아 가까운 몸 · 무기가 그림자만 남고 빠진다 — `SetCameraTransform` 후 몇 초(에디터가 뒤에 있으면 3fps) 기다려 찍는다. 소켓 `relative_location` · `relative_rotation`은 파이썬으로 바로 써지고(이름만 읽기 전용) 시뮬레이트 중에 바로 반영돼, 그립 공간 값을 본 기준으로 바꿔 넣는 스크립트로 빠르게 맞출 수 있었다.
  - PIE 1인칭 화면은 MCP `CaptureEditorImage`(에디터 창 전체, 1280×709로 옴)로 찍어 뷰포트 부분(약 x173 y93 897×344)만 잘라 본다. `CaptureViewport`는 에디터 카메라라 1인칭이 안 보인다. PIE를 끄지 않고 `StartPIE`를 또 부르면 앞 판이 이어져 라운드가 넘어가 있다 — 찍고 나면 `StopPIE`(2026-11-06).
  - 1인칭 리그에는 팔도 달려 있어 리그를 쥔 손 중심으로 크게 돌리면(휘두르기 · 살펴보기) 어깨 · 소매가 화면을 쓸고 지나간다. 동작 회전 중심(`FWDFirstPersonMotion::Pivot`)을 어깨 근처로, 각도는 팔뚝으로 할 만큼만. 칼날 방향 맞추려고 칼과 손을 그립 점 중심으로 같이 60° 숙였더니 손목이 꺾여 "손이 반대로 꺾였다"는 말을 들음 — 손은 총 쥘 때 같은 주먹 그대로, 팔뚝 회전(롤)과 칼만 주먹 안에서 조금 숙이기로 바꿈(2026-11-06).
  - 그 뒤에도 "손목이 180도 꺾였다"는 지적: 1인칭 화면 정면에서만 보고 넘겨서 손바닥이 바깥을 보는 걸 놓쳤음. 손 · 팔 자세는 진열 맵 1인칭 줄을 옆 · 앞에서 찍어(손등이 바깥, 손목이 팔뚝과 일직선인지) 확인할 것(2026-11-06).
  - 모듈 외형으로 몸 메시를 숨긴 뒤 봇 3인칭 자세가 모두 팔 내린 기준 자세로 굳었는데, 진열 맵 요원 줄(정지 자세)에서는 못 알아봄. 숨긴 리더 메시는 `AlwaysTickPose`면 뼈를 갱신하지 않는다. 메시를 숨기거나 리더 포즈를 쓰면 PIE에서 움직이는 봇을 보고, 숫자로는 손-가슴 거리(무기 들면 앞 20cm 이상)로 판별(2026-11-06).
  - 손 · 팔 비틀림은 눈대중 말고 숫자로: 팔 IK에서 손-아래팔 비틀림 각도를 로그로 찍어 총(약 -50도)과 비교하니 칼이 -130도라 바로 원인이 보였음. 무기를 뒤집는 동작을 리그(팔째) 롤로 만들면 어깨부터 팔이 돌아 보인다 — 손 중심 회전 + 팔뚝 트위스트 뼈로(2026-11-06).
  - 실험으로 PIE 중 컴포넌트를 파이썬 `destroy_component`로 지우면 캐릭터가 들고 있던 포인터로 접근해 에디터가 죽는다. 상태를 바꾸는 실험 대신 값을 읽어 비교할 것(2026-11-06).
  - 파이썬 `set_editor_property`로 넣은 FText는 키 없는 FromString이라 GatherText에 안 잡힌다(디테일 패널에 SlateInspector로 쳐 넣어도 마찬가지). `unreal.TextLibrary.edit_text_property_source_string(객체, "속성이름", "글")`을 쓰면 번역 키가 붙는다(2026-11-06).

## 같이 일하는 방법

- **AI에게 맡김**: 시스템 설계와 코드, 서버 로직 검증, 데이터 편집, 번역, 문서.
- **사람이 확인함**: 화면 모양, 소리, 손맛, 실제 키 조작. 각 작업 보고의 "미검증" 항목이 사람이 볼 목록이다.
- **화면 확인이 필요한 작업 중에는 에디터 창을 최소화하지 않는다** (다른 창 뒤에 있는 것은 괜찮다).
- **피드백은 숫자나 비교로 주면 바로 반영된다**: 예: "폭탄이 두 배 커", "발소리가 너무 멀리 들려".
- **방향을 바꿀 때는 작업 중에라도 바로 말한다**: 예: "구매는 총이랑 방어구만". 바로 되돌리고 반영한다.

# MultiFPS

UE 5.8 C++ 멀티플레이 5대5 라운드제 전술 FPS(발로란트식: 구매 시간 · 라운드 · 스파이크 설치/해체 · 요원 스킬). WarDogs(`../Unreal_Project_WarDogs`)를 복사해 시작함 — 클래스 접두사 `WD`는 그대로. 코드 `MultiFPS/Source/MultiFPS`, 게임 클래스를 모르는 재사용 플러그인 `MultiFPS/Plugins/`(사격 판정 · 전술 핑, 각 README), 할 일 · 진행 상황 `Docs/DevelopmentPlan.md` (짧은 체크리스트: 항목당 한 줄, 남은 것은 하위 `[ ]`, 사람이 볼 것은 **확인:**), 구현 상세 `Docs/ImplementationNotes.md` (같은 항목 이름). 작업 끝나면 둘 다 갱신. AI가 잘하는 것 · 못하는 것 `Docs/AIWorkNotes.md` (새로 알게 되면 덧붙임).

## 규칙
- 답변은 한국어.
- 코드 주석도 한국어(UTF-8). 이름만 봐도 아는 내용은 쓰지 않고, 이유 · 제약 · 단위 · 숨은 동작만 짧게.
- 커밋: 제목 `영역: 내용` (한국어), 본문 글머리표, `Co-Authored-By` 트레일러. 푸시는 사용자가 함(코드 커밋은 쌓아도 됨, 에셋처럼 푸시가 무거워질 때만 대기). 에셋은 LFS 없이 ~200MB 단위로 나눠 커밋.
- 경고도 에러로 빌드됨: 이름 가림(C4458/C4459) 주의 — `WDUIStyle` 네임스페이스의 `Text`, `Row`, `Panel`, `Button`, `Money`, `UWidget::Slot` 등과 겹치는 이름 금지.
- 화면 확인은 MCP 스크린샷으로 에디터만. OS 전체 화면 캡처 · 외부 프로그램 실행 금지.
- 발로란트의 요원 이름 · 스킬 디자인 · 맵 · 로고는 그대로 쓰지 않음(자체 디자인).

## 빌드
- 에디터 켜진 상태 컴파일 확인 (Live Coding 때문에 에디터 타깃 불가):
  PowerShell `& "C:\Program Files\Epic Games\UE_5.8\Engine\Build\BatchFiles\Build.bat" MultiFPS Win64 Development "-Project=C:\Users\minjunekim\Documents\Unreal Projects\Unreal_Project_MultiFPS\MultiFPS\MultiFPS.uproject" -WaitMutex | Select-String -Pattern "error|warning C|Result:"` (경로에 공백이 있어 Git Bash로 부르면 깨짐)
- 에디터 꺼진 상태 전체 빌드: 위 명령에서 `MultiFPS` 대신 `MultiFPSEditor`.
- 빌드 출력은 항상 grep으로 걸러서 볼 것.

## 다국어
- 화면 글은 `LOCTEXT`/`NSLOCTEXT`로만 (FString 직접 표시 금지, 번역 안 할 건 `FText::AsCultureInvariant`).
- 글 추가 · 변경 후: `MultiFPS` 폴더에서 `UnrealEditor-Cmd.exe "<uproject>" -run=GatherText "-config=Config/Localization/Game.ini" -unattended -nopause` → `Content/Localization/Game/ko/Game.po`의 빈 `msgstr` 번역 → 같은 명령 다시 실행(.locres 생성). 끝나면 UnrealEditor-Cmd 남았는지 확인.
- PIE는 기본 한국어(`DefaultEditorPerProjectUserSettings.ini` PreviewGameLanguage). 바꿔 보기: PIE 콘솔 `Language ko` / `Language en`.

## 에디터 · MCP (http://localhost:8001/mcp)
- WarDogs 에디터는 8000, 이 프로젝트는 8001이라 둘 다 켜도 됨.
- 재시작(사용자 허락됨): 저장 → 에디터 종료 → 전체 빌드 → PowerShell `Start-Process UnrealEditor.exe "<uproject>"` → MCP initialize 200 될 때까지 대기.
- PIE 콘솔: SlateInspector Snapshot으로 "Cmd" 텍스트박스 찾아 Click → Type(submit). UButton은 합성 클릭 안 됨, 포커스 후 Enter.
- 로그 `MultiFPS/Saved/Logs/MultiFPS.log` — 통째로 읽지 말고 grep / tail.
- 치트(WarDogs에서 물려받음): `WDDamageSelf`, `WDAddMoney`, `WDForceTeam N`, `WDShoot [이름] [1=머리]`, `WDGiveWeapon 이름 [병사]`, 구매 경로로 사기 `WDBuy 이름`, 조준 켜기/끄기 `WDAim 1|0`(구매 시간엔 안 됨), 탄 N발 남기고 재장전 `WDReload [탄]`(서버), 폭탄 자세만 `WDBombPose 0|1|2 [이름]`(없음 · 설치 · 해체, 이름 없으면 나), 병사를 밖에서 보기 `WDWatch [각도] [이름]`(0=정면, 내 3인칭 확인용) · `WDUnwatch`, `WDEndMatch [팀|-1]`, 폭탄 `WDGiveBomb` · `WDGoToBombSite [A|B]` · `WDBombAction [이름]`(설치·해체 시작, 이름 주면 그 병사를 자리로 옮겨 시작), 라운드마다 전투 N초 뒤 폭탄 든 병사 죽이기 `WDKillCarrier N`(0=끔), 라운드마다 전투 N초 뒤 명령 `WDRoundExec N 명령`(명령은 줄 끝까지, 음수=지움), 연습장 메뉴 요청 `WDPractice N`(0 선 표적 · 1 움직이는 표적 · 2 적 봇 · 3 봇 모두 제거 · 4 폭탄), 지점에 내 핑 `WDPingSite [A|B]`, 봇 난이도 `WDBotSkill Easy|Normal|Hard|Expert`(URL `?BotSkill=`), 능력 가득 `WDFillAbilities [1=봇도]`, 요원 바꾸기 `WDAgent 이름`, 내 자리에 적 짙은 안개 `WDEnemyFog`, 내 앞에 섬광탄 `WDFlashbang [거리] [각도]`, 내 앞 땅에 폭탄 폭발 연출만 `WDBombBlast [거리]`, 시야 좁힘 `WDNearsight [초]`, F1 능력 설명 켜기/끄기 `WDAbilityHelp 1|0`, 옮기기 `WDTeleport X Y Z [이름]`(서버), 번개 연출 보기 `WDLightning [초]`, 표면 · 관통 배율 `WDSurface [1=발밑]`, 슬롯 선택 `SelectSlot N`(0~7 = 1·2·3·4·C·Q·E·X), 방아쇠 당기기 `WDFire [초]`(능력 투척 확인용). 봇이 쏘지 않게 `ServerExec WD.BotsPassive 1`. 클라이언트 자동 사격 `WDAutoShoot 초 간격`, 헤드리스 클라이언트가 서버에 붙은 뒤 명령 `-WDClientExec="명령, ..." -WDClientExecDelay=초`, 서버 지연 보상 집계 `wd.LagComp.Stats [reset]`. 디버그 통계 `ToggleDebugStats`(F3). 에디터 Cmd 창은 PIE 클라이언트에서 실행되므로 `EnableCheats` 먼저, 서버 쪽 치트는 `ServerExec ...`. 작은 코드 수정은 PIE 콘솔 `LiveCoding.Compile`.

## Compact instructions
압축 시 유지: 진행 중 작업과 남은 단계, 수정한 파일 목록, 미검증 항목, 사용자 결정 사항. 빌드 로그 · 도구 출력 원문은 버림.

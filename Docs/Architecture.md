# MultiFPS 개발 구조

UE 5.8 C++ 멀티플레이 5대5 라운드제 전술 FPS. 이 문서는 **구조**(무엇이 어디 있고 어떻게 엮이는지)만 다룬다.

| 문서 | 내용 |
|---|---|
| `Docs/Architecture.md` (이 문서) | 시스템 구조, 흐름, 확장 방법 |
| `Docs/DevelopmentPlan.md` | 할 일 · 진행 상황 체크리스트 |
| `Docs/ImplementationNotes.md` | 항목별 구현 상세 · 수치 · 시험 기록 |
| `Docs/AIWorkNotes.md` | AI와 일하는 방법, 알게 된 함정 |
| `CLAUDE.md` | 빌드 · 규칙 · 치트 명령 |

구조가 바뀌는 작업(새 시스템, 클래스 역할 변경, 흐름 변경)을 하면 이 문서도 같이 고친다.

---

## 1. 한눈에 보기

- **엔진 · 언어:** UE 5.8, C++ 한 모듈(`MultiFPS/Source/MultiFPS`). 클래스 접두사 `WD`(WarDogs에서 시작한 흔적).
- **게임:** 5대5, 13승 선승(12라운드마다 공수 교대, 연장은 2승 차). 라운드마다 구매 → 교전 → 폭탄 설치 · 해체.
- **요원 3명:** 볼트(돌파 · Entry), 아틀라스(전략 · Strategist), 워든(수호 · Guardian). 능력은 판타지가 아닌 현대 전술 장비.
- **네트워크:** 리슨 서버, LAN 세션(OnlineSubsystemNull) 또는 주소 직접 접속. 판정은 서버, 사격은 클라이언트 예측 + 서버 확인.
- **능력 시스템:** GAS(Gameplay Ability System). ASC는 PlayerState에 있다.

### 전체 구조

```mermaid
flowchart TB
    subgraph Server["서버 전용"]
        GM["AWDGameMode<br/>라운드 · 경제 · 요원 · 봇"]
        LGM["AWDLobbyGameMode<br/>방장 · 팀 · 맵 선택"]
        Bot["AWDBotController<br/>봇 AI"]
    end
    subgraph Replicated["복제되는 상태"]
        GS["AWDGameState<br/>라운드 · 점수 · 폭탄 · 요원 명단"]
        PS["AWDPlayerState<br/>팀 · 요원 · 돈 · 전적<br/>+ ASC · 체력/방어구"]
        Char["AWDCharacter<br/>몸 · 1인칭 · 외형"]
        Equip["UWDEquipmentComponent<br/>슬롯별 무기"]
        Weapon["AWDWeapon<br/>총 · 투척 · 능력 장치"]
        Bomb["AWDBomb"]
    end
    subgraph Client["클라이언트"]
        PC["AWDPlayerController<br/>입력 · 서버 RPC · 채팅/핑"]
        HUD["AWDHUD → UWDPlayerHUDWidget<br/>HUD 요소 20개"]
        Menus["메뉴 위젯<br/>요원 선택 · 구매 · 설정"]
        Stage["AWDMenuStage<br/>메뉴 · 로비 · 결과 무대"]
    end
    Data[("데이터 · 설정<br/>DA_Agent_* · DA_WeaponCatalog<br/>UWD*Settings")]

    GM -->|"쓰기"| GS
    GM -->|"쓰기"| PS
    GM --> Bot
    Bot -->|"빙의"| Char
    PC -->|"빙의"| Char
    PS -.->|"아바타"| Char
    Char --> Equip --> Weapon
    GS --> Bomb
    PC -->|"Server RPC"| GM
    GS -->|"이벤트(OnPhaseChanged 등)"| HUD
    PS -->|"이벤트"| HUD
    GS --> Stage
    Data --> GM
    Data --> Char
```

### 폴더 지도 (`Source/MultiFPS`)

| 폴더 | 헤더 수 | 맡은 일 |
|---|---|---|
| `Game/` | 17 | 게임 모드 · 상태(매치 · 로비 · 메인 메뉴), 라운드 · 경제 · 폭탄, 맵 설정, 메뉴 무대 |
| `Player/` | 7 | 플레이어 컨트롤러 · 상태(매치 · 로비), 카메라, 치트, 섬광 효과 |
| `Character/` | 15 | 캐릭터, 이동, 1인칭 · 3인칭 애니메이션, 외형, 요원 데이터 · 명단 |
| `Weapon/` | 34 | 무기 · 장비, 사격 어빌리티, 판정 · 관통, 투사체, 요원 능력 장치, 구역 효과 |
| `AbilitySystem/` | 5 | 속성(체력 · 방어구), 게임플레이 이펙트(피해 · 치유 · 실명), 태그 |
| `UI/` | 27 | HUD와 HUD 요소, 메뉴 화면, 로딩 화면, 아나운서, 공통 스타일 |
| `AI/` | 1 | 봇 컨트롤러(.cpp 4개로 나눔) |
| `Comms/` | 5 | 채팅, 핑 |
| `Input/` | 3 | Enhanced Input 설정 · 키 재지정 |
| `Online/` | 1 | LAN 세션 찾기 · 참가 |
| `Progression/` | 2 | 레벨 · XP 프로필(로컬 저장) |
| `Settings/` | 1 | 사용자 설정(감도 · 시야각 · 음량 · 렌더 배율) |
| `Audio/` | 1 | 음량 분류 설정 |

---

## 2. 시스템별 정리

### 2.1 매치 흐름 (`Game/`, `Player/`)

| 클래스 | 부모 | 역할 |
|---|---|---|
| `AWDGameMode` | AGameMode | 서버 전용 매치 · 라운드 상태 기계. 팀, 봇, 경제, 구매, 요원 배정, 폭탄 콜백, 항복 투표. `.cpp`를 `_Agents` · `_Bots` · `_Economy` · `_Surrender`로 나눔 |
| `AWDGameState` | AGameState | 복제되는 매치 상태: 라운드(`FWDRoundInfo`), 점수, 라운드 기록, 요원 명단, 폭탄, 무기 카탈로그. UI가 듣는 이벤트를 가짐 |
| `AWDLobbyGameMode` / `AWDLobbyGameState` | AGameModeBase / AGameStateBase | 로비: 방장, 맵 선택, 팀 · 봇, 가득 차면 카운트다운 후 매치로 이동 |
| `AWDMainMenuGameMode` | AGameModeBase | 폰 없는 메인 메뉴 |
| `AWDPlayerController` / `AWDLobbyPlayerController` | APlayerController | 입력, 서버 RPC(구매 · 요원 선택 · 폭탄 · 팀 이동 …), 화면 요청 이벤트 |
| `AWDPlayerState` / `AWDLobbyPlayerState` | APlayerState | 팀 · 요원 · 돈 · 궁극기 점수 · 전적 · 레벨. 매치 쪽은 ASC도 가짐 |
| `UWDGameInstance` | UGameInstance | 네트워크 · 이동 실패를 받아 메뉴에 오류 글로 넘김 |
| `AWDBomb` / `AWDBombSite` | AActor | 폭탄(운반 · 떨굼 · 설치 · 해체 · 폭발), 설치 구역 A/B |
| `AWDMenuStage` | AActor | 클라이언트마다 따로 세우는 캐릭터 무대. 메인 메뉴(`Showroom`) · 로비(`Lobby`) · 결과(`Victory`, 요원 선택 배경 겸용) |

**모드:** `EWDMatchMode` — `Normal`(사람이 두 팀, 방장이 봇 추가) / `Bots`(사람은 모두 한 팀, 봇이 나머지). URL 옵션 `Mode`, `Bots0` · `Bots1`.

**규칙 프리셋:** `FWDRoundRules`(라운드 수 · 시간 · 돈)를 `RulesPresets`에 이름으로 두고 URL `?Rules=`로 고른다. 실제 값은 `BP_GameMode`에 있다.

### 2.2 캐릭터 · 외형 (`Character/`)

| 클래스 | 역할 |
|---|---|
| `AWDCharacter` | 폰. GAS 아바타, 장비, 1인칭 리그, 외형, 죽음 · 버프 상태 |
| `UWDCharacterMovementComponent` | 이동(무기별 이동 속도 배율 등) |
| `UWDCharacterAnimInstance` + `UWDThirdPersonAnimSet` | 3인칭 애니메이션. 무기별 클립 세트는 데이터 에셋 `DA_ThirdPersonAnims_*` |
| `UWDFirstPersonAnimComponent` · `UWDFirstPersonArmsAnimInstance` | 1인칭 팔 IK · 흔들림 · 키 동작(꺼내기 · 살펴보기 · 베기) |
| `UWDFootstepComponent` · `UWDHealCueComponent` · `UWDSurgeCueComponent` | 발소리, 치유 · 강화 표시 |
| `UWDAgentDefinition` | 요원 데이터: 이름 · 역할 · 초상화 · 외형 · 능력 목록 |
| `UWDAgentSettings` | 요원 명단(화면 순서)과 기본 요원. 매치 · 로비 · 메뉴 무대가 같은 명단을 씀 |

**캐릭터 구성:**

```mermaid
flowchart LR
    C["AWDCharacter"] --> M3["Mesh (3인칭 몸)<br/>외형이 있으면 숨기고 부위가 따라 그림"]
    M3 --> Parts["외형 부위들<br/>머리 · 팔 · 셔츠 · 바지 · 조끼 …<br/>+ 모자(머리 뼈)"]
    C --> Cam["FirstPersonCamera"]
    C --> Rig["FirstPersonRig"]
    Rig --> Arms["FirstPersonMesh (팔)"]
    Arms --> Sleeves["FirstPersonSleeves (소매)"]
    C --> Eq["Equipment"]
    C --> FPA["FirstPersonAnim"]
    C --> Etc["Footsteps · HealCue · SurgeCue<br/>DeathCamera"]
```

**외형(`FWDAgentAppearance`):** `BodyParts`(같은 스켈레톤 메시 목록) + `Headwear`(모자) + 부위 색 4개(`SkinTone` · `TopColor` · `BottomColor` · `GearColor`, RGB = 평균 색, A = 섞는 정도). `AWDCharacter::ApplyAppearance`가 부위를 붙이고 머티리얼 인스턴스(MID)로 색을 넣는다. 1인칭 팔 · 소매에도 같은 색이 들어간다. 데디 서버에선 만들지 않는다.

### 2.3 무기 · 사격 (`Weapon/`)

| 무리 | 클래스 |
|---|---|
| 기본 | `AWDWeapon`(모든 손에 드는 것의 부모: 스탯 · 슬롯 · 탄약 · 사격 어빌리티 · 자세) |
| 투척 | `AWDProjectileWeapon` → `AWDWeapon_Grenade` |
| 폭탄 | `AWDBombWeapon` |
| 능력 장치 | `AWDDeviceWeapon` → 대시 · 발판 · 치유 · 바리게이트 · 소생 · 스캔 · 연막 잠행 · 안개 등 (`WDAgentDevices.h`, `WDAtlasDevices.h`) |
| 사격 어빌리티 | `UWDGameplayAbility_FireWeapon`(+Alt), `_LaunchProjectile`(+Alt), `_UseDevice`(+Alt, AtOnce), `_Reload` |
| 장비 · 상점 | `UWDEquipmentComponent`(슬롯별 무기, 복제), `UWDLoadout`(기본 지급), `UWDWeaponCatalog`(상점 품목 · 방어구), `AWDWeaponPickup`(떨군 무기) |
| 판정 | `WDWeaponHits`(관통 추적 · 피해 적용), `UWDLagCompensation`(쏜 사람 핑만큼 되감기), `WDExplosion`(범위 피해) |
| 투사체 · 구역 | `AWDProjectile` 계열(폭발 · 섬광 · 근시 · 둔화 · 연막), `AWDFogZone` · `AWDSlowZone` · `AWDShieldWall` · `AWDLaunchPad` + 각 월드 서브시스템 |
| 연출 | `UWDShotEffects`(탄도 · 다른 클라이언트 사격 재생), `AWDTracer`, `AWDShellCasing`, `AWDFlashBurst` |

**슬롯(`EWDWeaponSlot`):** 1 주무기 · 2 보조무기 · 3 근접 · 4 폭탄 · C 능력1 · Q 능력2 · E 시그니처(라운드마다 무료) · X 궁극기. 칼은 따로 클래스가 없고 근접 슬롯의 `AWDWeapon` BP다.

**관통 · 표면:** 총알은 벽을 최대 3장까지 뚫는다. 무기의 `PenetrationDepth`에 표면별 배율(`UWDSurfaceSettings`: 콘크리트 · 석고 · 나무 · 금속 · 모래주머니 · 흙)을 곱한다. 설치형 바리게이트는 `ImpenetrableTag`로 막는다.

### 2.4 요원 · 능력 (GAS) (`AbilitySystem/`, `Character/WDAgentDefinition.h`)

- **ASC 위치:** `AWDPlayerState`. 죽고 다시 살아나도 속성 · 능력이 유지된다. `AWDCharacter`는 아바타.
- **속성(`UWDAttributeSet`):** Health · MaxHealth · Armor · MaxArmor(복제), IncomingDamage(서버 전용 메타 속성). 피해는 방어구부터 깎고 체력으로 넘어간다.
- **이펙트:** `UWDGameplayEffect_Damage`(SetByCaller 피해), `_Heal`(지속 치유), `_Blinded`(섬광).
- **태그(`WDGameplayTags`):** `Ability.Weapon.Fire` · `.Reload` · `.Launch` · `.Use`, `State.Reloading` · `State.Blinded` · `State.Healing`.
- **능력 = 장치 무기:** 요원 능력은 슬롯 C/Q/E/X에 들어가는 `AWDWeapon`이다. 충전 수는 그 무기의 탄창(`MagazineSize`가 최대).
- **`FWDAgentAbility`:** `WeaponClass`, `ChargesPerRound`(라운드 시작 때 무료로 채우는 수), `Price`(한 번 충전 값, 0이면 못 삼), `RechargeTime`(시간 충전), `UltimateCost`(궁극기 점수).
- **궁극기:** `AWDPlayerState::UltimatePoints`(복제), `AWDGameMode::AddUltimatePoints`로 쌓인다.

| 요원 | 역할 | 능력(BP) |
|---|---|---|
| 볼트 (`DA_Agent_Entry`) | 돌파 | 섬광탄, 돌파 대시, 가스 발판, 아드레날린 |
| 아틀라스 (`DA_Agent_Strategist`) | 전략 | 연막 투하, 연막 잠행, 최루탄, 재머 |
| 워든 (`DA_Agent_Guardian`) | 수호 | 바리게이트, 구급상자, 철조망, 제세동기 |

### 2.5 봇 AI (`AI/`)

`AWDBotController`(AAIController) 한 클래스를 `.cpp` 4개(본체 · `_Abilities` · `_Combat` · `_Movement`)로 나눴다. 비헤이비어 트리가 아니라 타이머로 도는 `Think()`이며, 표적이 있으면 더 짧은 간격(`CombatThinkInterval`)으로 생각한다. AI Perception으로 적을 찾고, 구매 시간엔 무기를 사며(`BuyWeapons`), 능력을 쓰고, 폭탄 단계에 반응한다. 봇은 매치마다 새로 만든다(맵 이동 때 데려가지 않음). 시험 때 봇이 쏘지 않게 하려면 `ServerExec WD.BotsPassive 1`.

### 2.6 UI (`UI/`)

```mermaid
flowchart TB
    LH["AWDLayoutHUD"] --> H["AWDHUD (매치)"]
    LH --> MH["AWDMenuHUD"]
    MH --> MMH["AWDMainMenuHUD"]
    MH --> LBH["AWDLobbyHUD"]
    H --> Root["UWDPlayerHUDWidget"]
    H --> Ann["UWDRoundAnnouncer<br/>라운드 알림 소리"]
    Root --> E["HUD 요소 (UWDHUDElementWidget)<br/>요소마다 겉 상자(Overlay)로 감쌈"]
    H --> Layout["UWDGameLayout (CommonUI 층)"]
    Layout --> Menu["메뉴 (UWDMenuWidget)<br/>요원 선택 · 구매 · 게임 메뉴 · 설정 · 채팅 · 지도"]
```

**HUD 요소 20개**(그리는 순서 = 겹침 순서): 스코프 · 근시 · 치유 화면 · 강화 화면 · 월드 표시 · 미니맵 · 섬광 · 피해 방향 · 체력 · 무기 정보 · 능력 줄 · 관전 · 조준점 · 킬피드 · 채팅 로그 · 매치 상태 · 배너 · 폭탄 · 알림 · 점수판 · 디버그 통계.

**규칙:**
- **매 프레임 확인 금지.** 요소는 `SetGameState` · `SetPlayerState` · `SetCharacter`로 대상을 받고, 이벤트(`OnPhaseChanged`, `OnLocalTeamChanged`, 속성 변경 등)로만 갱신한다.
- **단계별 보이기:** `UWDPlayerHUDWidget::RefreshScoreboard`가 단계마다 요소의 겉 상자를 접는다. 요원 선택 화면(무대가 있을 때)엔 채팅 로그만, 결과 화면엔 배너 · 점수판 · 채팅 · 디버그 통계만 남긴다. 요소는 자기 보임을 스스로 정하므로 HUD는 겉 상자만 만진다(직접 그리는 요소는 투명도를 무시하기 때문).
- **화면 글은 `LOCTEXT`/`NSLOCTEXT`로만.** 공통 스타일은 `WDUIStyle` 네임스페이스(`Text`, `Row`, `Panel`, `Button`, `Money` … — 같은 이름의 지역 변수는 이름 가림 경고로 빌드가 깨진다).

**그 밖의 화면:** 메인 메뉴 · 로비(`UWDLobbyWidget`: 맵 · 요원 카드 · 팀 자리), 로딩 화면(`UWDLoadingScreenSubsystem`: 심리스 이동은 뷰포트 오버레이, 통째 로딩은 MoviePlayer), 무대 이름표(`UWDStageNameplate`).

### 2.7 통신 · 소리 · 입력 · 설정

| 시스템 | 클래스 | 메모 |
|---|---|---|
| 채팅 | `UWDChatComponent`(플레이어 컨트롤러에 붙음) | 전체 / 팀 채널. HUD 채팅 로그 + 입력 메뉴 |
| 핑 | `UWDPingComponent`(플레이어 컨트롤러) + `UWDPingSubsystem`(월드) | 위치 · 적 · 폭탄 핑. 월드 표시 · 미니맵에 그림 |
| 아나운서 | `UWDRoundAnnouncer`(HUD에 붙음) | `OnPhaseChanged`만 듣고 구매 · 교전 · 승패 · 설치 · 해체 때 소리 |
| 음량 | `UWDAudioSettings` + `UWDGameUserSettings` | 분류별 사운드 클래스, 사용자 음량을 사운드 믹스로 적용 |
| 입력 | `UWDInputSettings` → `UWDCharacterInputConfig` · `UWDPlayerInputConfig` | Enhanced Input, 플레이어가 키를 다시 지정(`UWDKeyBindingWidget`) |
| 사용자 설정 | `UWDGameUserSettings` | 감도 · 반전 · 시야각 · 음량 · 적 색 · 렌더 배율 · 디버그 통계 |

### 2.8 온라인 · 진행도 (`Online/`, `Progression/`)

- **세션:** `UWDSessionSubsystem`(OnlineSubsystemNull, LAN). 로비가 열려 있고 자리가 남으면 광고하고, 매치 중엔 숨긴다. 주소로 직접 접속(포트 7777)도 된다.
- **진행도:** `UWDProfileSubsystem`이 이름 · XP를 **각자 컴퓨터에** 저장한다(`UWDProfileSaveGame`). 서버는 처치 · 매치 · 승리 XP를 PlayerState의 `MatchProgress`에 쌓고, 클라이언트가 그것을 자기 프로필에 더한다. 레벨 곡선은 `UWDProgressionSettings`(1→2레벨 1000 XP, 이후 레벨마다 +250).
- **주의:** `ServerSetProfile`이 클라이언트가 보낸 XP를 그대로 믿는다(이름만 정리). 공개 서버로 갈 때는 서버 쪽 저장이 필요하다.

---

## 3. 흐름

### 3.1 맵 이동 (메인 메뉴 → 로비 → 매치 → 로비)

```mermaid
flowchart LR
    MM["L_MainMenu<br/>AWDMainMenuGameMode"] -->|"방 만들기: open L_Lobby?listen<br/>참가: LAN 세션 / 주소"| LB["L_Lobby<br/>AWDLobbyGameMode"]
    LB -->|"ServerTravel 매치맵?listen?FromLobby<br/>?Rules=?Mode=?Bots0=?Bots1="| MT["L_Outpost / L_TestRange<br/>AWDGameMode"]
    MT -->|"매치 끝: ServerTravel L_Lobby?Mode=?Bots0="| LB
    LB -.->|"나가기"| MM
```

모든 이동은 **심리스**(`bUseSeamlessTravel`)이고 `L_Transition`을 거친다. 이동 때 옮겨지는 것:

| 방향 | 옮겨지는 것 | 어디서 |
|---|---|---|
| 로비 → 매치 | 팀, 고른 요원 | `AWDLobbyPlayerState::CopyProperties` |
| 매치 → 로비 | 팀, 요원, 누적 XP | `AWDPlayerState::CopyProperties` |
| 둘 다 | 모드 · 봇 수 · 규칙 | URL 옵션(객체가 아님) |

봇 PlayerState는 데려가지 않는다. `AWDGameMode::GetSeamlessTravelActorList`가 목록에서 빼고 **게임 상태의 PlayerArray에서도 뺀다** — 남겨 두면 전환 맵을 떠날 때 지워진 칸 때문에 크래시가 난다.

PIE는 심리스가 기본으로 꺼져 있다. 시험하려면 `net.AllowPIESeamlessTravel 1`(끝나면 0).

### 3.2 매치 상태 · 라운드 단계

```mermaid
stateDiagram-v2
    [*] --> WaitingToStart
    WaitingToStart --> AgentSelect: 인원 충족 + 준비 5초
    AgentSelect --> Buy: 사람이 모두 고름 / 30초
    note right of AgentSelect
        로비에서 모두 골랐으면 곧바로 지나감
        봇은 바로 배정
    end note
    Buy --> Combat: 구매 시간 끝 (30초)
    Combat --> Planted: 폭탄 설치 (4초 동작)
    Combat --> RoundEnd: 섬멸 / 시간 끝(수비 승)
    Planted --> RoundEnd: 해체(수비 승) / 폭발(공격 승) / 섬멸
    RoundEnd --> Buy: 다음 라운드 (7초 뒤, 돈 지급)
    RoundEnd --> MatchEnd: 13승 (연장은 2승 차)
    MatchEnd --> [*]: 결과 무대 10초 → 로비
```

- 단계는 `EWDRoundPhase`(`None / AgentSelect / Buy / Combat / RoundEnd`), 설치 여부는 `FWDRoundInfo::bBombPlanted`. 남은 시간은 서버 시계 기준 `PhaseEndTime`을 복제해 각자 계산한다.
- 단계가 바뀌면 `AWDGameState::OnPhaseChanged`가 서버 · 클라이언트 모두에서 울리고 HUD · 아나운서 · 메뉴 무대 · 봇이 이것만 듣는다.
- 시간 값은 기본값이며 실제는 규칙 프리셋(`BP_GameMode`)이 정한다.

### 3.3 총 한 발

```mermaid
sequenceDiagram
    autonumber
    participant C as 쏜 클라이언트
    participant S as 서버
    participant O as 다른 클라이언트
    C->>C: 입력 → FireAbility 발동 (GAS 예측 창)
    C->>C: TraceShot: 퍼짐 · 관통(벽 3장까지) 추적
    C->>C: 탄약 소모 · 총구 · 탄착 · 탄도 즉시 연출
    C->>S: 타깃 데이터 전송 (ServerSetReplicatedTargetData)
    S->>S: CanFire: 연사 간격 · 탄약 확인
    S->>S: 지연 보상: 쏜 사람 핑만큼 표적 되감아 확인<br/>벽 두께로 관통 가능 여부 확인
    S->>S: 피해 = 거리 감쇠 × 배율 × 부위(헤드샷)<br/>Damage 이펙트 → 방어구 → 체력
    S-->>O: MulticastFired(FWDShot) (비신뢰)
    O->>O: 같은 탄도로 다시 추적해 탄착 · 탄도만 연출 (피해 없음)
```

투척 · 능력 장치도 같은 모양이다(`CommitAbility` → 서버에서 생성 → `MulticastFired`).

---

## 4. 네트워크 구조

**원칙:** 게임 모드만 상태를 쓴다(GameState 세터는 "서버 전용"). 클라이언트는 서버 RPC로 요청하고, 복제된 값과 OnRep → 이벤트로 화면을 갱신한다. UI는 이벤트로만 움직인다(매 프레임 확인 금지).

| 무엇 | 어디 | 복제 방식 |
|---|---|---|
| 라운드 · 단계 · 남은 시간 | `AWDGameState::Round`, `PhaseEndTime` | `OnRep_Phase` → `OnPhaseChanged` |
| 점수 · 라운드 기록 | `AWDGameState` | `OnRep_Scores` → `OnScoresChanged` |
| 요원 명단 · 폭탄 · 카탈로그 | `AWDGameState` | `OnRep_Agents` · `OnRep_Bomb` · `OnRep_WeaponCatalog` |
| 팀 · 요원 · 돈 · 궁극기 · 전적 · 생존 | `AWDPlayerState` | 항목별 OnRep → 각 이벤트 |
| 체력 · 방어구 | `UWDAttributeSet`(PlayerState의 ASC) | GAS 속성 복제 |
| 무기 목록 · 든 무기 | `UWDEquipmentComponent` | `OnRep_Weapons` · `OnRep_CurrentWeapon` |
| 탄약 · 되팔기 값 · 충전 시간 | `AWDWeapon` | 주인에게만(`COND_OwnerOnly`) |
| 사격 · 재장전 연출 | `AWDWeapon` | NetMulticast, 비신뢰 |
| 로비 상태 | `AWDLobbyGameState` | `OnRep_Lobby` → `OnLobbyChanged` |
| 메뉴 무대 · HUD · 로딩 화면 | 클라이언트마다 | 복제 안 함 |

**주요 서버 RPC (`AWDPlayerController`):** 구매 · 판매(무기 · 방어구 · 능력 충전), 요원 선택, 폭탄 설치 · 해체 시작/중지, 떨구기, 팀 이동 요청, 항복 투표, 관전 대상 바꾸기, 지도 표적, 프로필 보내기.
**로비 RPC (`AWDLobbyPlayerController`):** 맵 · 팀 · 봇 수 · 요원 · 이름, 매치 시작. 로비 게임 모드가 방장 · 모드 · 빈자리를 확인한다.
**클라이언트 RPC:** 구매 실패, 팀 이동 결과, 항복 투표 현황, 킬피드, 섬광, 피해 받음 · 명중 확인 · 보상(비신뢰).

---

## 5. 데이터 · 설정

### 프로젝트 설정 (프로젝트 세팅 > Game)

| 설정 | 내용 |
|---|---|
| `UWDAgentSettings` (MultiFPS Agents) | 요원 명단(화면 순서), 기본 요원 |
| `UWDMapSettings` (MultiFPS Maps) | 메인 메뉴 · 로비 맵, 매치 맵 목록(이름 · 로딩 배치도), 최대 인원 10, 포트 7777 |
| `UWDLoadingScreenSettings` | 팁 목록, 최소 표시 1.5초 |
| `UWDSurfaceSettings` (MultiFPS Surfaces) | 표면별 관통 배율 |
| `UWDProgressionSettings` (MultiFPS Progression) | 최대 레벨 50, 레벨 곡선 |
| `UWDAudioSettings` (MultiFPS Audio) | 음량 분류 → 사운드 클래스 |
| `UWDInputSettings` (MultiFPS Input) | 입력 설정 데이터 에셋 |
| `AWDGameMode` Config | 규칙 프리셋, 팀 크기 5, 봇 클래스, 기본 지급 · 카탈로그, XP(처치 100 · 매치 200 · 승리 300) |

### 데이터 에셋

| 에셋 | 경로 | 내용 |
|---|---|---|
| 요원 | `/Game/Data/Agents/DA_Agent_*` | 이름 · 역할 · 초상화 · 외형(부위 · 모자 · 색) · 능력 |
| 무기 카탈로그 | `/Game/Data/DA_WeaponCatalog` | 상점 무기 · 가격, 방어구 |
| 기본 지급 | `/Game/Data/DA_Loadout_Default` | 라운드 시작 무료 무기 |
| 3인칭 자세 | `/Game/Data/Animations/DA_ThirdPersonAnims_*` | 무기별 3인칭 클립 세트 |
| 무기 · 능력 BP | `/Game/Blueprints/Weapons`, `/Game/Blueprints/Abilities` | 스탯 · 메시 · 효과 |
| 게임 모드 BP | `/Game/Blueprints/Game/BP_GameMode` | 규칙 프리셋 실제 값 |

### 맵

| 맵 | 용도 |
|---|---|
| `L_MainMenu` | 시작 맵, 메뉴 무대(밤 전초기지 세트) |
| `L_Lobby` | 로비, 로비 무대 |
| `L_Outpost` | 매치 맵(결과 무대: 남쪽 벽 밖) |
| `L_TestRange` | 시험용 매치 맵(결과 무대: 남쪽 벽 밖) |
| `L_Transition` | 심리스 이동 전환 맵 |
| `L_WeaponShowcase` | 개발용 무기 · 요원 진열 |

---

## 6. 새로 만들 때

### 새 요원

1. **능력부터** (아래 "새 능력").
2. **데이터 에셋** `DA_Agent_<이름>`(`UWDAgentDefinition`): 이름 · 설명 · 역할 · 능력 4개(`FWDAgentAbility`).
3. **명단에 등록:** 프로젝트 세팅 > MultiFPS Agents > `Agents`에 추가(순서 = 화면 순서).
4. **외형:** `Tools/Portraits/render_portraits.py`의 `AGENTS`와 `set_agent_appearance.py`의 `AGENTS` · `COLORS`에 조합 · 색을 적고 에디터에서 `set_agent_appearance.py` 실행.
5. **초상화:** 렌더(에디터 끄고 커맨드릿) → `compose_portraits.py`(역할 색 배경, `UWDAgentSelectWidget`의 역할 색과 맞출 것) → `import_portraits.py`.
6. **글:** 새 글은 LOCTEXT → GatherText → `ko/Game.po` 번역 → 다시 GatherText.
7. **확인:** PIE에서 `WDAgent 이름`, `WDFillAbilities`, `WDBuy`.

### 새 능력

1. **C++** (새 동작일 때만): `AWDDeviceWeapon`(설치 · 사용형) 또는 `AWDProjectileWeapon` / `AWDWeapon_Grenade`(투척형) 하위 클래스. 생성되는 액터(구역 · 투사체 · 벽)도 클래스로. 동작이 새로우면 `UWDGameplayAbility_UseDevice` / `_LaunchProjectile` 하위 어빌리티.
2. **BP:** `/Game/Blueprints/Abilities/BP_Ability_<이름>` — `Slot`(능력1 · 능력2 · 시그니처 · 궁극기), `MagazineSize`(최대 충전), 아이콘, 소리.
3. **요원 데이터**의 `Abilities`에 `FWDAgentAbility` 추가(무료 충전 · 가격 · 시간 충전 · 궁극기 점수). `UWDAgentDefinition::IsDataValid`가 검사한다.
4. **아이콘:** `SourceArt/SkillIcons/make_icons.py` → `T_SkillIcon_<요원>_<능력>.png` → `/Game/UI/SkillIcons`.
5. **3인칭 자세:** 손에 드는 장치면 `Tools/Animation/make_device_anim_sets.py`.
6. **봇:** 봇이 쓰게 하려면 `WDBotController_Abilities.cpp`에 사용 조건 추가.

### 새 무기

1. `/Game/Blueprints/Weapons/BP_Weapon_<이름>`(`AWDWeapon` 하위 BP): 스탯(피해 · 사거리 · 퍼짐 · 반동 · 관통 · 탄약 · 조준), `Slot`, `FireAbility`(+`AltFireAbility`), 1인칭 손잡이 · 3인칭 자세(`DA_ThirdPersonAnims_*`), 효과 · 소리.
2. `DA_WeaponCatalog`에 가격과 함께 추가(무료면 `DA_Loadout_Default`).
3. 상점 아이콘(`/Game/UI/ShopIcons`), 이동 속도 배율(`Tools/Weapons/set_move_speeds.py`).
4. 진열 맵 `L_WeaponShowcase`(시뮬레이트)로 1 · 3인칭 손 모양 확인.

### 새 매치 맵

1. 레벨: 플레이어 시작 지점(팀별), `AWDBombSite` A/B, `AWDMapInfo`(지역 이름 · 미니맵), 내비 메시.
2. 결과 · 요원 선택 무대: `AWDMenuStage`(`Lineup = Victory`)를 맵 밖에 두고 밑에 바닥.
3. `UWDMapSettings::MatchMaps`에 추가(이름 · 로딩 배치도 `/Game/Maps/Images/T_Map_*`).
4. 미니맵: `Tools/Map/export_level.py` → `draw_map.py` → `place_map_info.py`.

### 새 HUD 요소

`UWDHUDElementWidget` 하위 클래스 → `UWDPlayerHUDWidget` 생성자의 `ElementClasses`에 겹침 순서대로 추가 → `OnGameStateChanged` · `OnCharacterChanged` 등 훅에서 이벤트 구독(매 프레임 확인 금지) → 단계별로 숨겨야 하면 `RefreshScoreboard`의 남길 목록 확인.

---

## 7. 도구 · 파이프라인 (`Tools/`)

| 폴더 | 스크립트 | 하는 일 | 실행 |
|---|---|---|---|
| `Portraits/` | `set_agent_appearance.py` | 요원 데이터에 외형 · 색 넣기 | 에디터 콘솔 `py` |
| | `render_portraits.py` | 초상화 렌더(요원 데이터 색 적용) | 에디터 끄고 커맨드릿 `-run=pythonscript -AllowCommandletRendering` |
| | `compose_portraits.py` | 역할 색 배경 합성 → `T_Portrait_*.png` | `py -3` (Pillow) |
| | `import_portraits.py` | `/Game/UI/Agents`로 가져오기 | 에디터 `py` 또는 커맨드릿 |
| `Character/` | `add_recolor_params.py` | Quantum 머티리얼에 부위 색 파라미터 | 에디터 `py` (이미 있으면 건너뜀) |
| `Map/` | `build_outpost.py` 외 | `L_Outpost` 그레이박스 → 꾸미기 → 미니맵 · 데칼 · 배경 | 스크립트 머리말 참고 |
| | `make_weapon_showcase.py` | 진열 맵 만들기 | 에디터 또는 커맨드릿 |
| `Weapons/` | `set_knife_actions.py` · `set_move_speeds.py` · `set_sniper_bolt.py` · `add_inspect_input.py` | 무기 데이터 일괄 설정 | 에디터 `py` |
| `Animation/` | `add_foot_sync_markers.py` · `make_device_anim_sets.py` | 발 동기 마커, 장치 3인칭 자세 | 에디터 `py` |
| `Physics/` | `make_physical_materials.py` | 표면 물리 머티리얼 | 에디터 또는 커맨드릿 |

스크립트는 다시 돌려도 결과가 같게(덮어쓰거나 건너뛰게) 만든다. 각 파일 머리말에 실행 방법이 있다.

**초상화 파이프라인:**

```mermaid
flowchart LR
    A["set_agent_appearance.py<br/>(에디터)"] --> B["render_portraits.py<br/>(커맨드릿)"] --> C["compose_portraits.py<br/>(py -3)"] --> D["import_portraits.py<br/>(에디터/커맨드릿)"]
```

---

## 8. 규칙 요약

- **빌드:** 경고도 에러. 에디터가 켜져 있으면 `MultiFPS` 타깃, 꺼져 있으면 `MultiFPSEditor`. 헤더(UPROPERTY · 구조체)를 바꾸면 에디터를 껐다 켜야 한다.
- **이름 가림 금지(C4456/C4458/C4459):** `WDUIStyle`의 `Text` · `Row` · `Panel` · `Button` · `Money`, `UWidget::Slot` 등과 같은 이름의 지역 변수를 쓰지 않는다.
- **이벤트 기반:** 매 프레임 확인 금지. 이벤트 + 연속값만 저빈도 타이머.
- **다국어:** 화면 글은 `LOCTEXT` / `NSLOCTEXT`. 기본 언어 en, 번역 ko(`Content/Localization/Game/ko/Game.po`).
- **주석:** 한국어, 이유 · 제약 · 단위 · 숨은 동작만.
- **디자인:** 발로란트의 이름 · 스킬 · 맵 · 로고를 쓰지 않음. 요원 능력은 현대 전술 장비.
- **커밋:** 제목 `영역: 내용`, 본문 글머리표. 에셋은 LFS 없이 약 200MB 단위로 나눠 커밋.

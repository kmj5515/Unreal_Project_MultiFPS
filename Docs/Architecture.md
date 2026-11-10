# MultiFPS 개발 구조

> 시스템이 **어디에 있고 어떻게 엮이는지** 정리한 문서입니다.
> 할 일은 [DevelopmentPlan.md](DevelopmentPlan.md), 구현 상세는 [ImplementationNotes.md](ImplementationNotes.md), 빌드와 치트는 [CLAUDE.md](../CLAUDE.md)를 봅니다.
> 구조가 바뀌는 작업을 하면 이 문서도 같이 고칩니다.

**목차**
1. [개요](#1-개요)
2. [전체 구조](#2-전체-구조)
3. [시스템별 정리](#3-시스템별-정리)
4. [핵심 흐름](#4-핵심-흐름)
5. [네트워크](#5-네트워크)
6. [데이터와 설정](#6-데이터와-설정)
7. [새로 만들기](#7-새로-만들기)
8. [도구](#8-도구)
9. [규칙](#9-규칙)

---

## 1. 개요

| 항목 | 내용 |
|---|---|
| 게임 | 5대5, 13승 선승, 12라운드마다 공수 교대 (연장은 2승 차) |
| 라운드 | 구매 → 교전 → 폭탄 설치 / 해체 |
| 요원 | 볼트(돌파), 아틀라스(전략), 워든(수호). 능력은 현대 전술 장비 |
| 네트워크 | 리슨 서버. LAN 세션 또는 IP 직접 접속(포트 7777) |
| 판정 | 서버가 결정. 사격은 클라이언트가 먼저 보여주고 서버가 확인 |
| 능력 | GAS. ASC는 PlayerState에 있음 |
| 코드 | `MultiFPS/Source/MultiFPS` 한 모듈, 클래스 접두사 `WD` |

---

## 2. 전체 구조

```mermaid
flowchart LR
    subgraph Client["클라이언트"]
        PC["PlayerController<br/>입력, 요청"]
        UI["HUD, 메뉴, 무대"]
    end
    subgraph Server["서버"]
        GM["GameMode<br/>규칙, 경제, 봇"]
    end
    subgraph Rep["복제되는 상태"]
        GS["GameState<br/>라운드, 점수, 폭탄"]
        PS["PlayerState<br/>팀, 돈, 요원, ASC"]
        CH["Character<br/>장비 → 무기"]
    end
    PC -- "Server RPC" --> GM
    GM -- "씀" --> GS & PS
    GM -- "생성" --> CH
    GS & PS -- "이벤트" --> UI
```

**한 줄 요약:** 클라이언트는 요청만 보내고, 서버가 상태를 쓰고, 복제된 상태가 이벤트로 UI를 바꿉니다.

### 폴더 지도

| 폴더 | 맡은 일 |
|---|---|
| `Game/` | 게임 모드와 상태(매치, 로비, 메인 메뉴), 폭탄, 맵 설정, 메뉴 무대 |
| `Player/` | 플레이어 컨트롤러와 상태, 카메라, 치트 |
| `Character/` | 캐릭터, 이동, 애니메이션, 외형, 요원 데이터 |
| `Weapon/` | 무기, 사격 판정, 투사체, 요원 능력 장치, 구역 효과 (가장 큼) |
| `AbilitySystem/` | 체력 · 방어구 속성, 피해 · 치유 이펙트, 태그 |
| `UI/` | HUD, 메뉴 화면, 로딩 화면, 공통 스타일 |
| `AI/` | 봇 |
| `Comms/` | 채팅, 핑 |
| `Input/` | 입력 설정, 키 재지정 |
| `Online/` | LAN 세션 |
| `Progression/` | 레벨, XP |
| `Settings/`, `Audio/` | 사용자 설정, 음량 |

---

## 3. 시스템별 정리

### 3.1 매치와 라운드 — `Game/`

| 클래스 | 역할 |
|---|---|
| `AWDGameMode` | 서버 전용 상태 기계. 라운드, 경제, 요원 배정, 봇, 항복 |
| `AWDGameState` | 복제되는 매치 상태. UI가 듣는 이벤트를 가짐 |
| `AWDLobbyGameMode` | 로비: 방장, 맵 선택, 팀, 봇, 시작 카운트다운 |
| `AWDBomb`, `AWDBombSite` | 폭탄, 설치 구역 A/B |
| `AWDMenuStage` | 클라이언트마다 따로 세우는 캐릭터 무대(메인 메뉴, 로비, 결과) |

- **모드:** `Normal`은 사람이 두 팀, `Bots`는 사람이 한 팀이고 봇이 상대.
- **규칙 값**(라운드 수, 시간, 돈)은 `BP_GameMode`의 프리셋에 있고 URL `?Rules=`로 고릅니다.
- `AWDGameMode.cpp`는 크기 때문에 `_Agents`, `_Bots`, `_Economy`, `_Surrender`로 나눠 두었습니다.

### 3.2 캐릭터와 외형 — `Character/`

| 클래스 | 역할 |
|---|---|
| `AWDCharacter` | 폰. GAS 아바타, 1인칭 팔, 외형 |
| `UWDCharacterMovementComponent` | 이동 (무기별 속도 배율) |
| `UWDCharacterAnimInstance` | 3인칭 애니메이션. 무기별 동작은 `DA_ThirdPersonAnims_*` |
| `UWDFirstPersonAnimComponent` | 1인칭 팔 흔들림, 꺼내기, 살펴보기 |
| `UWDAgentDefinition` | 요원 데이터: 이름, 역할, 초상화, 외형, 능력 |
| `UWDAgentSettings` | 요원 명단과 화면 순서 |

**외형** = 부위 메시 + 모자 + 색 4개(`SkinTone`, `TopColor`, `BottomColor`, `GearColor`).
색의 RGB는 목표 평균 색, A는 섞는 정도입니다. `ApplyAppearance`가 1인칭 팔까지 같은 색을 입힙니다.

### 3.3 무기와 사격 — `Weapon/`

| 무리 | 클래스 |
|---|---|
| 기본 | `AWDWeapon` — 손에 드는 모든 것의 부모 (스탯, 슬롯, 탄약) |
| 종류 | 투척 `AWDProjectileWeapon`, 폭탄 `AWDBombWeapon`, 능력 장치 `AWDDeviceWeapon` |
| 동작 | `UWDGameplayAbility_FireWeapon` · `_LaunchProjectile` · `_UseDevice` · `_Reload` |
| 장비 · 상점 | `UWDEquipmentComponent`(슬롯별 무기), `UWDWeaponCatalog`(상점), `UWDLoadout`(기본 지급) |
| 판정 | `WDWeaponHits`(관통), `UWDLagCompensation`(지연 보상), `WDExplosion`(범위 피해) |
| 연출 | `UWDShotEffects`(다른 사람 사격 재생), 탄도, 탄피 |

**슬롯**

| 1 | 2 | 3 | 4 | C | Q | E | X |
|---|---|---|---|---|---|---|---|
| 주무기 | 보조 | 근접 | 폭탄 | 능력1 | 능력2 | 시그니처 | 궁극기 |

**관통:** 벽을 3장까지 뚫습니다. 무기의 관통력 × 표면 배율(`UWDSurfaceSettings`). 바리게이트는 못 뚫습니다.

### 3.4 요원과 능력 (GAS) — `AbilitySystem/`

- **ASC는 PlayerState에** 있어서 죽어도 속성과 능력이 유지됩니다.
- **속성:** 체력, 방어구(+최대값). 피해는 방어구부터 깎습니다.
- **능력 = 장치 무기.** C/Q/E/X 슬롯에 들어가는 `AWDWeapon`이고, 충전 수는 탄창입니다.
- **능력 설정**(`FWDAgentAbility`): 라운드 무료 충전, 가격, 시간 충전, 궁극기 점수.

| 요원 | 데이터 | 능력 |
|---|---|---|
| 볼트 (돌파) | `DA_Agent_Entry` | 섬광탄, 돌파 대시, 가스 발판, 아드레날린 |
| 아틀라스 (전략) | `DA_Agent_Strategist` | 연막 투하, 연막 잠행, 최루탄, 재머 |
| 워든 (수호) | `DA_Agent_Guardian` | 바리게이트, 구급상자, 철조망, 제세동기 |

### 3.5 봇 — `AI/`

- `AWDBotController` 하나. 비헤이비어 트리 대신 **타이머로 도는 `Think()`** (교전 중엔 더 자주).
- 적은 AI Perception으로 찾고, 구매 시간에 무기를 사고, 능력과 폭탄 단계에 반응합니다.
- 매치마다 새로 만듭니다. 시험 때 안 쏘게: `ServerExec WD.BotsPassive 1`

### 3.6 UI — `UI/`

```
AWDHUD ─ UWDPlayerHUDWidget ─ HUD 요소 20개 (UWDHUDElementWidget)
       └ UWDGameLayout ─ 메뉴 (요원 선택, 구매, 게임 메뉴, 설정, 채팅, 지도)
```

- **이벤트로만 갱신.** 요소는 `OnPhaseChanged` 같은 이벤트를 구독합니다. 매 프레임 확인 금지.
- **단계별 숨김:** `RefreshScoreboard`가 요소의 겉 상자를 접습니다. 요원 선택 화면엔 채팅만, 결과 화면엔 배너 · 점수판 · 채팅만 남습니다.
- **로딩 화면:** `UWDLoadingScreenSubsystem`. 심리스 이동은 화면 덮개, 통째 로딩은 MoviePlayer.
- **공통 스타일:** `WDUIStyle` 네임스페이스.

### 3.7 그 밖의 시스템

| 시스템 | 클래스 | 메모 |
|---|---|---|
| 채팅 | `UWDChatComponent` | 전체 / 팀 채널 |
| 핑 | `UWDPingComponent`, `UWDPingSubsystem` | 위치, 적, 폭탄 |
| 아나운서 | `UWDRoundAnnouncer` | 단계가 바뀔 때 알림 소리 |
| 입력 | `UWDInputSettings` | Enhanced Input, 키 재지정 |
| 사용자 설정 | `UWDGameUserSettings` | 감도, 시야각, 음량, 렌더 배율 |
| 세션 | `UWDSessionSubsystem` | LAN. 로비에 빈자리가 있을 때만 광고 |
| 진행도 | `UWDProfileSubsystem` | 이름과 XP를 **각자 컴퓨터에** 저장 |

> ⚠️ 진행도는 클라이언트가 보낸 XP를 그대로 믿습니다. 공개 서버로 가려면 서버 쪽 저장이 필요합니다.

---

## 4. 핵심 흐름

### 4.1 맵 이동

```mermaid
flowchart LR
    MM["메인 메뉴<br/>L_MainMenu"] -- "방 만들기 / 참가" --> LB["로비<br/>L_Lobby"]
    LB -- "매치 시작" --> MT["매치<br/>L_Outpost, L_TestRange"]
    MT -- "매치 끝" --> LB
    LB -. "나가기" .-> MM
```

모든 이동은 **심리스**이고 `L_Transition`을 거칩니다.

| 옮겨지는 것 | 방법 |
|---|---|
| 팀, 요원, 누적 XP | PlayerState의 `CopyProperties` |
| 모드, 봇 수, 규칙 | URL 옵션 |
| 봇 | **옮기지 않음** — 매치마다 새로 만듦 |

> ⚠️ 봇 PlayerState는 `GetSeamlessTravelActorList`에서 빼고 PlayerArray에서도 빼야 합니다. 남기면 크래시가 납니다.
> PIE에서 심리스를 시험하려면 `net.AllowPIESeamlessTravel 1` (끝나면 0).

### 4.2 라운드 단계

```mermaid
stateDiagram-v2
    [*] --> 요원선택
    요원선택 --> 구매: 모두 고름 / 30초
    구매 --> 교전: 30초
    교전 --> 설치됨: 폭탄 설치
    교전 --> 라운드끝: 섬멸 / 시간 끝
    설치됨 --> 라운드끝: 해체 / 폭발 / 섬멸
    라운드끝 --> 구매: 7초 뒤 다음 라운드
    라운드끝 --> 결과: 13승
    결과 --> [*]: 10초 뒤 로비로
```

- 로비에서 모두 요원을 골랐으면 요원 선택은 바로 지나갑니다.
- 단계가 바뀌면 `OnPhaseChanged`가 울리고, HUD · 아나운서 · 무대 · 봇은 이것만 듣습니다.
- 시간 값은 기본값입니다. 실제 값은 규칙 프리셋에 있습니다.

### 4.3 총 한 발

```mermaid
sequenceDiagram
    participant C as 쏜 사람
    participant S as 서버
    participant O as 다른 사람
    C->>C: 추적, 탄약 소모, 연출 (바로)
    C->>S: 맞힌 결과 전송
    S->>S: 연사 · 탄약 확인
    S->>S: 지연 보상으로 정말 맞았는지 확인
    S->>S: 피해 적용 (방어구 → 체력)
    S-->>O: 사격 알림
    O->>O: 탄도 · 탄착만 연출
```

투척과 능력 장치도 같은 모양입니다.

---

## 5. 네트워크

**원칙:** 상태는 서버만 씁니다. 클라이언트는 RPC로 요청하고, 복제 → OnRep → 이벤트로 화면을 바꿉니다.

| 상태 | 위치 | 받는 이벤트 |
|---|---|---|
| 라운드 단계, 남은 시간 | `AWDGameState` | `OnPhaseChanged` |
| 점수 | `AWDGameState` | `OnScoresChanged` |
| 요원 명단, 폭탄 | `AWDGameState` | `OnAgentsChanged`, `OnBombChanged` |
| 팀, 요원, 돈, 전적 | `AWDPlayerState` | 항목별 이벤트 |
| 체력, 방어구 | ASC 속성 | GAS 속성 변경 |
| 무기 목록 | `UWDEquipmentComponent` | `OnRep_Weapons` |
| 탄약 | `AWDWeapon` | 주인에게만 복제 |
| 로비 | `AWDLobbyGameState` | `OnLobbyChanged` |
| HUD, 메뉴, 무대 | 클라이언트 | 복제 안 함 |

- **서버 RPC:** 구매 · 판매, 요원 선택, 폭탄 설치 · 해체, 팀 이동, 항복 투표, 관전 대상
- **클라이언트 RPC:** 구매 실패, 킬피드, 섬광, 피해 · 명중 표시
- **멀티캐스트(비신뢰):** 사격, 재장전 연출

---

## 6. 데이터와 설정

| 무엇 | 위치 |
|---|---|
| 요원 명단 | 프로젝트 세팅 > MultiFPS Agents |
| 맵 목록, 인원, 포트 | 프로젝트 세팅 > MultiFPS Maps |
| 표면 관통 배율 | 프로젝트 세팅 > MultiFPS Surfaces |
| 레벨 곡선 | 프로젝트 세팅 > MultiFPS Progression |
| 규칙 프리셋 | `/Game/Blueprints/Game/BP_GameMode` |
| 요원 | `/Game/Data/Agents/DA_Agent_*` |
| 상점, 기본 지급 | `/Game/Data/DA_WeaponCatalog`, `DA_Loadout_Default` |
| 무기, 능력 BP | `/Game/Blueprints/Weapons`, `/Game/Blueprints/Abilities` |

| 맵 | 용도 |
|---|---|
| `L_MainMenu` | 시작 맵 |
| `L_Lobby` | 로비 |
| `L_Outpost` | 매치 맵 |
| `L_TestRange` | 시험용 매치 맵 |
| `L_Transition` | 심리스 전환 맵 |
| `L_WeaponShowcase` | 무기 · 요원 진열 (개발용) |

---

## 7. 새로 만들기

### 새 능력
- [ ] 새 동작이면 C++: `AWDDeviceWeapon` 또는 `AWDProjectileWeapon` 하위 클래스
- [ ] BP `BP_Ability_<이름>`: 슬롯, 최대 충전, 아이콘, 소리
- [ ] 요원 데이터 `Abilities`에 추가 (무료 충전, 가격, 궁극기 점수)
- [ ] 아이콘: `SourceArt/SkillIcons/make_icons.py`
- [ ] 봇이 쓰게: `WDBotController_Abilities.cpp`

### 새 요원
- [ ] 능력 4개 (위)
- [ ] `DA_Agent_<이름>` 만들고 MultiFPS Agents 명단에 추가
- [ ] 외형과 색: `Tools/Portraits/set_agent_appearance.py`
- [ ] 초상화: [초상화 파이프라인](#8-도구)
- [ ] 화면 글 번역 (GatherText)
- [ ] 확인: `WDAgent 이름`, `WDFillAbilities`

### 새 무기
- [ ] BP `BP_Weapon_<이름>`: 스탯, 슬롯, 사격 동작, 1 · 3인칭 자세
- [ ] `DA_WeaponCatalog`에 가격과 함께 추가
- [ ] 상점 아이콘, 이동 속도 (`set_move_speeds.py`)
- [ ] `L_WeaponShowcase`에서 손 모양 확인

### 새 매치 맵
- [ ] 팀별 시작 지점, 폭탄 구역 A/B, `AWDMapInfo`, 내비 메시
- [ ] 맵 밖에 결과 무대 (`AWDMenuStage`, Lineup = Victory)
- [ ] MultiFPS Maps 목록에 추가 (로딩 배치도 포함)
- [ ] 미니맵: `export_level.py` → `draw_map.py` → `place_map_info.py`

### 새 HUD 요소
- [ ] `UWDHUDElementWidget` 하위 클래스
- [ ] `UWDPlayerHUDWidget`의 `ElementClasses`에 겹침 순서대로 추가
- [ ] 이벤트 구독 (매 프레임 확인 금지)
- [ ] 단계별로 숨길지 `RefreshScoreboard`에서 확인

---

## 8. 도구

스크립트는 `Tools/` 아래에 있고, 다시 돌려도 결과가 같게 만들어져 있습니다. 실행 방법은 각 파일 머리말에 있습니다.

| 폴더 | 하는 일 |
|---|---|
| `Portraits/` | 요원 외형 넣기, 초상화 렌더 · 합성 · 가져오기 |
| `Character/` | 캐릭터 머티리얼에 색 파라미터 추가 |
| `Map/` | `L_Outpost` 만들기와 꾸미기, 미니맵, 진열 맵 |
| `Weapons/` | 무기 데이터 일괄 설정 (칼 동작, 이동 속도 등) |
| `Animation/` | 발 동기 마커, 장치 3인칭 자세 |
| `Physics/` | 표면 물리 머티리얼 |

**초상화 파이프라인**

1. `set_agent_appearance.py` — 에디터 콘솔 `py`
2. `render_portraits.py` — **에디터를 끄고** 커맨드릿 (`-AllowCommandletRendering`)
3. `compose_portraits.py` — `py -3` (Pillow)
4. `import_portraits.py` — 에디터 또는 커맨드릿

---

## 9. 규칙

자세한 건 [CLAUDE.md](../CLAUDE.md).

- **경고도 에러.** 이름 가림 주의 (`WDUIStyle`의 `Text`, `Row`, `Panel`, `Button`, `Money`와 같은 이름 금지)
- **이벤트 기반.** 매 프레임 확인 금지
- **화면 글은 `LOCTEXT`.** 기본 영어, 번역 한국어
- **주석은 한국어.** 이유와 제약만
- **자체 디자인.** 발로란트의 이름 · 스킬 · 맵 · 로고를 쓰지 않음

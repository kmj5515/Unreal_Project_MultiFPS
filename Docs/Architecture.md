# MultiFPS 개발 구조

> 코드를 고치거나 기능을 붙이는 개발자를 위한 구조 문서입니다. 클래스 계층, 소유 관계, 호출 경로, 복제 방식을 다룹니다.
> 할 일은 [DevelopmentPlan.md](DevelopmentPlan.md), 수치와 구현 상세는 [ImplementationNotes.md](ImplementationNotes.md), 빌드와 치트는 [CLAUDE.md](../CLAUDE.md).
> 다이어그램은 Mermaid입니다. GitHub에선 바로 보이고, VS Code에선 확장 `bierner.markdown-mermaid`를 설치해야 그림으로 보입니다.
> 구조가 바뀌는 작업을 하면 이 문서도 같이 고칩니다.

**목차**
1. [개요](#1-개요)
2. [프레임워크 클래스와 소유 관계](#2-프레임워크-클래스와-소유-관계)
3. [시스템별 구조](#3-시스템별-구조)
4. [호출 경로](#4-호출-경로)
5. [네트워크](#5-네트워크)
6. [데이터와 설정](#6-데이터와-설정)
7. [확장 방법](#7-확장-방법)
8. [도구](#8-도구)
9. [코드 규칙](#9-코드-규칙)

---

## 1. 개요

| 항목 | 내용 |
|---|---|
| 엔진 | UE 5.8, C++ 한 모듈 `MultiFPS/Source/MultiFPS`, 접두사 `WD` |
| 게임 | 5대5 라운드제, 13승 선승, 12라운드마다 공수 교대, 연장은 2승 차 |
| 네트워크 | 리슨 서버, 서버 권한. LAN 세션(OnlineSubsystemNull) 또는 IP 직접 접속(7777) |
| 능력 | GAS. ASC와 AttributeSet은 `AWDPlayerState`가 소유, `AWDCharacter`는 아바타 |
| 사격 | 히트스캔. 소유 클라이언트 예측 → 타깃 데이터 → 서버 검증(지연 보상, 벽 두께) |
| 맵 이동 | 전부 심리스(`L_Transition` 경유) |
| UI | CommonUI 층 + 이벤트 구독형 HUD 요소. 매 프레임 폴링 금지 |

### 폴더

| 폴더 | 주요 클래스 |
|---|---|
| `Game/` | `AWDGameMode`(+`_Agents` `_Bots` `_Economy` `_Surrender`), `AWDGameState`, `AWDLobbyGameMode/State`, `AWDMainMenuGameMode`, `AWDBomb`, `AWDBombSite`, `AWDMapInfo`, `AWDMenuStage`, `UWDGameInstance`, `UWDMapSettings` |
| `Player/` | `AWDPlayerController`, `AWDPlayerState`, `AWDLobbyPlayerController/State`, `AWDPlayerCameraManager`, `UWDCheatManager`, `UWDFlashEffectComponent` |
| `Character/` | `AWDCharacter`, `UWDCharacterMovementComponent`, `UWDCharacterAnimInstance`, `UWDFirstPersonAnimComponent`, `UWDAgentDefinition`, `UWDAgentSettings` |
| `Weapon/` | `AWDWeapon` 계열, `UWDWeaponAbilities`, `UWDEquipmentComponent`, `WDWeaponHits`(무기 → 플러그인 입력, 피해 규칙), `UWDShotEffects`, 투사체 · 구역 · 장치 |
| `AbilitySystem/` | `UWDAttributeSet`, `UWDGameplayEffect_Damage/Heal/Blinded`, `WDGameplayTags` |
| `UI/` | `AWDLayoutHUD` 계열, `UWDPlayerHUDWidget`, `UWDHUDElementWidget` 20종, `UWDMenuWidget` 8종, `UWDLoadingScreenSubsystem`, `WDUIStyle` |
| `AI/` | `AWDBotController`(+`_Abilities` `_Combat` `_Movement`) |
| `Comms/` | `UWDChatComponent` |
| 플러그인 `Plugins/WDHitRegistration` | `UWDLagCompensation`, `WDPenetration`, `UWDSurfaceSettings` — 게임 클래스를 모르는 사격 판정 |
| 플러그인 `Plugins/WDTacticalPing` | `UWDPingComponent`, `UWDPingSubsystem`, `IWDPingTarget` — 게임은 인터페이스로만 알려 줌(병사 · 폭탄이 구현) |
| `Online/` · `Progression/` | `UWDSessionSubsystem` · `UWDProfileSubsystem`, `UWDProgressionSettings` |
| `Input/` · `Settings/` · `Audio/` | `UWDInputSettings`, `UWDInputConfig` · `UWDGameUserSettings` · `UWDAudioSettings` |

---

## 2. 프레임워크 클래스와 소유 관계

### 2.1 맵별 프레임워크 클래스

| 맵 | GameMode | GameState | PlayerController | PlayerState | HUD |
|---|---|---|---|---|---|
| `L_MainMenu` | `AWDMainMenuGameMode` | (기본) | (기본) | (기본) | `AWDMainMenuHUD` |
| `L_Lobby` | `AWDLobbyGameMode` | `AWDLobbyGameState` | `AWDLobbyPlayerController` | `AWDLobbyPlayerState` | `AWDLobbyHUD` |
| 매치 맵 | `AWDGameMode` | `AWDGameState` | `AWDPlayerController` | `AWDPlayerState` | `AWDHUD` |

### 2.2 매치 중 소유 관계

```mermaid
flowchart TB
    GM["AWDGameMode (서버만)"]
    GS["AWDGameState"]
    PC["AWDPlayerController"]
    PS["AWDPlayerState"]
    CH["AWDCharacter"]
    HUD["AWDHUD (로컬만)"]

    GM -. "씀" .-> GS
    GM -. "씀" .-> PS
    GS --> Bomb["AWDBomb"]

    PC --> Chat["UWDChatComponent"]
    PC --> Ping["UWDPingComponent"]
    PC -- "Possess" --> CH
    PC --- PS

    PS --> ASC["UAbilitySystemComponent"]
    ASC --> Attr["UWDAttributeSet<br/>Health, Armor, IncomingDamage"]

    CH -- "AvatarActor" --> ASC
    CH --> Move["UWDCharacterMovementComponent"]
    CH --> Equip["UWDEquipmentComponent"]
    Equip --> W["AWDWeapon × 슬롯 수"]
    CH --> FPA["UWDFirstPersonAnimComponent"]
    CH --> Cues["Footstep, HealCue, SurgeCue"]

    HUD --> Root["UWDPlayerHUDWidget"]
    HUD --> Ann["UWDRoundAnnouncer"]
    HUD --> Layout["UWDGameLayout (CommonUI)"]
```

- **ASC가 PlayerState에 있는 이유:** 죽고 다시 생성돼도 어빌리티와 속성이 유지됩니다. 새 캐릭터는 `InitAbilityActorInfo`로 아바타만 바뀝니다.
- **봇**은 `AWDBotController`가 같은 `AWDPlayerState` / `AWDCharacter`를 씁니다. 사람과 코드 경로가 같습니다.

---

## 3. 시스템별 구조

### 3.1 매치 · 라운드

`AWDGameMode`는 `AGameMode`의 MatchState(`WaitingToStart → InProgress → WaitingPostMatch`) 위에 자체 라운드 단계 `EWDRoundPhase`를 올린 상태 기계입니다.

| 단계 (`EWDRoundPhase`) | 들어가는 함수 | 끝나는 조건 |
|---|---|---|
| `AgentSelect` | `StartAgentSelect` | `CheckAgentSelectDone`(사람이 모두 고름) 또는 시간 → `EndAgentSelect` |
| `Buy` | `StartRound` | 시간 → `BeginCombat` |
| `Combat` | `BeginCombat` | `CheckElimination` / `HandleRoundTimeUp` / 폭탄 콜백 → `EndRound` |
| `RoundEnd` | `EndRound(Winner, Reason)` | 시간 → `HandleRoundEndOver` → `StartRound` 또는 `FinishMatch` |

- 설치 여부는 별도 단계가 아니라 `FWDRoundInfo::bBombPlanted`. 설치되면 남은 시간이 폭탄 퓨즈로 바뀝니다.
- 남은 시간은 서버 시계 기준 `PhaseEndTime`을 복제하고 클라이언트가 계산합니다(타이머 복제 없음).
- 라운드 수 · 시간 · 돈은 `FWDRoundRules`. `BP_GameMode`의 `RulesPresets`에 이름으로 두고 URL `?Rules=`로 고릅니다.
- **모드** `EWDMatchMode`: `Normal`(사람 두 팀) / `Bots`(사람 한 팀). 봇 수는 URL `Bots0` · `Bots1`, 유지는 `UpdateBots`.

### 3.2 캐릭터 · 외형

| 클래스 | 메모 |
|---|---|
| `AWDCharacter` | 1인칭 리그(`FirstPersonRig` → `FirstPersonMesh` → `FirstPersonSleeves`), 3인칭 `Mesh`, 사망 · 버프 상태 |
| `UWDCharacterMovementComponent` | 든 무기의 이동 속도 배율 |
| `UWDCharacterAnimInstance` | 3인칭. 무기별 클립은 `UWDThirdPersonAnimSet`(`DA_ThirdPersonAnims_*`), 발 동기 마커로 보폭 맞춤 |
| `UWDFirstPersonAnimComponent` | 1인칭 흔들림 · 반동 · 키 동작(꺼내기, 살펴보기, 베기) |

**외형 적용 (`AWDCharacter::ApplyAppearance`)**
- `FWDAgentAppearance` = `BodyParts`(같은 스켈레톤 메시들, `Mesh`를 리더 포즈로 따름) + `Headwear`(머리 뼈에 부착) + 색 4개.
- 색 `SkinTone` · `TopColor` · `BottomColor` · `GearColor`는 머티리얼 파라미터 이름과 같습니다. RGB = 목표 평균 색(리니어), A = 섞는 양.
- 부위마다 MID를 만들어 넣고, 1인칭 팔 · 소매에도 같은 값을 넣습니다. 색이 없는 요원은 MID를 만들지 않습니다.
- 데디케이티드 서버에선 부위를 만들지 않습니다.

### 3.3 무기

```mermaid
classDiagram
    AActor <|-- AWDWeapon
    AWDWeapon <|-- AWDProjectileWeapon
    AWDProjectileWeapon <|-- AWDWeapon_Grenade
    AWDWeapon <|-- AWDBombWeapon
    AWDWeapon <|-- AWDDeviceWeapon
    AWDDeviceWeapon <|-- 장치들
    class AWDWeapon {
        Slot : EWDWeaponSlot
        FireAbility, AltFireAbility
        MagazineSize, PenetrationDepth
        CanFire(Now, bServerCheck)
        MulticastFired(FWDShot)
    }
    class 장치들 {
        Dash, LaunchPad, Heal, Shield
        Revive, Scan, Barrage, Boost
        Surge, SmokeStealth, FogOrb, FogZone
    }
```

```mermaid
classDiagram
    UGameplayAbility <|-- UWDWeaponAbility
    UWDWeaponAbility <|-- UWDGameplayAbility_FireWeapon
    UWDWeaponAbility <|-- UWDGameplayAbility_LaunchProjectile
    UWDWeaponAbility <|-- UWDGameplayAbility_UseDevice
    UWDWeaponAbility <|-- UWDGameplayAbility_Reload
    UWDGameplayAbility_FireWeapon <|-- FireWeaponAlt
    UWDGameplayAbility_LaunchProjectile <|-- LaunchProjectileAlt
    UWDGameplayAbility_UseDevice <|-- UseDeviceAlt
    UWDGameplayAbility_UseDevice <|-- UseDeviceAtOnce
```

- **무기가 동작을 고릅니다.** 무기 BP의 `FireAbility` / `AltFireAbility`에 어빌리티 클래스를 넣으면 장착 때 ASC에 부여됩니다.
- **슬롯** `EWDWeaponSlot`: `Primary`(1) `Secondary`(2) `Melee`(3) `Bomb`(4) `Ability1`(C) `Ability2`(Q) `Signature`(E) `Ultimate`(X). 칼은 전용 클래스 없이 `Melee` 슬롯 `AWDWeapon` BP.
- **장비** `UWDEquipmentComponent`: 슬롯별 무기 배열과 든 무기를 복제(`OnRep_Weapons`, `OnRep_CurrentWeapon`), `OnWeaponChanged` 방송.
- **상점** `UWDWeaponCatalog`(무기 · 방어구 가격), **기본 지급** `UWDLoadout`. 구매는 `AWDGameMode::BuyWeapon` 등이 `EWDBuyResult`로 결과를 돌려줍니다.
- **투사체** `AWDProjectile` → `Explosive` · `Flash`(→ `Nearsight`) · `Slow` · `Smoke`. **구역** `AWDFogZone` · `AWDSlowZone` · `AWDShieldWall` · `AWDLaunchPad`, 각각 월드 서브시스템이 목록을 관리합니다.
- **관통** `WDWeaponHits::TraceBullet` → 플러그인 `WDPenetration::TraceBullet`: 벽 최대 3장, `PenetrationDepth` × 표면 배율(`UWDSurfaceSettings`, 물리 머티리얼 SurfaceType1~6, 값은 DefaultGame.ini). `ImpenetrableTag`가 붙은 액터(바리게이트)는 못 뚫습니다.

### 3.4 GAS · 요원 능력

| 요소 | 내용 |
|---|---|
| 속성 `UWDAttributeSet` | `Health` `MaxHealth` `Armor` `MaxArmor`(복제), `IncomingDamage`(서버 전용 메타) |
| 피해 처리 | `PostGameplayEffectExecute`: `IncomingDamage`를 방어구 → 체력 순으로 깎고 `OnDamaged`, 0이면 `OnOutOfHealth` |
| 이펙트 | `UWDGameplayEffect_Damage`(SetByCaller), `_Heal`(지속), `_Blinded` |
| 태그 | `Ability.Weapon.Fire/Reload/Launch/Use`, `State.Reloading/Blinded/Healing` |

**요원 능력 = C/Q/E/X 슬롯의 장치 무기.**
- `UWDAgentDefinition::Abilities`는 `FWDAgentAbility` 배열: `WeaponClass`, `ChargesPerRound`, `Price`, `RechargeTime`, `UltimateCost`.
- 충전 수는 무기 탄창입니다(`MagazineSize` = 최대). 라운드 시작에 `GrantRoundAbilityCharges`가 무료 충전을 채웁니다.
- 궁극기는 `AWDPlayerState::UltimatePoints`, `AddUltimatePoints`로 쌓입니다.
- 요원 배정은 `ChooseAgent` → `GiveAbilities`.

| 요원 | 데이터 에셋 | 능력 BP |
|---|---|---|
| 볼트 (돌파) | `DA_Agent_Entry` | Flashbang, BreachDash, GasPad, Adrenaline |
| 아틀라스 (전략) | `DA_Agent_Strategist` | SmokeDrop, SmokeStealth, TearGas, Jammer |
| 워든 (수호) | `DA_Agent_Guardian` | Barricade, MedKit, RazorWire, Defibrillator |

### 3.5 봇

- `AWDBotController : AAIController`. 비헤이비어 트리 없이 타이머로 `Think()`를 돌립니다(표적이 있으면 `CombatThinkInterval`).
- 인지는 `UAIPerceptionComponent`(시야). 이동은 내비 메시.
- 파일 분할: 본체(빙의 · 사망 처리) / `_Combat`(조준 · 사격) / `_Movement`(경로 · 폭탄 지점) / `_Abilities`(능력 사용 조건).
- 사람과 같은 RPC 없는 서버 경로(`BuyWeapon`, 어빌리티 발동)를 직접 부릅니다.
- 심리스 이동 때 데려가지 않습니다([4.1](#41-맵-이동-심리스)).

### 3.6 UI

```mermaid
classDiagram
    AHUD <|-- AWDLayoutHUD
    AWDLayoutHUD <|-- AWDHUD
    AWDLayoutHUD <|-- AWDMenuHUD
    AWDMenuHUD <|-- AWDMainMenuHUD
    AWDMenuHUD <|-- AWDLobbyHUD
    UCommonActivatableWidget <|-- UWDGameLayout
    UCommonActivatableWidget <|-- UWDMenuWidget
    UWDMenuWidget <|-- 메뉴8종
    UUserWidget <|-- UWDHUDElementWidget
    UWDHUDElementWidget <|-- HUD요소20종
    class 메뉴8종 {
        MainMenu, Lobby, AgentSelect, BuyMenu
        GameMenu, Settings, Chat, Map
    }
    class HUD요소20종 {
        Vitals, WeaponInfo, Abilities, Crosshair
        Minimap, WorldMarkers, Killfeed, Scoreboard
        MatchStatus, MatchBanner, Bomb, Notice ...
    }
```

- **HUD 요소 계약:** `UWDHUDElementWidget`은 `SetGameState` / `SetPlayerState` / `SetCharacter`로 대상을 받고, 훅(`OnGameStateChanged` 등)에서 델리게이트를 구독합니다. 틱에서 상태를 읽지 않습니다.
- **배치:** `UWDPlayerHUDWidget`이 `ElementClasses` 순서(= 겹침 순서)대로 만들고, 요소마다 `UOverlay` 겉 상자로 감쌉니다(`ElementHolders`).
- **단계별 숨김:** `RefreshScoreboard`가 겉 상자를 `Collapsed`로 접습니다. 투명도가 아니라 접는 이유는 직접 그리는 요소(미니맵)가 `RenderOpacity`를 무시하기 때문입니다.
- **메뉴:** `UWDGameLayout`의 CommonUI 층에 `UWDMenuWidget`을 push. 플레이어 컨트롤러의 화면 요청 이벤트로 엽니다.
- **로딩:** `UWDLoadingScreenSubsystem`(GameInstance). 심리스 이동은 뷰포트 오버레이, 하드 로딩은 MoviePlayer.
- **무대:** `AWDMenuStage`는 복제되지 않는 로컬 액터. `Showroom`(메인 메뉴) / `Lobby` / `Victory`(결과, 요원 선택 배경 겸용).

### 3.7 기타 서브시스템

| 시스템 | 클래스 | 위치 · 메모 |
|---|---|---|
| 채팅 | `UWDChatComponent` | PlayerController. 전체 / 팀 채널 RPC |
| 핑 | `UWDPingComponent` + `UWDPingSubsystem`(플러그인) | PlayerController + World. 위치 / 적 / 목표물(폭탄) |
| 아나운서 | `UWDRoundAnnouncer` | AWDHUD. `OnPhaseChanged`만 구독 |
| 세션 | `UWDSessionSubsystem` | GameInstance. 로비 + 빈자리일 때만 광고 |
| 진행도 | `UWDProfileSubsystem` + `UWDProfileSaveGame` | GameInstance. 로컬 저장, 서버는 `MatchProgress`만 쌓음 |
| 입력 | `UWDInputSettings` → `UWDCharacterInputConfig`, `UWDPlayerInputConfig` | Enhanced Input, 재지정 `UWDKeyBindingWidget` |
| 사용자 설정 | `UWDGameUserSettings` | 감도, 시야각, 음량(사운드 믹스), 렌더 배율 |
| 사격 연출 | `UWDShotEffects` | World(Tickable). 탄도 · 탄흔 · 다른 클라이언트 사격 재생 |
| 지연 보상 | `UWDLagCompensation`(플러그인) | World. 등록된 액터(캐릭터) 캡슐 샘플 기록 · 되감기 |

> ⚠️ `ServerSetProfile`은 클라이언트가 보낸 XP를 검증 없이 받습니다. 공개 서버로 가려면 서버 쪽 저장으로 바꿔야 합니다.

---

## 4. 호출 경로

### 4.1 맵 이동 (심리스)

```mermaid
sequenceDiagram
    participant L as AWDLobbyGameMode
    participant T as L_Transition
    participant M as AWDGameMode
    L->>L: 카운트다운 끝 → TravelToMatch
    L->>T: ServerTravel 맵?listen?FromLobby?Rules=?Mode=?Bots0=?Bots1=
    Note over L,T: AWDLobbyPlayerState::CopyProperties<br/>팀, 요원 → AWDPlayerState
    T->>M: InitGame에서 URL 옵션 읽음
    M->>M: 봇 새로 생성(UpdateBots), 요원 확인
    M->>M: FinishMatch → PostMatchDuration 뒤
    M->>L: ServerTravel L_Lobby?Mode=?Bots0=
    Note over M,L: AWDPlayerState::CopyProperties<br/>팀, 요원, MatchProgress(XP)
```

- **봇 제외:** `AWDGameMode::GetSeamlessTravelActorList`가 봇 PlayerState를 목록에서 빼고 `GameState->RemovePlayerState`도 합니다. GameState는 전환 맵까지 따라가므로 PlayerArray에 남으면 지워진 칸 때문에 크래시가 납니다.
- **PIE:** 심리스가 기본 꺼짐. `net.AllowPIESeamlessTravel 1`로 시험하고 끝나면 0.

### 4.2 라운드 진행

```mermaid
stateDiagram-v2
    [*] --> WaitingToStart
    WaitingToStart --> AgentSelect: ReadyToStartMatch → StartAgentSelect
    AgentSelect --> Buy: EndAgentSelect → StartRound
    Buy --> Combat: BeginCombat
    Combat --> RoundEnd: EndRound
    RoundEnd --> Buy: HandleRoundEndOver → StartRound
    RoundEnd --> WaitingPostMatch: FinishMatch
    WaitingPostMatch --> [*]: ServerTravel 로비
```

| `EndRound`를 부르는 곳 | 조건 |
|---|---|
| `CheckElimination` | 한 팀 전멸 (설치 후 공격팀 전멸은 폭탄이 남아 계속) |
| `HandleRoundTimeUp` | 시간 끝, 미설치 → 수비 승 |
| `HandleBombDefused` / `HandleBombDetonated` | 해체 → 수비 승 / 폭발 → 공격 승 |
| `VoteSurrender` → `EndSurrenderVote` | 항복 가결 → `FinishMatch` |

`EndRound`는 점수 · 라운드 기록을 쓰고 `PayRoundIncome`으로 돈을 줍니다. 각 단계 전환은 `AWDGameState`에 기록되어 `OnPhaseChanged`가 서버와 클라이언트 모두에서 울립니다.

### 4.3 사격 한 발

```mermaid
sequenceDiagram
    participant C as 소유 클라이언트
    participant S as 서버
    participant O as 다른 클라이언트
    C->>C: 입력 → ASC가 FireAbility 발동 (예측 키)
    C->>C: ActivateAbility → TraceShot<br/>WDWeaponHits::TraceBullet (퍼짐, 관통)
    C->>C: OnTargetDataReady: 탄약 소모, 총구 · 탄착 즉시 연출
    C->>S: CallServerSetReplicatedTargetData
    S->>S: OnTargetDataReady → CanFire(Now, bServerCheck)
    S->>S: ApplyHits → 탄마다 GetHitDamageScale<br/>(사거리, MeasureWalls로 벽 두께)
    S->>S: UWDLagCompensation::IsHitWhereShooterSawIt<br/>(되감기, WDPenetration::MeasureWalls)
    S->>S: WDWeaponHits::ApplyHit<br/>→ GE_Damage (SetByCaller)
    S-->>O: Weapon->MulticastFired(FWDShot) 비신뢰
    O->>O: UWDShotEffects::PlayShot (연출만, 피해 없음)
```

투척(`LaunchProjectile`)과 장치(`UseDevice`)도 같은 틀입니다: 소유 클라이언트가 바로 연출하고, 서버가 생성 · 적용하고, `MulticastFired`로 나머지에 알립니다.

### 4.4 피해에서 라운드 끝까지

```mermaid
sequenceDiagram
    participant A as UWDAttributeSet
    participant Ch as AWDCharacter
    participant GM as AWDGameMode
    participant PC as AWDPlayerController
    A->>A: PostGameplayEffectExecute<br/>IncomingDamage → Armor → Health
    A->>Ch: OnDamaged → ClientReceivedDamage / ClientConfirmedHit
    A->>Ch: OnOutOfHealth → HandleOutOfHealth
    Ch->>GM: CharacterDied(Victim, Instigator, Causer)
    GM->>GM: 보상(RewardPlayer), 궁극기 점수, 전적
    GM->>PC: ClientAddKillfeedEntry (모두에게)
    GM->>GM: CheckElimination → EndRound
```

### 4.5 구매

```
BuyMenu 버튼 → AWDPlayerController::ServerBuyWeapon
            → AWDGameMode::BuyWeapon (단계 · 구역 · 돈 확인) → EWDBuyResult
            → 성공: 장비 지급, PlayerState::Money 복제 → OnMoneyChanged
            → 실패: ClientBuyFailed(Result)
```

능력 충전(`ServerBuyAbilityCharge` → `BuyAbilityCharge`), 방어구(`ServerBuyArmor` → `BuyArmor`), 판매도 같은 모양입니다.

---

## 5. 네트워크

**원칙**
- 상태 쓰기는 서버(GameMode)만. GameState · PlayerState의 세터는 서버 전용입니다.
- 클라이언트는 Server RPC로 요청만 하고, 결과는 복제 → `OnRep_*` → 델리게이트로 받습니다.
- OnRep 함수는 서버에서도 직접 불러 델리게이트가 양쪽에서 같은 시점에 울리게 합니다.
- 연출은 비신뢰 멀티캐스트 또는 소유자 RPC. 게임 결과에 영향이 없어야 합니다.

### 복제 상태

| 상태 | 소유 | OnRep → 델리게이트 |
|---|---|---|
| 라운드 단계, `PhaseEndTime`, 설치 여부 | `AWDGameState` | `OnRep_Phase` → `OnPhaseChanged` |
| 점수, 라운드 기록 | `AWDGameState` | `OnRep_Scores` → `OnScoresChanged` |
| 요원 명단 | `AWDGameState` | `OnRep_Agents` → `OnAgentsChanged` |
| 폭탄 | `AWDGameState` | `OnRep_Bomb` → `OnBombChanged` |
| 상점 카탈로그 | `AWDGameState` | `OnRep_WeaponCatalog` → `OnWeaponCatalogChanged` |
| 팀 | `AWDPlayerState` | `OnTeamChanged`(+ GameState `OnLocalTeamChanged`) |
| 돈, 궁극기 점수 | `AWDPlayerState` | `OnMoneyChanged`, `OnUltimatePointsChanged` |
| 요원, 생존, 전적, 방어구 구매 | `AWDPlayerState` | `OnRep_Agent` · `OnRep_Alive` · `OnRep_Stats` → `OnInfoChanged` 등 |
| 체력, 방어구 | `UWDAttributeSet` | `OnRep_Health` 등 → GAS 속성 변경 델리게이트 |
| 무기 목록, 든 무기 | `UWDEquipmentComponent` | `OnRep_Weapons` · `OnRep_CurrentWeapon` → `OnWeaponChanged` |
| 탄약, 되팔기 값, 충전 시간 | `AWDWeapon` | `COND_OwnerOnly` |
| 로비 | `AWDLobbyGameState` | `OnRep_Lobby` → `OnLobbyChanged` |

### RPC

| 종류 | 함수 |
|---|---|
| Server (`AWDPlayerController`) | `ServerBuyWeapon` `ServerSellWeapon` `ServerBuyArmor` `ServerSellArmor` `ServerBuyAbilityCharge` `ServerChooseAgent` `ServerStartBombAction` `ServerStopBombAction` `ServerDropHeld` `ServerRequestTeamChange` `ServerVoteSurrender` `ServerCycleSpectate` `ServerUseMapTarget` `ServerSetProfile` |
| Server (`AWDLobbyPlayerController`) | `ServerSelectMap` `ServerStartMatch` `ServerChangeTeam` `ServerChangeBots` `ServerChooseAgent` `ServerSetPlayerName` |
| Client | `ClientBuyFailed` `ClientTeamChangeResult` `ClientSurrenderVote` `ClientAddKillfeedEntry` `ClientFlashed` `ClientReceivedDamage` `ClientConfirmedHit` `ClientReceivedReward` |
| Multicast | `AWDWeapon::MulticastFired` · `MulticastReloaded`(비신뢰), `AWDCharacter::MulticastRevived`(신뢰) |

### 실행 위치

| 서버만 | 클라이언트만 | 양쪽 |
|---|---|---|
| GameMode, 봇, 피해 적용, 지연 보상 판정, 구매 처리 | HUD, 메뉴, 메뉴 무대, 로딩 화면, 프로필 저장, 사격 연출 재생 | GameState/PlayerState 델리게이트, 어빌리티 예측, 장비 OnRep |

---

## 6. 데이터와 설정

### 프로젝트 설정 (`UDeveloperSettings`)

| 클래스 | 프로젝트 세팅 이름 | 내용 |
|---|---|---|
| `UWDAgentSettings` | MultiFPS Agents | `Agents`(화면 순서), `DefaultAgent` |
| `UWDMapSettings` | MultiFPS Maps | 메뉴 · 로비 맵, `MatchMaps`(이름, 로딩 배치도), 최대 인원, 포트 |
| `UWDSurfaceSettings` | Hit Registration Surfaces | 표면별 관통 배율(플러그인) |
| `UWDProgressionSettings` | MultiFPS Progression | 최대 레벨, 레벨 곡선 |
| `UWDAudioSettings` | MultiFPS Audio | 음량 분류 → 사운드 클래스 |
| `UWDInputSettings` | MultiFPS Input | 입력 설정 데이터 에셋 |
| `UWDLoadingScreenSettings` | — | 팁, 최소 표시 시간 |

### 데이터 에셋 · BP

| 에셋 | 클래스 | 경로 |
|---|---|---|
| 요원 | `UWDAgentDefinition` | `/Game/Data/Agents/DA_Agent_*` |
| 상점 | `UWDWeaponCatalog` | `/Game/Data/DA_WeaponCatalog` |
| 기본 지급 | `UWDLoadout` | `/Game/Data/DA_Loadout_Default` |
| 3인칭 자세 | `UWDThirdPersonAnimSet` | `/Game/Data/Animations/DA_ThirdPersonAnims_*` |
| 무기 | `AWDWeapon` 하위 BP | `/Game/Blueprints/Weapons/BP_Weapon_*` |
| 능력 | `AWDDeviceWeapon` 등 하위 BP | `/Game/Blueprints/Abilities/BP_Ability_*` |
| 규칙 프리셋 | `AWDGameMode` 하위 BP | `/Game/Blueprints/Game/BP_GameMode` |

### 맵

| 맵 | GameMode | 메모 |
|---|---|---|
| `L_MainMenu` | `AWDMainMenuGameMode` | 시작 맵, `Showroom` 무대 |
| `L_Lobby` | `AWDLobbyGameMode` | `Lobby` 무대 |
| `L_Outpost` | `AWDGameMode` | 매치 맵, 맵 밖 `Victory` 무대 |
| `L_TestRange` | `AWDGameMode` | 시험용 매치 맵, 맵 밖 `Victory` 무대 |
| `L_Transition` | — | 심리스 전환 맵 |
| `L_WeaponShowcase` | — | 무기 · 요원 진열(시뮬레이트용) |

---

## 7. 확장 방법

### 새 능력
1. 동작이 새로우면 C++: `AWDDeviceWeapon` 하위(설치 · 사용형) 또는 `AWDProjectileWeapon` 하위(투척형). 생성 액터(구역 · 투사체)도 클래스로, 목록이 필요하면 월드 서브시스템.
2. 발동 방식이 다르면 `UWDGameplayAbility_UseDevice` / `_LaunchProjectile` 하위 어빌리티.
3. BP `BP_Ability_<이름>`: `Slot`, `MagazineSize`, `FireAbility`, 아이콘, 소리.
4. `DA_Agent_*`의 `Abilities`에 `FWDAgentAbility` 추가. `UWDAgentDefinition::IsDataValid`가 슬롯 중복 등을 검사합니다.
5. 아이콘 `SourceArt/SkillIcons/make_icons.py`, 3인칭 자세 `Tools/Animation/make_device_anim_sets.py`.
6. 봇 사용 조건 `AI/WDBotController_Abilities.cpp`.
7. 확인: `WDAgent 이름`, `WDFillAbilities`, `SelectSlot N`.

### 새 요원
1. 능력 4개(위).
2. `DA_Agent_<이름>` 생성 → `UWDAgentSettings::Agents`에 추가.
3. 외형 · 색: `Tools/Portraits/set_agent_appearance.py`의 `AGENTS` · `COLORS`, `render_portraits.py`의 `AGENTS` · `AGENT_DATA`.
4. 초상화 파이프라인([8](#8-도구)). 배경색은 `UWDAgentSelectWidget`의 역할 색과 맞춤.
5. 글은 `LOCTEXT` → GatherText → `ko/Game.po` 번역 → GatherText 다시.

### 새 무기
1. `BP_Weapon_<이름>`(`AWDWeapon` 하위 BP): 스탯, `Slot`, `FireAbility`, 1인칭 손잡이, `DA_ThirdPersonAnims_*`, 효과.
2. `DA_WeaponCatalog`에 가격과 함께(무료면 `DA_Loadout_Default`).
3. 상점 아이콘 `/Game/UI/ShopIcons`, 이동 속도 `Tools/Weapons/set_move_speeds.py`.
4. `L_WeaponShowcase`에서 1 · 3인칭 손 모양 확인, PIE에서 `WDBuy 이름`.

### 새 매치 맵
1. 팀별 PlayerStart, `AWDBombSite` A/B, `AWDMapInfo`(지역 이름, 미니맵), NavMesh.
2. 맵 밖에 `AWDMenuStage`(`Lineup = Victory`) + 바닥.
3. `UWDMapSettings::MatchMaps`에 추가(로딩 배치도 `/Game/Maps/Images/T_Map_*`).
4. 미니맵: `Tools/Map/export_level.py` → `draw_map.py` → `place_map_info.py`.

### 새 HUD 요소
1. `UWDHUDElementWidget` 하위 클래스. 대상 설정 훅에서 델리게이트 구독, 해제도 같은 훅에서.
2. `UWDPlayerHUDWidget` 생성자의 `ElementClasses`에 겹침 순서대로 추가.
3. 요원 선택 · 결과 화면에서 보여야 하면 `RefreshScoreboard`의 남길 목록에 추가.

---

## 8. 도구

`Tools/` 스크립트는 다시 돌려도 결과가 같게(덮어쓰기 / 건너뛰기) 만듭니다. 실행 방법은 각 파일 머리말에 있습니다.

| 폴더 | 스크립트 | 실행 |
|---|---|---|
| `Portraits/` | `set_agent_appearance.py` | 에디터 콘솔 `py` |
| | `render_portraits.py` | 에디터 끄고 `UnrealEditor-Cmd -run=pythonscript -AllowCommandletRendering` |
| | `compose_portraits.py` | `py -3` (Pillow) |
| | `import_portraits.py` | 에디터 `py` 또는 커맨드릿 |
| `Character/` | `add_recolor_params.py` — 머티리얼에 부위 색 파라미터 | 에디터 `py` |
| `Map/` | `build_outpost.py`, `dress_*.py`, `export_level.py`, `draw_map.py`, `place_map_info.py`, `make_weapon_showcase.py` 등 | 머리말 참고 |
| `Weapons/` | `set_knife_actions.py`, `set_move_speeds.py`, `set_sniper_bolt.py`, `add_inspect_input.py` | 에디터 `py` |
| `Animation/` | `add_foot_sync_markers.py`, `make_device_anim_sets.py` | 에디터 `py` |
| `Physics/` | `make_physical_materials.py` | 에디터 또는 커맨드릿 |

---

## 9. 코드 규칙

자세한 것은 [CLAUDE.md](../CLAUDE.md).

- **경고 = 에러.** 이름 가림(C4456/C4458/C4459) 주의: `WDUIStyle`의 `Text` `Row` `Panel` `Button` `Money`, `UWidget::Slot`과 같은 이름 금지.
- **폴링 금지.** 이벤트(델리게이트) 기반, 연속값만 저빈도 타이머.
- **서버 권한.** 상태는 GameMode가 쓰고, 클라이언트는 RPC로 요청.
- **화면 글은 `LOCTEXT` / `NSLOCTEXT`.** 번역하지 않을 글은 `FText::AsCultureInvariant`.
- **주석은 한국어.** 이유 · 제약 · 단위 · 숨은 동작만.
- **헤더 변경**(UPROPERTY, 구조체)은 Live Coding으로 안 됨 — 에디터를 끄고 `MultiFPSEditor` 빌드.

# WD Tactical Ping

멀티플레이 팀 게임의 **핑(위치 · 적 · 목표물 표시)** 플러그인입니다. 핑이 무엇을 가리키는지는 서버가 정하고, 같은 팀에게만 보냅니다. 게임 클래스는 인터페이스 하나(`IWDPingTarget`)로만 연결됩니다.

- 엔진: Unreal Engine 5.8, C++ 런타임 모듈 1개 (Iris 복제 지원)
- 의존: `Core` · `CoreUObject` · `Engine` · `AIModule`(팀 구분 `FGenericTeamId`). 게임 모듈에는 의존하지 않습니다.
- 사용처: 5대5 전술 FPS MultiFPS. 사람의 핑, 봇의 적 발견 알림, 봇 분대가 사람의 핑을 따라 움직이는 기능
- 검증: 자동화 테스트 3개, 헤드리스 봇 경기 통합 확인

---

## 해결하는 문제

음성 채팅 없이도 팀이 소통할 수 있어야 합니다. 동시에 핑이 **정보 누설 통로**가 되면 안 됩니다.

| 위험 | 이 플러그인의 대응 |
|---|---|
| 벽 너머 적에 핑을 찍어 위치가 드러남(사실상 월핵) | 서버가 핑 찍은 사람의 눈 위치에서 대상이 보이는지 다시 검사합니다. 안 보이면 적 핑이 아니라 지점 핑으로 낮춥니다. |
| 상대 팀 클라이언트가 핑 데이터를 엿봄 | 핑은 복제 액터가 아니라, **같은 팀 컨트롤러에만 보내는 Client RPC**로 전달합니다. 상대 팀 머신에는 데이터 자체가 가지 않습니다. |
| 주운 폭탄에 남은 마커로 소지자 위치가 드러남 | 대상이 "더 이상 표시 불가"(`IsPingMarkable`)가 되면 마커를 숨깁니다. |
| 핑 도배 | 3초에 3개로 제한합니다. 막힌 입력은 기록하지 않아서, 버튼을 계속 눌러도 제한 시간이 늘어나지 않습니다. |

## 동작 흐름

```mermaid
sequenceDiagram
    participant C as 핑 찍는 클라이언트
    participant S as 서버 (UWDPingSubsystem)
    participant T as 같은 팀 클라이언트
    C->>C: 시점 트레이스 (자기 몸 · 무기 제외)
    C->>S: ServerPing(맞힌 지점, 맞힌 액터)
    S->>S: 도배 제한 · 거리 확인
    S->>S: 분류: 근처 목표물? → 맞힌 액터와 부모에게 IWDPingTarget으로 질문
    S->>S: 폰 눈 위치에서 가시성 재검사 (안 보이면 지점 핑으로)
    S->>T: ClientReceivePing (같은 팀만)
    T->>T: 받는 쪽 필터(게임 규칙) → 저장 · 소리 · OnPingsChanged
    T->>T: 가장 빠른 만료 시각에 맞춘 타이머 하나로 정리
```

클라이언트가 보내는 건 "어디를 맞혔나"뿐입니다. "이게 적이다"라는 주장은 받지 않습니다.

## 설계 판단

### 1. 게임과의 연결: 인터페이스 (`IWDPingTarget`)
분리하기 전에는 서브시스템이 `Cast<AWDCharacter>`, `AWDGameState::GetBomb()`, `AWDFogZone`을 직접 불렀습니다. 그래서 핑 코드가 이 게임 밖에서는 쓸 수 없는 상태였습니다.

| 고려한 방법 | 판단 |
|---|---|
| 게임이 서브클래스로 분류 함수를 덮어씀 | 분류 규칙이 서브시스템 한 곳에 몰립니다. 대상이 추가될 때마다 그곳을 고쳐야 합니다. |
| GameplayTag로 대상 종류 표시 | 종류는 표시할 수 있지만, "지금 죽었나", "누가 들고 있나" 같은 상태는 따로 물어봐야 합니다. |
| **대상이 인터페이스를 구현 (선택)** | 자기 상태는 대상 자신이 가장 잘 압니다. 새 목표물(깃발, 장치 등)을 추가할 때 플러그인을 고칠 필요가 없습니다. |

```cpp
class IWDPingTarget
{
    virtual EWDPingKind GetPingKind(FGenericTeamId PingerTeam) const; // 이 팀의 핑에게 나는 무엇인가
    virtual bool IsPingMarkable() const;                              // 지금 마커를 보여도 되나
    virtual float GetPingSnapRadius() const;                          // 근처 핑도 받을 반경
};
```

MultiFPS에서는 병사(`AWDCharacter`: 살아 있는 다른 팀이면 적)와 폭탄(`AWDBomb`: 바닥에 있으면 목표물, 반경 2m 스냅, 주워지면 숨김)이 이 인터페이스를 구현합니다. 팀은 엔진 표준인 `IGenericTeamAgentInterface`로 구분하므로, 플러그인은 게임의 PlayerState 클래스를 알 필요가 없습니다.

### 2. 게임 규칙은 받는 쪽 필터로
"적의 짙은 안개 안에서는 팀 핑을 못 받는다" 같은 규칙은 게임마다 다릅니다. 컴포넌트에 `ReceiveFilter` 델리게이트를 두고, 게임이 이를 연결해 쓰도록 했습니다.

```cpp
PingComponent->ReceiveFilter.BindWeakLambda(this, [this](const FWDPing&)
{
    return !UWDFogZoneSubsystem::IsPawnFogged(GetPawn());
});
```

### 3. 작은 목표물은 등록식 스냅
폭탄처럼 작은 물체는 정확히 맞히기 어렵습니다. 핑을 찍을 때마다 월드를 뒤지는 대신, 목표물이 `BeginPlay`에서 스스로 등록(`RegisterSnapTarget`)하도록 했습니다. 이렇게 하면 검사 비용이 등록된 목표물 수에 비례합니다.

### 4. 매 프레임 검사 없음
받은 핑의 만료는 Tick에서 확인하지 않습니다. 가장 빨리 만료되는 핑의 시각에 맞춘 타이머 하나로 처리하고, 정리할 때마다 다음 타이머를 다시 맞춥니다. 핑이 없으면 타이머도 없습니다.

### 5. 봇 알림은 사람보다 보수적으로
봇은 찾은 적을 알리지만(`PingEnemy`) 다음 조건에서는 알리지 않습니다.
- 같은 봇이 15초 안에 이미 알림
- 같은 팀 봇 전체가 5초 안에 이미 알림
- 팀이 이미 15m 안의 적을 표시해 둠

봇 9명이 동시에 같은 적을 외쳐 화면이 마커로 덮이는 일을 막기 위한 조건입니다.

## 게임에 붙이기

```cpp
// 1) PlayerController에 컴포넌트
PingComponent = CreateDefaultSubobject<UWDPingComponent>(TEXT("PingComponent"));
// 입력에서
PingComponent->RequestPing();

// 2) PlayerState가 팀을 알려 줌 (엔진 표준)
class AMyPlayerState : public APlayerState, public IGenericTeamAgentInterface { ... };

// 3) 적 · 목표물이 인터페이스 구현
class AMyCharacter : public ACharacter, public IWDPingTarget
{
    virtual EWDPingKind GetPingKind(FGenericTeamId PingerTeam) const override
    {
        return IsDead() || GetGenericTeamId() == PingerTeam ? EWDPingKind::Location : EWDPingKind::Enemy;
    }
    virtual bool IsPingMarkable() const override { return !IsDead(); }
};

// 4) HUD: 목록을 그리고 변경을 듣는다
for (const UWDPingComponent::FShownPing& Shown : PingComponent->GetPings())
{
    FVector Where;
    if (Shown.Ping.GetShownLocation(Where)) { /* 마커 */ }
}
PingComponent->OnPingsChanged.AddUObject(this, &ThisClass::Redraw);

// 5) (선택) 봇 분대가 사람의 핑을 따르기
GetWorld()->GetSubsystem<UWDPingSubsystem>()->OnPlayerPinged.AddUObject(...);
```

## 테스트

`Source/WDTacticalPing/Private/Tests/WDTacticalPingTests.cpp`

| 테스트 | 확인하는 것 |
|---|---|
| `SpamLimit` | 창 안 4번째 핑 거부, 막힌 입력은 기록 안 함, 창이 지나면 다시 허용 |
| `ShownLocation` | 지점 핑은 지점 조금 위에 표시 |
| `TargetContract` | 테스트용 대상(`AWDPingTestTarget`)으로 팀별 종류 판정, 표시 불가 시 마커 숨김 |

```
UnrealEditor-Cmd <프로젝트>.uproject -ExecCmds="Automation RunTests WD.TacticalPing; Quit" -unattended -nullrhi
```

**통합 확인:** 헤드리스 봇 경기(`L_Outpost`, 5대5, 4분)에서 사람 핑(치트 `WDPingSite A`)이 팀에 전송되고, 봇의 적 발견 알림 21회가 간격 제한 안에서 나가는 것을 로그로 확인했습니다.

## 분리하며 만난 문제: 리다이렉트가 이어지지 않음

클래스를 게임 모듈에서 플러그인으로 옮기면, 기존 에셋이 옛 경로를 찾지 못하도록 `ClassRedirects`를 추가해야 합니다. `/Script/MultiFPS.WDPingComponent → /Script/WDTacticalPing.WDPingComponent`를 넣었지만, 플레이어 컨트롤러 BP에 설정해 둔 핑 소리 3개가 비어 있었습니다.

- **발견:** PIE를 켜기 전에 헤드리스 에디터 Python으로 BP의 기본 객체를 읽어 핑 소리 값을 확인했습니다. 값이 `None`이었고, 로그에 `Unable to load PingComponent ... class does not exist`가 남아 있었습니다.
- **원인:** 이 BP는 전신 프로젝트(WarDogs)에서 복사한 것이라 `/Script/WarDogs.WDPingComponent`를 가리키고 있었습니다. 패키지 리다이렉트(`WarDogs → MultiFPS`)와 클래스 리다이렉트는 **이어서 적용되지 않습니다.**
- **해결:** 옛 경로에서 바로 가는 리다이렉트(`/Script/WarDogs.WDPingComponent → /Script/WDTacticalPing.WDPingComponent`)를 추가한 뒤 다시 확인해 소리 3개가 모두 복원됐습니다.
- **교훈:** 모듈을 옮길 때는 빌드 통과만으로 끝내지 말고, 해당 클래스를 쓰는 에셋을 실제로 불러와 값을 확인해야 합니다.

## 한계와 다음 단계
- 핑 종류는 위치 · 적 · 목표물 3가지로 고정되어 있습니다. "위험", "여기 지킨다" 같은 의도 핑을 추가하려면 `EWDPingKind`를 GameplayTag로 바꾸는 것이 다음 단계입니다.
- HUD 마커와 미니맵 표시는 게임 쪽 UI에 있습니다(플러그인은 데이터와 이벤트만 제공).
- 텍스트 채팅은 아직 게임 모듈(`Comms/WDChatComponent`)에 있습니다. 같은 방식으로 옮길 수 있습니다.

## 폴더 구조

```
WDTacticalPing/
├─ WDTacticalPing.uplugin
└─ Source/WDTacticalPing/
   ├─ Public/
   │  ├─ WDPingTypes.h       FWDPing, EWDPingKind
   │  ├─ WDPingTarget.h      IWDPingTarget: 게임과의 유일한 연결
   │  ├─ WDPingSubsystem.h   서버: 분류 · 도배 제한 · 팀 전송 · 봇 알림
   │  └─ WDPingComponent.h   PlayerController: 요청 · 수신 · 만료
   └─ Private/
      ├─ *.cpp
      └─ Tests/ (WDTacticalPingTests.cpp, WDPingTestTarget.h)
```

<!-- 개발 방식: 설계 판단과 검증 기준을 누가 정했고 구현 · 검증을 어떻게 나눴는지 직접 적어 주세요. -->

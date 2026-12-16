# WD Hit Registration

멀티플레이 FPS의 **히트스캔 사격 판정** 플러그인입니다. 클라이언트가 즉시 판정해 반응성을 확보하고, 서버는 **지연 보상(캡슐 되감기)** 과 **벽 관통 재측정**으로 그 판정이 정당한지 확인합니다.

- 엔진: Unreal Engine 5.8, C++ 런타임 모듈 1개
- 의존: `Core` · `CoreUObject` · `Engine` · `PhysicsCore` · `DeveloperSettings`. 게임 모듈에는 의존하지 않습니다.
- 사용처: 5대5 전술 FPS MultiFPS의 모든 총기와 칼
- 검증: 자동화 테스트 6개, 헤드리스 봇 경기 통합 확인, 지연 환경(왕복 0~400ms) 측정

---

## 해결하는 문제

핑 100ms인 사수가 화면에서 적을 맞혔을 때, 서버에서 그 적은 이미 50~100ms만큼 이동한 상태입니다.

| 방식 | 결과 |
|---|---|
| 서버가 혼자 다시 추적 | 사수 화면에서는 맞았는데 서버가 빗나감으로 처리합니다. "분명히 맞혔는데"라는 불만이 생깁니다. |
| 클라이언트 결과를 그대로 믿음 | 반응은 좋지만 조작된 명중 보고를 막을 수 없습니다. |
| **클라이언트 판정 + 서버 재검증 (이 플러그인)** | 사수가 본 그대로 맞고, 서버는 "그 시점에 그 대상이 그 자리에 있었나"와 "그 벽을 뚫을 수 있나"만 확인합니다. |

## 동작 흐름

```mermaid
sequenceDiagram
    participant C as 소유 클라이언트
    participant S as 서버
    participant O as 다른 클라이언트
    C->>C: WDPenetration::TraceBullet<br/>(퍼짐, 벽 관통, 표면 배율)
    C->>C: 탄흔 · 예광탄 즉시 재생
    C->>S: 명중 결과 전송 (FHitResult)
    S->>S: 사거리 확인
    S->>S: WDPenetration::MeasureWalls<br/>서버 지형으로 벽 두께 다시 재기
    S->>S: UWDLagCompensation::IsHitWhereShooterSawIt<br/>사수 핑만큼 캡슐을 되감아 위치 확인
    S->>S: 게임 규칙 적용 (피해, 팀킬, 부위 배율)
    S->>O: 사격 정보 멀티캐스트
    O->>O: 같은 TraceBullet로 다시 추적해 같은 자리에 탄흔 재생
```

서버에서 판정하는 부분은 굵게 표시한 두 함수뿐입니다. 피해량, 팀킬 허용, 부위 배율은 게임마다 다르기 때문에 플러그인에 넣지 않았습니다.

## 설계 판단

### 1. 되감기 단위: 캡슐 + 허용 오차 (본 단위 히트박스 아님)
- **고려한 것:** 스켈레탈 메시의 본마다 위치를 기록하는 방식
- **선택:** 캐릭터 캡슐(중심, 반지름, 반높이) 하나만 기록하고, 팔다리와 들고 있는 무기를 위해 60cm 여유를 둡니다.
- **이유:** 본 단위로 기록하면 메모리와 기록 비용이 본 수만큼 늘어납니다. 서버가 확인해야 하는 건 "그 근처에 있었나"이고, 어느 부위인지는 클라이언트가 맞힌 본 이름으로 충분합니다.
- **대가:** 부위(머리/몸통) 위조는 캡슐 검사로 막을 수 없습니다. 상용 수준으로 가려면 다음 단계로 머리 구체 하나만 따로 기록하는 방법을 고려하고 있습니다.

### 2. 기록 주기: 매 프레임이 아니라 30Hz 타이머 + 보간
- 서버 프레임률과 상관없이 비용이 일정합니다.
- 샘플 사이는 선형 보간하고, 되감기 시점 앞뒤 ±0.1초(`TimeSlack`)를 함께 검사해 핑 지터와 클라이언트 보간 지연을 흡수합니다.
- 보관량은 대상당 약 15개 샘플입니다(되감기 상한 0.3초 + 여유).

### 3. 되감기 상한 0.3초
핑이 높은 사수가 과거를 무한히 쓰면, 맞는 쪽은 "벽 뒤로 숨었는데 맞았다"고 느끼게 됩니다. 상한을 두어 고핑 사수의 이득을 제한했습니다. 콘솔 변수 `wd.LagComp.MaxRewind`로 조정할 수 있습니다.

### 4. 관통 추적 함수 하나를 세 곳에서 공유
클라이언트 판정, 서버 재측정, 다른 머신의 연출 재추적이 모두 같은 규칙(`WDPenetration`)을 씁니다. 그래서 사수 화면과 관전자 화면에서 탄흔 위치가 일치합니다. 탄 경로는 빗나간 경우에도 전체 구간(`TraceStart`~`TraceEnd`)을 담아 보내므로, 다른 머신이 다시 추적할 수 있습니다.

### 5. 서버 재측정은 정적 지형만 셉니다
움직이는 물체는 지연 때문에 서버와 클라이언트에서 위치가 다릅니다. 이것까지 엄격하게 재면 정당한 사격도 거부됩니다. 그래서 서버는 레벨 지오메트리(정적 오브젝트)만 다시 재고, 이동 장애물은 관통 불가 태그(`WDPenetration::ImpenetrableTag`)로 처리합니다.

### 6. 표면 배율은 코드가 아니라 데이터로
나무는 0.5, 모래주머니는 2.0처럼 표면 종류별 관통 배율은 프로젝트마다 다릅니다. 플러그인은 `UWDSurfaceSettings`(프로젝트 세팅 페이지)만 제공하고, 실제 값은 프로젝트의 `DefaultGame.ini`에 둡니다. 분리하기 전에는 이 값들이 C++ 생성자에 들어 있었습니다.

### 7. 게임과의 경계
| 분리 전 (게임 모듈 안) | 분리 후 |
|---|---|
| `TraceBullet(..., const AWDWeapon& Weapon)` | `TraceBullet(..., const FWDBulletTraceParams& Params)`: 사거리, 관통력, 굵기, 채널 |
| `Register(AWDCharacter*)`, `Cast<AWDCharacter>` | `Register(AActor*)`: 루트나 첫 캡슐 컴포넌트를 기록 |
| 핑을 `AWDPlayerState`에서 읽음 | 엔진 기본 `APlayerState::GetPingInMilliseconds` |
| 무기 전용 채널 상수 `WD_TRACE_CHANNEL_WEAPON` | `FWDBulletTraceParams::TraceChannel`: 프로젝트가 넘김 |

게임 쪽 `WDWeaponHits`는 이제 무기 값을 `FWDBulletTraceParams`로 바꿔 넘기는 함수와, 피해 규칙(`ApplyHit`)만 남았습니다.

## 게임에 붙이기

```cpp
// 1) 판정 대상 등록 (서버, 예: 캐릭터 BeginPlay / EndPlay)
if (HasAuthority())
{
    GetWorld()->GetSubsystem<UWDLagCompensation>()->Register(this);
}

// 2) 소유 클라이언트: 탄 추적
FWDBulletTraceParams Params;
Params.Range = 8000.f;
Params.PenetrationDepth = 50.f;              // cm. 표면 배율을 곱한 두께 합계로 깎인다
Params.TraceChannel = ECC_GameTraceChannel1; // 폰과 벽을 막는 무기 채널
TArray<FHitResult> WallHits;                 // 뚫은 벽의 입구 · 출구(탄흔용)
const FHitResult Hit = WDPenetration::TraceBullet(*GetWorld(), Shooter, Params, Eye, Direction, &WallHits);

// 3) 서버: 클라이언트가 보낸 Hit 검증
float Thickness = 0.f;
const bool bThroughWalls = WDPenetration::MeasureWalls(*GetWorld(), Shooter, Hit.GetActor(), Eye, Hit.ImpactPoint, Params.PenetrationDepth, Thickness);
if (bThroughWalls && UWDLagCompensation::IsHitWhereShooterSawIt(ShooterPawn, Hit))
{
    // 피해는 게임 규칙으로. Thickness로 관통 감쇠를 계산할 수 있다
}
```

표면 배율 (`Config/DefaultGame.ini`):

```ini
[/Script/WDHitRegistration.WDSurfaceSettings]
Surfaces=((SurfaceType1, (PenetrationScale=1.0)),(SurfaceType3, (PenetrationScale=0.5)))
```

## 튜닝 (콘솔 변수)

| 변수 | 기본값 | 의미 |
|---|---|---|
| `wd.LagComp.MaxRewind` | 0.3 s | 되감기 상한 |
| `wd.LagComp.HitTolerance` | 60 cm | 캡슐 바깥 허용 거리(팔다리, 무기) |
| `wd.LagComp.TimeSlack` | 0.1 s | 되감기 시점 앞뒤로 함께 보는 범위 |
| `wd.LagComp.SampleRate` | 30 /s | 캡슐 기록 빈도(다음 레벨부터 적용) |

서버 콘솔 `wd.LagComp.Stats`는 검사한 명중 수 · 인정 비율 · 되감지 않았다면 인정됐을 비율 · 평균 핑을 출력합니다(`reset`으로 초기화). 한 건씩 보려면 `LogWDHitReg Verbose`.

## 테스트

`Source/WDHitRegistration/Private/Tests/WDHitRegistrationTests.cpp`

| 테스트 | 확인하는 것 |
|---|---|
| `LagCompensation.DistanceToCapsule` | 캡슐 안 · 옆면 · 머리 위 거리 |
| `LagCompensation.Interpolate` | 샘플 사이 보간, 기록 범위 밖은 끝 샘플 |
| `LagCompensation.RewindLimit` | 고핑 상한, 음수 핑 |
| `Penetration.TraceBullet` | 관통력이 충분하면 통과(입구 · 출구 기록), 부족하면 막힘, 0이면 첫 벽 |
| `Penetration.Impenetrable` | 관통 불가 태그는 두께와 상관없이 막음 |
| `Penetration.MeasureWalls` | 여러 벽 두께 합계, 관통력 초과 시 서버가 거부 |

관통 테스트는 물리 씬이 있는 빈 월드에 박스 벽을 세워 실제 트레이스로 검사합니다. 계산 함수(`WDLagCompensationMath`)는 월드 없이 검증할 수 있도록 서브시스템 밖으로 뺐습니다.

```
UnrealEditor-Cmd <프로젝트>.uproject -ExecCmds="Automation RunTests WD.HitRegistration; Quit" -unattended -nullrhi
```

**통합 확인:** 분리한 뒤 헤드리스 봇 경기(`L_Outpost`, 5대5, 4분)를 돌려, 서버 검증을 거친 명중 69회가 정상적으로 피해로 이어지는 것을 로그로 확인했습니다.

## 지연 환경 수치

헤드리스 데디케이티드 서버 + 헤드리스 클라이언트(같은 PC)에서 양쪽에 `NetEmulation.PktLag`를 걸고, 클라이언트가 좌우로 오가는 표적(연습장 이동 표적, 2.5m씩 왕복)을 0.4초마다 쏩니다(지연마다 90초, 약 220발). 서버는 클라이언트가 보고한 명중마다 되감은 캡슐과 지금 캡슐에서 명중점까지의 거리를 기록합니다.

| 왕복 지연(설정) | 측정 핑 | 서버 검사 명중 | 인정(되감기) | 인정(되감지 않음) | 캡슐 안(되감기) | 캡슐 안(되감지 않음) | 캡슐 밖 거리 p95(되감기 / 안 함) |
|---|---|---|---|---|---|---|---|
| 0 | 30ms | 54 | 100% | 100% | 98% | 98% | −10 / −6 cm |
| 50 | 83ms | 57 | 100% | 100% | 100% | 72% | −6 / +17 cm |
| 100 | 131ms | 53 | 100% | 100% | 100% | 28% | −9 / +44 cm |
| 100 ± 40 (흔들림) | 143ms | 46 | 100% | 98% | 100% | 28% | −14 / +50 cm |
| 200 | 249ms | 53 | 100% | 45% | 94% | 6% | +1 / +98 cm |
| 400 | 445ms | 33 | 100% | 36% | 91% | 9% | +10 / +181 cm |

- "캡슐 안"은 허용 오차 0일 때, "인정"은 기본 허용 오차 60cm일 때입니다. 거리는 음수면 캡슐 안입니다.
- 되감으면 왕복 400ms에서도 명중점이 캡슐 바깥면에서 10cm 안에 있습니다(95%). 되감지 않으면 왕복 100ms부터 절반 넘게 캡슐 밖이고, 왕복 200ms에서는 60cm 허용 오차로도 절반 넘게 거부됩니다.
- 지연이 0이어도 핑은 약 30ms입니다(서버 틱 · 프레임 단위 처리).
- 왕복 400ms는 되감기 상한(0.3초 + 앞뒤 0.1초)을 넘지만, 표적이 2.5m마다 방향을 바꿔 오래된 위치와 겹치는 경우가 있어 여전히 대부분 인정됐습니다. 계속 한 방향으로 뛰는 표적이면 더 많이 거부될 것입니다.
- 이 표적은 몸 가운데를 노려서, 팔다리처럼 캡슐 밖을 맞힌 경우는 없습니다. 기본 허용 오차 60cm는 이 측정만 보면 넉넉하지만(되감기 p95 +10cm), 팔다리 · 무기 몫이라 그대로 뒀습니다.

**측정 중 찾은 게임 버그:** 지연이 있으면 원격 클라이언트가 재장전한 뒤 쏜 탄을 서버가 모두 거부했습니다. 재장전은 클라이언트 예측 능력이라 클라이언트가 지연만큼 먼저 끝나는데, 그 끝을 서버에 보내 서버의 재장전이 탄을 채우기 전에 끝났기 때문입니다(서버 탄창 0, 예비 탄 그대로). PIE는 지연이 없어 드러나지 않았습니다. 재장전의 끝은 서버가 자기 시간에 내도록 고친 뒤 위 측정에서 거부된 발사는 왕복 400ms의 3발뿐입니다.

재현: 서버 `UnrealEditor-Cmd <프로젝트> /Game/Maps/L_TestRange?Practice -server -nullrhi "-ExecCmds=NetEmulation.PktLag 50" "-LogCmds=LogWDHitReg Verbose"`, 클라이언트 `UnrealEditor-Cmd <프로젝트> 127.0.0.1 -game -nullrhi "-ExecCmds=NetEmulation.PktLag 50" "-WDClientExec=EnableCheats, WDPractice 1, WDPractice 1, WDPractice 1, WDAutoShoot 90 0.4" -WDClientExecDelay=20`(`-WDClientExec` · `WDAutoShoot`은 MultiFPS 게임 쪽 시험 기능).

## 한계와 다음 단계
- 되감기는 캡슐 단위입니다. 부위 위조까지 막으려면 머리 구체를 따로 기록해야 합니다.
- 투사체 무기(수류탄 등)는 대상이 아닙니다. 투사체는 서버에서 직접 시뮬레이션합니다.
- 지연 측정은 같은 PC의 에뮬레이션 지연입니다. 패킷 손실 · 실제 원격 환경은 재지 않았습니다.

## 폴더 구조

```
WDHitRegistration/
├─ WDHitRegistration.uplugin
└─ Source/WDHitRegistration/
   ├─ Public/
   │  ├─ WDLagCompensation.h   지연 보상 서브시스템 + 계산 함수
   │  ├─ WDPenetration.h       관통 추적 · 서버 재측정
   │  └─ WDSurfaceSettings.h   표면별 관통 배율(프로젝트 세팅)
   └─ Private/
      ├─ *.cpp
      └─ Tests/WDHitRegistrationTests.cpp
```

<!-- 개발 방식: 설계 판단과 검증 기준을 누가 정했고 구현 · 검증을 어떻게 나눴는지 직접 적어 주세요. 예: "설계 · 검증 기준은 직접 정하고, 구현은 AI 코딩 도구(Claude Code)와 함께 진행. 모든 변경은 자동화 테스트와 헤드리스 경기 로그로 확인." -->

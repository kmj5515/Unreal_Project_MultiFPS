# MultiFPS 개발 계획

5대5 라운드제 전술 FPS(발로란트식). WarDogs 코드 · 에셋에서 시작.

**순서 원칙**: 걷어내기 → 라운드 뼈대(한 판이 끝까지 돌아감) → 손맛 → 요원 → 봇 · 맵 · UI 다듬기. 각 단계 끝에 PIE로 한 판 돌려 확인.

**정한 것**
- 총알 판정: 탄도 → 히트스캔(쏘는 순간 판정, 랙 보상 유지)
- 라운드 수: 설정값으로. 테스트 기본은 2선승(최대 3라운드), 1라운드 후 공수 교대. 정식은 13선승 · 12라운드 후 교대 · 연장전
- 방 참가: 지금처럼 IP 입력(방 목록은 나중에)
- 첫 요원: 연막 · 섬광을 쓰는 전략가

**WarDogs에서 그대로 쓰는 것**: 서버 권위 사격 + 랙 보상, GAS 발사 · 장전, 슬롯 장비(`WDEquipmentComponent`), 수류탄 · 연막 · 섬광, 봇 시야 · 조준, 핑 · 채팅 · 킬피드, UI 프레임워크(`WDGameLayout` · HUD 요소), 메인 메뉴 → 로비 → 리슨 서버 흐름, 팀 태그 PlayerStart, 관전.

## 0. 시작
- [x] WarDogs 복사 — 코드 모듈 `WarDogs` → `MultiFPS`(클래스 접두사 `WD` 유지, 에셋은 `+PackageRedirects`로 연결). 가져온 에셋: 캐릭터(QuantumCharacter) · 무기(MilitaryWeapSilver) · 이펙트 · UI · 입력 · 데이터 · 사운드 클래스 · 메뉴 · 로비 · 전환 맵. 빼고 온 것: L_Nuclear와 그 에셋(NuclearApoc · MilitaryTrench · 지형 · HLOD), 파괴 오브젝트(메시가 NuclearApoc), L_VehicleTest, 안 쓰던 PhotoR_Backgrounds. MCP 포트 8001(WarDogs와 동시 실행용)
- [x] 에셋 연결 확인 — 에셋 986개 참조 검사: 깨진 것은 WarDogs 때부터 없던 스포츠카 텍스처 2개뿐(차량과 함께 정리). 메인 메뉴 PIE 정상. 커밋 ~200MB 단위 7개
- [x] 쓰지 않는 기능 걷어내기 (독립적인 것부터, 단계마다 빌드로 남은 참조 확인)
  - [x] 파괴 오브젝트 `World/WDDestructible` — 치트 `WDShoot destructible` · 차량 들이받기 피해도 같이 제거
  - [x] 항공기 · 차량 · 차량 상점 (한 번에) — `Aircraft/` · `Vehicle/` · 좌석 · 패드 · 런오버 · 차량 HUD · 차량 상점, `ChaosVehicles` 모듈 · 플러그인, 차량 BP · 에셋 · `DA_VehicleCatalog`, 차량 입력(DA · IMC · IA), 차량 핑 · 수송 보상 · 차량 파괴 보상 · 전적. 봇 탑승 · 운전 로직. 상점 키(`ShopAction`)는 구매 메뉴용으로 남김
  - [x] 분대 — `Squad/`, 분대 RPC · 메뉴 · Squad 채팅 채널 · 분대원 옆 스폰, 분대장 추종 봇, 입력 `IA_Squad`(P)
  - [x] 거점 · 전진 스폰 · 리스폰 — `WDControlZone` · `BP_ControlZone`, 전진 · 거점 스폰, 리스폰 · 투입(Deploy), 시간 제한, 거점 점수 · 보상 · 전적, 지도 스폰 선택(지도는 보기 전용: 양 진영 시작 지점), 거점 HUD(상단 · 월드 마커 · 미니맵 · 나침반). 봇은 수비 시작 지점 근처를 배회
  - [x] 기절 · 부활 — `WDDownedRegistry` · `UWDDownedWidget` · 기절 표시(월드 마커 · 미니맵 · 지도), 봇 부활, 부활 보상 · 경험치 · 전적. 체력 0이면 바로 사망. 상호작용 입력(`InteractAction`, F)은 스파이크 설치 · 해체용으로 남기고 바인딩만 뺌
  - [x] 로켓 · 유탄발사기 · `Launcher` 슬롯, 레벨 해금(`UnlockLevel`) — 무기 BP 2개 · 탄 BP 2개, 카탈로그 항목, 좌석용 숫자키 5 · 6(`IA_Slot5/6`). 슬롯은 1~4(주 · 보조 · 근접 · 투척). 레벨 · 경험치 자체는 남김
  - [x] 3팀 → 2팀 고정(`NumTeams` 상수 2, 팀 이름 Alpha · Bravo), 봇은 팀당 5명까지 채움. 팀 밸런싱 · 팀 변경은 그대로 — 공격 · 수비 진영은 라운드 시스템에서

## 1. 한 판 해 보기 (라운드 뼈대)
- [x] 테스트 맵 `L_TestRange` — 그레이박스(엔진 큐브 + 격자 머티리얼, 120×90m), 공격(서쪽) · 수비(동쪽) 스폰 각 5, A · B 길과 중앙, 구역 사이 건물 · 뒤쪽 회전로, 엄폐물, 움직이는 조명, 내비메시. `MatchMaps`에 등록, `MaxPlayers` 10
  - [x] 설치 구역 A · B 배치(`Content/Maps/L_TestRange` 동쪽 두 갈래, 상자 2400×3000cm) · [x] `WDMapInfo` 지도 이미지(`/Game/Maps/Images/T_Map_TestRange`, 128m 정사각형): `Tools/Map`의 `export_level.py`(UE 파이썬으로 상자 · 스폰 · 구역 내보내기) → `draw_map.py`(Pillow로 위에서 본 그림) → `place_map_info.py`(가져와서 레벨의 `WDMapInfo`에 지정). 맵 바꾸면 다시 실행. [ ] PIE에서 미니맵 · 지도 화면 확인
- [x] 라운드 상태 머신 — `AWDGameState::Round`(`FWDRoundInfo`: 단계 · 번호 · 공격 팀 · 연장전 · 승자 · 사유) 복제, 구매 → 진행 → 라운드 종료 → 다음 라운드, 단계별 남은 시간(`GetPhaseTimeRemaining`). 스폰은 PlayerStart 태그 `Attack` / `Defense`
  - [x] 승패 판정: [x] 전멸(양쪽 전멸이면 수비 승) · [x] 시간 종료(수비 승) · [x] 폭발(공격 승) · [x] 해체(수비 승, PIE에서 해체 배너 확인)
  - [x] 선취승 · 교대 라운드 · 연장전을 설정값으로 — `AWDGameMode::RulesPresets`(`Test`: 2선승 · 1라운드 후 교대 · 구매 15초, `Full`: 13선승 · 12라운드 후 교대 · 2라운드 차 연장전), URL `?Rules=Full`로 선택, 기본 `DefaultRules`
  - [x] 구매 단계: 사격 · 능력 막기(`AWDCharacter::CanUseWeapons`), 이동 · 점프는 스폰 구역 안에서만(`AWDGameState::GetSpawnArea`: 진영 PlayerStart들을 감싼 상자 + `SpawnAreaMargin` 6m, 이동 컴포넌트 `KeepInSpawnArea`가 클라이언트 예측 · 서버 모두에서 가장자리에 멈춤). 봇은 구매 단계 동안 제자리. [ ] PIE 확인: 가장자리에서 멈춤 · 보정(rubber band) 없음
  - [x] 라운드 시작 시 위치 · 체력 초기화, 생존자 무기 유지(첫 라운드 · 교대 때는 새로 스폰). 스킬 초기화는 요원 단계에서
- [x] 사망 → 라운드 끝까지 관전 (리스폰 없음, 기존 관전 재사용, "다음 라운드까지" 안내 · 라운드 종료 후 카운트다운)
- [x] PIE로 한 판 확인 — 봇 9 + 플레이어, Test 규칙: 웜업 → 1라운드(알파 공격) 전멸 승 → 공수 교대 · 구매 시간 배너 → 2라운드 전멸 승 → 2:0 매치 종료 · 승리 배너 → 로비로 이동
- [x] Test 규칙(PIE 기본)도 Quick처럼 한 진영 3라운드씩 6라운드(`RoundsPerHalf` 3 · `RoundsToWin` 4 · `MaxRounds` 6). PIE에서 1~3라운드 알파 공격 → 4라운드 브라보 공격 확인
- [x] 폭탄(화면 이름 "폭탄", 발로란트 용어 안 씀) — `AWDBomb`: 라운드마다 살아 있는 공격수 1명에게 무작위로, 들고 있으면 안 보임. 상호작용(F) 길게: 구역 안에서 4초 설치 → 45초 뒤 폭발(반경 20m, 모두 피해, 처치 인정 없음, 킬피드 [폭탄]) · 옆(2m)에서 7초 해체. 설치 · 해체 중엔 제자리 고정 · 사격 불가(`AWDCharacter::IsHeldInPlace`), 손 떼거나 죽으면 취소. 소지자가 죽으면 그 자리에 떨어지고 공격수가 밟으면 주움
  - [x] 라운드 규칙: 설치 후엔 라운드 시간 대신 폭발 시간(상단 시계 빨간색), 공격 팀이 다 죽어도 수비는 해체해야 이김. 종료 사유 `Detonated` · `Defused`, 설치 보상(공격 팀 전원 300)
  - [x] 설치 구역 액터 `AWDBombSite`(상자 범위 · 이름 A/B, 레벨에 없으면 폭탄도 없음)
  - [x] 테스트 치트 `WDGiveBomb` · `WDGoToBombSite [이름]` · `WDBombAction`(키 누른 것처럼 설치 · 해체 시작) — 모두 `ServerExec`
  - [x] PIE 확인: 설치 → 폭발(공격 승), 설치 → 봇 해체(수비 승), 봇 공격수 설치 → 봇 해체
  - [x] 폭탄은 손에 드는 무기(`AWDBombWeapon`, 폭탄 슬롯 · 4번 키): 소지자에게 생기고 떨어뜨리기 · 설치 · 라운드 교체 때 빠짐. 꺼낸 채 왼쪽 클릭을 누르고 있으면 설치(`ServerStartBombAction(true)`), F는 해체만. HUD 안내도 "4로 꺼내 클릭 유지". PIE: 들기 · 설치 후 총으로 돌아옴 확인, [ ] 실제 클릭 유지로 설치 직접 확인
  - [x] 해체 절반 저장(`DefuseCheckpoint` 0.5: 넘긴 뒤 끊기면 다음 해체는 누가 하든 절반부터), 경고음 · 깜빡이는 빨간 불(합성음 `/Game/Audio/Bomb/S_BombBeep`, 설치 직후 1초 → 해체 시간만큼 남았을 때 0.35초, 그 뒤 0.15초), 폭발 이펙트 · 소리(로켓 폭발 3배), 미니맵 표시(공격 팀: 소지자 주황 고리 · 떨어진 폭탄 네모, 설치되면 모두에게 마름모). 떨어뜨리기 키는 G(무기 줍기 항목). [ ] 폭탄 모델(지금 원기둥), [ ] PIE 확인: 해체 끊었다 다시 · 경고음 빨라짐 · 미니맵 표시 · 폭발
- [x] 무기 줍기 · 버리기 — `AWDWeaponPickup`(무기 클래스 + 탄창 · 예비탄): 사망 시 주무기(없으면 보조무기)를 발밑에, G(`IA_Drop`, `ServerDropHeld`)로 든 주 · 보조무기나 폭탄을 앞(120cm, 벽 앞에서 멈춤)에 떨어뜨림. 줍기 키 없음: 그 칸이 비어 있으면 밟을 때 자동으로 주움(떨어뜨린 사람은 1.5초 동안 제외 — 폭탄도 같음). 라운드 시작 때 바닥 무기 정리
  - [x] 팀원에게 사 주기: 구매 단계에 스폰 구역 안을 걸을 수 있으니 사서 G로 떨어뜨리면 팀원이 밟아 주움(그 칸이 비어 있을 때). [ ] PIE 확인
  - [x] `IA_Slot5~8` 키 재설정 이름이 모두 "Slot4"로 겹치던 것 수정(Slot5~8)
- [x] 팀 인원 — 팀당 최대 5명(`AWDGameMode::MaxTeamSize`, 봇 포함 · 봇은 사람에게 자리 양보), 접속 상한은 두 팀 합(10)으로 묶음(URL `MaxPlayers`가 커도), 가득 찬 팀으로 옮기기는 `TeamFull`로 거절
- [x] 방어구 — `WDAttributeSet::Armor` · `MaxArmor`, 피해는 메타 속성 `IncomingDamage`로 들어와 방어구가 먼저 받고 남은 만큼 체력(`UWDGameplayEffect_Damage`는 양수 피해). `DA_WeaponCatalog::Armors`: 경량 25 · $400, 중량 50 · $1000. 서버 `AWDGameMode::BuyArmor` · `SellArmor`(같은 구매 시간 안 되팔기 · 교체 시 환불, 남은 방어구가 같거나 많으면 `AlreadyOwned`). 살아남으면 남은 만큼 유지, 죽거나 공수 교대 때 0. 구매 메뉴 "방어구" 줄, HUD 체력 위 방어구 숫자(없으면 숨김, 막대는 없앰). 봇은 주무기 다음 남은 돈으로 가장 좋은 방어구
  - [x] HUD 방어구 숫자 화면 확인. [ ] 구매 메뉴 방어구 줄 화면 확인
- [~] 경제 — [x] 라운드 승리 3000 · 패배 1900 + 연패 보너스(500 × 최대 2), 처치 200, 상한 9000, 반마다 시작 금액(`FWDRoundRules::StartingMoney`, Test 4000 · Full 800) · 연장전 라운드마다 5000. [x] 설치 보상 300, [x] 라운드 승리 · 패배 수입 PIE 확인, [ ] 연패 보너스 · 연장전 금액 PIE 확인
- [x] 구매 메뉴 — `WDBuyMenuWidget`(B, `ShopAction`): 구매 단계에만 즉시 구매, 산 무기는 같은 구매 단계에 되팔기(원래 무기로 되돌림), 슬롯 단위 교체 시 되팔기 금액 포함해 살 수 있는지 표시. 서버 `AWDGameMode::BuyWeapon` · `SellWeapon`, 실패 사유 `EWDBuyResult` 알림. 로드아웃(L) · 저장 로드아웃 제거
  - [x] 시작은 기본 권총 + 칼(`DA_Loadout_Default`), 나머지는 사야 함(`DA_WeaponCatalog` 가격: 산탄총 1600 · 소총 2900 · 저격 4500). 구매는 총 · 방어구만 — 수류탄 · 연막 · 섬광은 상점에서 빠지고 요원 능력이 됨
  - [x] 봇은 구매 단계 시작 때 살 수 있는 가장 비싼 주무기를 삼, 남은 돈으로 방어구(`AWDBotController::BuyWeapons`)
  - [x] 스폰 구역 안에서만 구매: 구매는 구매 단계에만, 구매 단계엔 스폰 구역을 못 벗어나므로 따로 검사 안 함
  - [ ] 구매 직후 "되팔기" 즉시 표시 확인(`OnRep_RefundPrice` 수정 후 PIE 재확인 못 함)
- [x] 라운드 HUD — [x] 상단 라운드 점수 · 남은 시간(구매 단계는 노란색) · 라운드 번호 · 진영, [x] 구매 단계 · 라운드 승패 배너(사유 포함), [x] 팀 생존자 표시(상단 팀 칸 아래 인원당 한 칸, 산 사람 먼저 팀 색 · 죽은 사람 흐리게. 복제되는 `AWDPlayerState::IsAlive`: 스폰 때 참 · 사망 때 거짓 — 멀리 있어 캐릭터가 안 보이는 클라이언트도 앎), [x] 폭탄 설치 · 해체 진행 바 · 상황 안내(`UWDBombWidget`), 설치 후 "폭탄 설치됨" 표시

## 2. 손맛 (사격 · 이동)
- [x] 조작 정리(발로란트식) — Shift 천천히 걷기(`UWDCharacterMovementComponent::IsSlowWalking`, 300, 저장 이동 플래그로 예측), 달리기 · 스태미나(속성 · 효과 · HUD 바) · 기울이기(Q/E) 제거, 기본 이동 540 · 앉기 180(Ctrl만). 키: 1 주무기 · 2 보조 · 3 칼 · 4 폭탄 · C/Q/E/X 능력(`IA_Slot1~8` = `EWDWeaponSlot` 순서), 휠은 1~3만, 능력 · 폭탄은 같은 키로 다시 넣음, 던지고 나면 마지막 총으로. 이동 정확도 기준 `AccurateMoveSpeed` 200(걷기는 약간 퍼짐). [ ] Shift 걷기 · Ctrl 앉기 직접 플레이 확인(MCP로 키 누르고 있기 불가)
- [x] 발소리 — `UWDFootstepComponent`(캐릭터): 지면 속도가 `AudibleSpeed`(380) 넘을 때만 `StrideLength`(190cm)마다 한 걸음, 걷기(Shift 300) · 앉기(180)는 무음. 착지(낙하 300 이상)도 한 걸음. 0.1초 타이머로 속도 표본(매 프레임 아님). 서버는 봇 청각에 소음 보고(`NoiseRange` 25m, 태그 `Footstep`) → 봇 `Alert`. 소리는 임시 합성음 `/Game/Audio/Footsteps/S_Footstep_01~04`(SC_Effects) · 감쇠 `ATT_Footstep`(33m), 내 발소리는 0.5배. 로그 `LogMultiFPS Verbose`로 걸음 확인
  - [x] 발소리 에셋 교체 — Lyra 발소리 좌우 12개(`Audio/Footsteps/S_Footstep_L/R_01~06`, `SC_Effects` · `ATT_Footstep` 지정)
  - [ ] 바닥 재질별 소리, 귀로 들어 보고 거리 · 음량 조정
- [x] 무기 로스터 — 보조: 권총(무료) · 대형 권총($800, 55 · 머리×3, 7발) / 주: 기관단총($1500, 26 · 800발/분, 이동 퍼짐 작음) · 산탄총($1600) · 돌격소총($2900) · 기관총($3200, 36 · 60발 · 장전 4.5초) · 저격소총($4500) / 칼. 새 BP는 UE 파이썬으로 기존 BP 복제 · 수치 지정(`BP_Weapon_HeavyPistol` · `SMG` · `MachineGun`, 이름 키 `WDWeapon,*`). 구매 메뉴는 한 줄에 3개씩 넘김. [ ] 기관단총 · 기관총 전용 모델(지금 소총 모델), [ ] 손맛 직접 플레이로 수치 조정, [ ] 구매 메뉴 화면 확인
- [~] 사격 수치 — [x] 부위 배율: 머리는 무기별 `HeadshotMultiplier`(`AWDCharacter::HeadBone` 아래), 팔은 몸과 같음, 다리 0.85, [x] 거리 감소(`DamageFalloffStart/End`, `MinRangeDamageScale`), [x] 1차 수치: 소총 40 · 머리×4(머리 한 방), 권총 26 · ×3 · 30~50m 0.8배, 저격 150(몸 한 방), 산탄 14×8 · 8~20m 0.4배, 칼 55 · ×1.5. 방어구 들어오면 재조정. [x] 첫 발 정확도(기본 탄퍼짐을 작게: 소총 0.2° · 권총 0.4°, 연사할수록 `SpreadPerShot`로 벌어짐), [x] 이동 사격 페널티(`AccurateMoveSpeed` 140 이하는 정확, 그 위로 `MovingSpreadAngle`까지, 공중 `AirSpreadAngle`, 앉으면 0.8배, 조준선에도 반영), [x] 정해진 반동 패턴(`AWDWeapon::GetSprayKick`: `RecoilClimbShots`발은 위로만, 이후 좌우로 흔들리며 조금씩 상승, `RecoilPattern` 배열로 직접 지정 가능, `SprayResetTime` 쉬면 처음부터). [ ] 손맛 직접 플레이로 튜닝
- [x] 벽 관통 — 무기별 `PenetrationDepth`(뚫는 벽 두께 합, 권총 20 · 기관단총 25 · 대형 권총 35 · 산탄 10 · 소총 50 · 기관총 80 · 저격 120cm, 칼 · 능력 0)와 `PenetratedDamageScale`(0.5: 최대 두께를 뚫으면 절반, 얇을수록 덜 깎임). 벽 3개까지. 클라이언트 `WDWeaponHits::TraceBullet`이 벽 뒷면을 그 벽만 거꾸로 트레이스해 찾고 이어 감, 서버는 `MeasureWalls`로 자기 위치에서 벽 두께를 직접 재서 판정 · 피해 배율(클라이언트 말 안 믿음). 테스트 맵 중앙 길에 30cm 벽(`ThinWall_30cm`, 권총 · 기관단총은 막힘, 소총부터 뚫림). [ ] 재질별 배율(지금 두께만), [ ] 다른 기계에 관통 탄흔 · 예광탄(지금 첫 벽까지만 보임), [ ] PIE 확인
- [x] 저격 스코프 — 무기 `ScopeZoom`(저격 4배)이 1보다 크면 조준 시야각을 기본 시야각 기준 배율로 계산(`AWDWeapon::GetAimFieldOfView`). 조준이 85%(`ScopeInAlpha`) 넘으면 1인칭 팔 · 무기를 숨기고 HUD `UWDScopeWidget`이 화면을 덮음(렌즈 밖 검정 · 가장자리 그늘 · 굵은 기둥과 가는 십자선 · 눈금 · 붉은 점, 0.15초 어둠에서 밝아짐). 스코프 중엔 시점 감도를 배율로 나누고 느린 걷기 속도(걷기 키와 같은 예측 플래그). 노스코프는 원래 수치 그대로 크게 퍼짐(기본 4° → 조준 시 ×0.01). 테스트 치트 `WDAim 1|0`. [x] PIE 화면 확인, [ ] 직접 플레이로 감도 · 이동 느낌 확인
- [x] 탄도 → 히트스캔 전환 — 비행 시뮬레이션(`UWDBallistics` · 샷 기록 · `ServerReportBulletHit` · 봇 리드 · 낙차 보정) 제거. 모든 총이 칼과 같은 길: 쏘는 클라이언트가 즉시 트레이스해 맞은 결과를 타깃 데이터로 보냄 → 서버가 총알 수(`BulletsPerShot`)만큼만 받아 사거리 · 정적 지형 가림 · 랙 보상 검사. 보이는 것은 `UWDShotEffects`: 다른 기계는 다시 트레이스해 탄흔, 모두 총구 → 맞은 곳 예광탄(`AWDWeapon::TracerSpeed`, 옛 `MuzzleVelocity` 값을 `PropertyRedirects`로 이어받음). [ ] PIE 확인: 맞히기 · 예광탄 · 다른 클라이언트 탄흔 · 봇 명중, 리다이렉트로 BP 값 넘어왔는지
- [~] 3인칭 무장 애니메이션(남이 보는 몸) — 무기별 `UWDThirdPersonAnimSet`(`Content/Data/Animations/DA_ThirdPersonAnims_*`: 대기 · 조준 대기 · 걷기 · 달리기 · 앉아 걷기 4방향 · 낙하 · 사격 · 재장전 · 꺼내기)을 `AWDWeapon::ThirdPersonAnims`에 지정. 클립은 Lyra 마네킹 것(`Content/Characters/Heroes/Mannequin`, 노티파이 · 모디파이어 정리됨)을 Quantum 스켈레톤의 호환 스켈레톤으로 재생. 이동 방향대로 4방향 블렌드, 속도는 클립 루트 모션으로 맞춤, 조준 피치는 척추, 총은 시선 방향으로 보정하고 세트의 `HoldOffset`만큼 몸 앞으로 띄움(마른 Lyra 몸 기준 동작이라 조끼에 팔이 묻혀서, 오른팔 IK) · 왼손은 `LeftHandGripLocation`에 IK, 재장전 · 꺼내기 중엔 클립 손 그대로. 소총 · 저격 = 소총 세트, 산탄총 = 소총 이동 + 산탄총 사격 · 재장전, 권총 = 권총 세트, 칼 · 수류탄(세열 · 섬광 · 연막) = 맨손 이동(`Locomotion/Unarmed`) + 휘두르기(`MM_Pistol_Melee`) · 던지기(`MM_Rifle_GrenadeToss`), 세트의 `bFireMovesHands`로 휘두르기 · 던지기 동안엔 무기가 시선 대신 클립 손을 따라감. [x] 대기 · 달리기 확인, [x] 칼 휘두르기 · 수류탄 쥐기 · 던지기 화면 확인(`WDBotsHold 슬롯 1`), [ ] 사격 · 재장전 · 앉기 · 조준 화면 확인, [ ] 장치형 능력(응급 치료 · 음파 등) 세트(지금은 절차식 자세). 1인칭 팔은 기존 그대로

## 3. 요원
- [x] 요원 데이터 에셋 — `UWDAgentDefinition`(이름 · 설명 · 역할 `EWDAgentRole` · 초상화 · 능력 목록: 능력 무기 클래스 + `ChargesPerRound` · `RechargeTime` · `UltimateCost`), 게임모드 `DefaultAgent`, `AWDPlayerState::GetAgent`(복제). [ ] 초상화 이미지
- [x] 스킬 시스템 — 능력은 능력 슬롯(`Ability1` C · `Ability2` Q · `Signature` E · `Ultimate` X)의 무기, 충전 = 탄창(`MagazineSize`가 최대). 발로란트식 구매: 능력마다 `ChargesPerRound`(무료, 라운드 시작마다 채움) · `Price`(구매 단계에 충전 1회씩 삼, `AWDGameMode::BuyAbilityCharge`, 같은 구매 단계에 되팔기, 봇도 남은 돈으로 돌아가며 삼) · `RechargeTime`(E처럼 무료 1회 + 시간 재충전). 구매 메뉴 ABILITIES 줄(`[키] 이름 n/최대`, 가격 · 되팔기 · FULL). 남은 충전은 죽어도 유지 남은 충전은 죽어도 유지(`SaveAbilityCharges`), 반 교체 때 초기화. 재충전 `RechargeTime`(서버 `AWDWeapon::SetRecharge`, 남은 시간 HUD). 궁극기 포인트(처치 · 사망 · 설치 · 해체 각 1, `AWDPlayerState::UltimatePoints`, 다 차면 충전, 쓰면 0). 치트 `WDFillAbilities`. [ ] 던져서 충전 줄어드는 것 · 재충전 · 궁극기 HUD PIE 확인
- [x] 스킬 입력 · 스킬 바 HUD — `UWDAbilitiesWidget`(아래 가운데, 슬롯 순, 칸 80px · 간격 112): 아이콘 카드(무기 `Icon`, FPS_LAST에서 가져온 `M_SkillSlotMaster` 원형 쿨다운 — 재충전 남은 비율 · 궁극기는 모자란 점수 비율, 충전 없으면 어둡게), 든 것 · 궁극기 준비되면 `MI_SkillSlotActiveOrbit` 테두리, 아래 충전 점(궁극기는 점수 점) · 재충전 남은 초, 폭탄 소지 시 폭탄 칸. 타이머는 재충전 중에만. 무기 정보에 능력 예비탄 표시 안 함. [ ] 화면 확인(원형 · 테두리 · 점), [ ] 아이콘 없는 능력(섬광 · 추진기 · 포격 · 방패 · 폭탄)이 재질 기본 아이콘으로 보임 → 능력마다 자체 아이콘
- [x] 즉시 쓰는 능력 틀 — `AWDDeviceWeapon`(꺼내서 발사 = 사용, `UWDGameplayAbility_UseDevice`: 소유 클라이언트는 예측할 것만 · 서버는 실제로 `Use`, 다 쓰면 이전 무기로). 종류(`WDAgentDevices.h`): 돌진 `AWDDashDevice`, 치유 `AWDHealDevice`(자신 또는 반경 안 보이는 아군, 방어구 보충), 방패 `AWDShieldDevice` → `AWDShieldWall`(총알 · 사람 다 막음: `WDWeaponHits::ImpenetrableTag`, 수명 뒤 · 다음 라운드에 사라짐), 탐지 `AWDScanDevice`(반경 또는 전체, 여러 번 맥박 → `AWDCharacter::Reveal`: 적 미니맵에 붉은 마름모), 포격 `AWDBarrageDevice`(조준 지점에 지연 후 충돌 폭발탄 `BP_BarrageShell`, 지붕 있으면 지붕 밑에서). BP는 `Content/Blueprints/Abilities`(UE 파이썬으로 생성). 손에 든 모양은 임시 구
- [x] 역할별 요원 4명(자체 디자인) — 돌파 볼트(`DA_Agent_Entry`): C 가속 1(4초간 이동 1.3배, 즉시 사용) · Q 섬광 2 · E 추진기(돌진, 20초, 즉시 사용) · X 과부하(체력 +100 · 방어구 50, 6점) / 정찰 에코(`DA_Agent_Recon`): C 세열 1 · Q 섬광 1 · E 음파 탐지(35m 3초, 30초) · X 광역 탐지(전체 맵 3회, 7점) / 전략 아틀라스(`DA_Agent_Strategist`, 기본): C 세열 1 · Q 섬광 2 · E 연막 1(30초) · X 포격 요청(3발, 7점) / 수비 워든(`DA_Agent_Guardian`): C 응급 치료(+60, 40초) · Q 섬광 1 · E 엄폐 방패(20초 벽, 40초) · X 결속(15m 아군 +100, 7점). 초상화 `Content/UI/Agents/T_Portrait_*`(임시 문양). 즉시 사용 능력: `AWDDeviceWeapon::bUseAtOnce`면 키를 누르는 순간 손에 든 무기 그대로 사용(꺼내지 않음, 장치마다 서버가 `UWDGameplayAbility_UseDeviceAtOnce`를 줌, `AWDCharacter::UseDeviceAtOnce`). 가속은 이동 컴포넌트 `StartSpeedBoost`(저장 이동에 남은 시간을 담아 예측). [x] PIE: 키 누르면 바로 사용 · 무기 안 바뀜, 봇 가속 발소리 540→702cm/s. [ ] 원격 클라이언트 가속 예측(보정 튐 없는지), 가속 효과 · 소리 [x] PIE(호스트): 방패 벽 · 재충전 표시, 광역 탐지 → 미니맵 붉은 마름모, 포격 3발 지면 폭발(로그 `LogMultiFPS Verbose`), 응급 치료 50→100, 추진기 돌진, 다 쓰면 이전 무기로. [ ] 원격 클라이언트(돌진 예측 · 미니맵 표시), 방패가 총알 막는지, 결속 · 과부하, [ ] 수치 조정, [ ] 포격 지점 예고 표시 · 능력 소리 · 효과
- [x] HUD 배치(발로란트식, `Docs/image-41.png` 참고 · 모양은 자체) — 위 가운데 한 줄 `UWDMatchStatusWidget`: [로컬 팀 요원 초상화 · 승리 라운드] [남은 시간 · 진영 · 라운드] [상대 승리 라운드 · 초상화]. 초상화는 `UWDAgentDefinition::Portrait`, 팀 색 테두리, 산 사람이 점수 쪽 · 쓰러지면 회색 테두리 · 어둡게(생존 · 요원 · 인원 이벤트로만 다시 그림). 아래: 체력은 스킬 바 왼쪽 · 탄약은 오른쪽(`WDUIStyle::BottomBarHalfWidth`), 돈 · 보상은 오른쪽 아래 구석. 아래 줄 크기는 참고 이미지 비율(화면 높이 대비 숫자 0.031 · 칸 간격 0.104)에 맞춤: 체력 · 탄약 36, 예비탄 18, 키 14, 바닥 간격 `HUDBottomMargin` 20. 체력 · 방어구 막대 없이 숫자만. 상자 대신 아래 가운데 줄 전체 뒤에 검은 그늘(아래로 진하고 양옆으로 사라짐, 1400×200, 코드로 만든 텍스처). [ ] 그늘 화면 확인(창 최소화로 못 봄). PIE: 양쪽 초상화 5개 · 점수, 사망 시 바깥쪽이 어두워짐 로그 확인. [x] PIE 화면 확인(카드 5장일 때도 안 겹침)
- [x] 요원 선택 화면 — 매치 시작 전 `EWDRoundPhase::AgentSelect`(규칙 `AgentSelectTime`: Full 30초 · Test 10초, 그동안 아무도 스폰 안 됨) → 첫 라운드. 게임모드 `Agents` 목록 → `AWDGameState::GetAgents`(복제). 고르기 `AWDPlayerController::ServerChooseAgent` → `AWDGameMode::ChooseAgent`, 팀 내 중복 금지(`AWDGameState::CanChooseAgent`: 팀원이 덜 고른 요원만 — 5명에 4요원이라 다 차면 겹침 허용), 봇은 단계 시작과 함께 바로 정함(`AssignAgents(true)`), 사람은 봇의 요원을 세지 않고 고르며 겹친 봇만 다른 요원으로 바뀜(`ReassignBotAgents`). 사람이 모두 고르면 1초 뒤 첫 라운드(`CheckAgentSelectDone`), 아니면 시간 끝에 못 고른 사람은 무작위. 중간 참가자도 같은 방식. `UWDAgentSelectWidget`(HUD가 단계 시작 때 열고 끝나면 스스로 닫힘, 닫기 키 없음): 카드(초상화 · 이름 · 역할), 남은 초, 올린/고른 요원의 설명 · 능력(키 · 이름 · 궁극기 점수), 팀원 선택. 치트 `WDAgent 이름`(아무 때나 바꾸고 능력 가득), `WDShoot`은 보이는 적 없으면 정면으로 쏨(능력 시험용). [x] 화면 표시 · 시간 끝나면 자동 배정 · 라운드 시작 PIE 확인, [x] 카드 고르기(포커스 + Enter) → 1초 뒤 라운드 시작 PIE 확인, [ ] 한국어 번역

- [x] FPS_LAST 스킬 UI 에셋 가져오기 — `Content/Assets/Art/UI`(원래 경로 그대로라 내부 참조가 이어짐): 스킬 슬롯 재질 2종 · 피격 방향 · 탄약 원형 재질, SkillFrame · 스킬 아이콘(가속 · 치유 · 궁극 · 얼음 4종) 텍스처, `Font/CharkraPetch`. 마켓 팩은 라이선스 확인 전이라 안 가져옴
- [~] 요원 3명 완성 (2026-11-02 재기획: 3명만, 하나씩 끝까지). 역할 하나 · 테마 하나, 이름은 그대로
  - **완성 기준** (능력마다 전부): ① 동작 — 시전 시간 · 취소 · 판정, 원격 클라이언트 확인 ② 보임 — 1인칭 손 동작 · 시전/적중 효과 · 소리 ③ UI — 고유 아이콘 · 이름/설명 번역 · 구매 메뉴 · 스킬 바 ④ 봇 — 쓰는 규칙 ⑤ 수치 — 세 요원 수치표 하나로 맞춤 ⑥ 요원 — 초상화 · 선택 화면 설명
  - 순서: 워든 → 볼트 → 아틀라스. 끝에 정리: `DA_Agent_Recon` · 안 쓰는 능력 BP(음파 탐지 · 광역 탐지 · 포격 · 과부하 · 결속 등) 삭제
  - [~] **워든** (`DA_Agent_Guardian`, 감시 / 얼음 · 치유, 세이지식 조작) — C 얼음벽 $300 · Q 냉기 구체 $150 최대 2 · E 치유(무료 1, 40초) · X 부활(7점). 기능은 됨, 완성 기준 채우기
    - [x] ① 동작 다듬기 — 시간 회복 `UWDGameplayEffect_Heal`(0.25초 틱, `HealTime` 4초, 받는 동안 `State.Healing`, 죽으면 제거). 장치 시전 `AWDDeviceWeapon::CastTime`(충전은 끝날 때, 그동안 무기 교체 · 발사 불가 · `CastMoveSpeedScale`로 느려짐, 죽으면 취소, 조준을 떼도 이어짐, `BeginCast` · `CanFinishCast`) · `AWDCharacter::BeginCast` · HUD 시전 막대(스킬 바 위). 부활 1.5초 시전 · 이동 ×0.3, 시전 시작 때 고른 시체에 붙음. 벽 솟기 0.5초 · 수명 마지막 1초 가라앉기(충돌 함께, 서버 시간 기준, 움직일 때만 틱). 소유 클라이언트는 장치 어빌리티의 끝을 서버로 보내지 않음(시전 중 서버가 취소되던 문제). 치트 `WDKill 이름`. [x] PIE: 자기 치유 14→44(4초), 사망 시 회복 끊김, 벽 0→2.6 솟기 · 가라앉아 30초에 사라짐, 부활이 쏜 뒤 1.6초에. [ ] 시전 막대 화면 확인, [x] 팀원 조준 치유(23→83), [ ] 원격 클라이언트 2명
    - [x] 조준 대상 표시 — 조준으로 대상을 고르는 장치(`AWDDeviceWeapon::UsesAimTarget` · `FindAimTarget`: 조준 치유 · 부활)를 들고 있으면 소유 클라이언트가 0.1초마다 대상을 다시 골라, 그 팀원(시체) 몸에 초록 윤곽(`AWDCharacter::SetAbilityTargeted`, `AbilityTargetColor`, 적 윤곽 재질 재사용)과 조준 아래 "치유 → 이름 · 체력 n/100"(`GetAimTargetDetail`). 치유는 다친 팀원만 대상이라 가득 찬 팀원은 표시 안 함. 실제 사용과 같은 함수로 골라 표시와 결과가 같다. 치트 `WDKill "이름" [피해]`(이름에 공백 있으면 따옴표). [x] PIE: 조준 시 윤곽 · 글, 돌리면 사라짐, 화면 확인
    - [x] 둔화 지역 · 냉기 구체(얼음 Q) — `AWDSlowZone`(바닥 원기둥: 반경 5.5m · 높이 2.5m · 6초, 최고 속도 ×0.5 · 점프 ×0.6, 아군도 느려짐, 겹치면 가장 센 것), `UWDSlowZoneSubsystem`에 등록, 이동 컴포넌트가 이동마다 자기 위치로 물음(끝 시각 복제 → 예측과 서버가 같음). `AWDSlowProjectile`은 처음 닿은 곳 아래 바닥에 `ZoneClass`를 깜. 에셋 `BP_Ability_ColdOrb` · `BP_ColdOrbProjectile` · `BP_SlowZone_ColdOrb` · 데칼 `M_SlowZoneDecal`(옅은 원판 + 테두리, Color 파라미터). 봇은 중거리 목표에 던짐. [x] PIE: 지역 안 540→270, 점프 420→252, 끝나면 540. [ ] 바닥 표시 화면 확인, [ ] 원격 클라이언트 예측(보정 튐), [ ] 효과 · 소리
    - [x] 우클릭 보조 사용 — 무기 `AltFireAbility` · `AWDWeapon::HandleAltInput`(능력을 든 동안 우클릭은 조준 대신 보조 사용). 투사체 능력 우클릭은 가볍게 던지기(`AltLaunchSpeed` 700 · 위로 10도), 장치는 `CanUseAlternate` · `UseAlternate`(`UWDGameplayAbility_UseDeviceAlt`). 치트 `WDAlt`. [x] PIE: 가볍게 던지기 속도 693
    - [x] 치유 좌/우클릭 — `AWDHealDevice::TargetRange`(25m)가 있으면 좌클릭은 조준선(6도) 안의 보이는 다친 팀원 +60, 우클릭은 자기 +30(`SelfHealAmount`). 봇은 다친 팀원(체력 60% 아래, 사거리 0.9배 안, 보임, 교전 중 아님)을 겨눠 치유하고 없으면 자기 치유. [x] PIE: 자기 치유 +30, [x] 봇 팀원 치유(다친 플레이어를 봇 둘이 겨눠 40 → 70), [ ] 시간에 걸쳐 차는 치유 효과 · 소리
    - [x] 얼음벽 — `AWDShieldWall`에 칸(`Segments`) · 칸 체력(`SegmentHealth`, 부서진 칸 비트 복제), 체력 속성 없는 대상은 총알이 `TakeDamage`로 피해(팀 구분 없음). `AWDShieldDevice::PlaceRange`(12m)면 조준한 바닥에 설치, 들고 있는 동안 로컬 미리보기(`PreviewMaterial`), 우클릭 90도 회전(`ServerSetRotated`). `BP_IceWall` 4칸 × 800 · 30초, 재질 `M_IceWall` · `M_WallPreview`. [x] PIE: 미리보기 · 회전 0→90 · 설치 · 칸 체력 0이면 부서지고 총알이 빈 칸을 지나감. 폭발(`WDExplosion::ApplyDamage`)도 범위 안의 성한 칸마다 점 피해(엄폐에 막히면 없음, 누구 폭발이든). 봇: 수비일 때 8m 넘게 떨어진 목표가 보이면 목표 쪽 5m(목표까지 절반 이내) 바닥을 겨눠 시선을 가로질러 세움. [ ] 벽 화면 확인, [ ] 솟아오르는 연출 · 녹음 · 소리, [x] 폭발 피해(포격이 네 칸에 각각 72~113), [x] 봇 사용(수비 봇 둘이 세움, 총알 칸당 26)
    - [x] 부활 궁극기 — `AWDReviveDevice`(10m · 12도 안의 보이는 팀원 시체, 캡슐 자리로 판정해 머신마다 같음) → `AWDGameMode::Revive`: 시체는 남기고 같은 플레이어에게 새 병사를 그 자리에 `RestartPlayerAtTransform`(기본 무기 · 사망 때 남은 능력 충전 · 체력 가득, 방어구 없음). 치트 `WDRevive [이름]`. [x] PIE: 시체 조준 → Bot 4 부활. 봇: 교전 중이 아니고 사거리 0.9배 안에 보이는 팀원 시체가 있으면 겨눠 시전. [x] 사람 플레이어 부활(봇이 되살림 → 관전이 끝나고 1인칭 · HUD로 돌아옴, 화면 확인. 입력은 미확인), [ ] 효과 · 소리, [x] 시전 시간(1.5초, 봇 시전 1.7초 뒤 부활), [x] 봇 사용(`Bot 1 revived Bot 2`)
  - 볼트 · 아틀라스 능력 기준(2026-11-02): 플레이 느낌(빠르게 치고 빠지는 돌격 · 연막 깔고 옮겨 다니는 제어)만 참고하고, 발로란트 요원 하나의 능력 구성과 겹치지 않게 요원마다 고유 방식 1~2개. 수치는 ⑤ 수치표에서 맞춤
  - [ ] **볼트** (`DA_Agent_Entry`, 돌격 / 번개) — 빠르게 치고 빠지기
    - C 번개 발판 — 조준한 바닥(8m 안)에 설치, 밟은 사람(아군 · 적 모두)을 위로 튕겨 올림. 15초 뒤 사라짐
    - Q 번개 섬광 — 지금 섬광에 번개 연출(섬광은 볼트만)
    - E 섬전 질주 — 짧은 돌진(지금 추진기), 지나간 길에 2초간 전기 흔적: 밟은 적은 잠깐 드러남(`AWDCharacter::Reveal`). 무료 1 · 시간 재충전
    - X 전류 폭주 — 8초간 이동 · 장전이 빨라짐, 처치하면 시간 연장(지금 체력 과부하 · 낙뢰 계획 대체)
  - [ ] **아틀라스** (`DA_Agent_Strategist`, 제어 / 안개) — 연막을 깔고 그 사이로 옮겨 다니기
    - C 안개 걸음 — 내 연막 안에 있을 때 조준한 다른 내 연막으로 짧은 시전 뒤 순간 이동(시전은 소리 · 표시로 상대도 알 수 있음)
    - Q 가림 구체 — 던지는 구체, 맞은 곳 근처 적의 시야가 잠깐 좁아짐(화면 가장자리 어둡게)
    - E 안개 구체 — 지도에서 고른 곳에 연막(지금 연막 발전형), 라운드마다 무료 2 · 재충전 없음
    - X 짙은 안개 — 넓은 구역에 일정 시간, 안의 적은 미니맵 · 핑 · 발소리 정보가 끊김
    - 세열 · 섬광 · 광역 탐지는 뺌

## 4. 봇
- [x] 봇 정리 — 거점 · 분대 · 차량 · 부활 로직 제거(0단계), 시야 · 조준 · 소음 조사는 유지
- [~] 라운드 행동 — [x] 구매(1라운드 포함: 첫 라운드는 GameState가 경기 진행을 안 다음 틱에 시작), [x] 폭탄 소지 봇은 무작위 구역으로 가서 설치, 떨어진 폭탄은 공격 봇이 주우러 감, 설치되면 수비 봇 전원이 해체하러 감(`AWDBotController::UpdateBombObjective`), [x] 구역 지키기 · 역할 나누기(`AWDBotController::GetPost`: 수비는 팀 순서대로 구역에 나뉘어 `SiteRadius` 안에서 자리 옮기며 지킴, 공격은 돌파 · 정찰 요원이 이번 라운드 구역으로 먼저 · 나머지는 운반자 호위 `EscortRadius`, 설치 후 폭탄 지킴. 공격 구역 = 봇 운반자가 고른 곳 또는 폭탄에서 가까운 곳). [x] 구역 안 엄폐 지점(`PickCoverSpot`: 구역 둘레 8곳 중 적이 올 쪽(상대 스폰 중심)으로 가슴 높이가 막히고 눈높이는 트인 곳). [ ] 화면으로 위치 확인
- [x] 교전 동작(`WDBotController_Combat.cpp`) — 목표는 거리 · 돌릴 각도 · 설치/해체 중 · 나를 겨누는지로 고름, 시선은 `MaxTurnRate`까지 부드럽게 돌고 조준이 닿아야 쏨(순간 조준 없앰), 교전마다 `HeadAimChance`로 머리 노림, 멈춰 쏘기 ↔ 옆으로 비키기 반복(판단 주기 교전 중 0.1초), 먼 거리 연사는 짧은 점사 · 앉아 쏘기, 단발은 퍼짐 가라앉으면 쏨, 체력 낮거나 탄창 비면 적 시야 밖으로 물러나 재장전, 놓친 적은 사라진 곳을 겨누고 기다렸다 걸어서 확인. [x] PIE 봇끼리 라운드 끝까지(헤드샷 킬 확인), [ ] 화면으로 움직임 확인
- [x] 스킬 사용(간단한 것부터) — `UpdateAbilities`: `AbilityPause`(4초)마다 쓸 만한 것 하나(`WantsToUse`)를 꺼내 0.4초 뒤 사용, 충전 남으면 1초 뒤 총으로. 치유: 체력 60% 미만(교전 중엔 궁극기만) · 팀 치유는 다친 아군이 범위에 있을 때, 탐지: 적이 안 보일 때 경보가 있거나 공격 구역 근처(궁극기는 바로), 포격: 15m~사거리 적, 방패: 수비 중 8m 밖 적, 세열 수류탄: 7~20m 적, 섬광: 경보 지점이나 앞의 구역에 던지고 터질 때까지 등 돌림, 연막: 공격은 구역에서 수비 쪽 8m 앞 · 수비는 해체하러 가는 폭탄 위(이미 연기 있으면 안 씀), 돌진: 구역 · 폭탄 15m 안으로 이동 중, 가속: 30m 안으로 이동 중(즉시 사용이라 꺼내지 않음). 던지기는 `SuggestProjectileVelocity`로 포물선 조준. 전투 단계에서만 씀. PIE 3라운드: 음파 · 방패 · 수류탄 · 응급 치료, 섬광 · 연막 · 돌진 사용 확인(`LogMultiFPS Verbose` "uses"). [ ] 궁극기 사용 확인, [ ] 던진 곳 화면 확인

## 5. 맵
- [ ] 실전 맵 1개 — 설치 구역 2곳, 길 3개, 자체 디자인. 가져온 에셋 · 마켓 에셋으로 꾸미기
  - [x] 그레이박스 `L_Outpost` (150×120m) — `Tools/Map/build_outpost.py`로 다시 생성. 길 A Main · Mid · B Main, A Link(미드↔A Main), 타워 둘레 Courtyard에서 두 사이트 짧은 문, 수비는 Back Hall로 사이트 뒷문. 지도 이미지 · 콜아웃 13곳, 로비 맵 목록 맨 앞. 봇 설치 · 해체 확인
  - [x] 꾸미기 1차 — 사막 전초기지. WarDogs의 MilitaryTrench 소품 · 땅 재질을 `/Game/MilitaryTrench`로 가져옴(안 쓰는 크레이터 · 철판 · 흙벽 메시는 뺌). `Tools/Map/make_outpost_materials.py`: 늘린 상자에 같은 밀도로 깔리는 삼면 투영 재질 `M_WorldAligned` + `MI_Outpost_*`(흙바닥 · 사이트 흙벽 · 건물 회벽 · 엄폐 블록 초록/녹/파랑). `Tools/Map/dress_outpost.py`(그레이박스 빌드 끝에도 실행): 상자 크기 · 위치는 그대로 두고 재질, 벽을 따라 모래주머니 · 드럼통 · 상자 · 통나무 · 탄 나무(충돌 있음, 앞에 7m 비움, 스폰 · 사이트 중앙 비움), 바닥 잔해 · 바깥 벽 철조망(충돌 없음), 늦은 오후 해 · 구름 · 안개 · 후처리. 배치 상수는 `Tools/Map/outpost_layout.py`. [x] 뷰포트 화면 확인, [x] PIE 봇 교전 확인, [ ] 직접 플레이로 동선 · 소품 걸림 확인
  - [x] 꾸미기 2차 — 건물 형태 · 높낮이. 사이트 뒤 단상(1.3m, 계단 4칸 26cm, `outpost_layout.PLATFORMS`, 그레이박스 빌드가 만듦, 지도 이미지에도 그려짐). 꾸미기에 건물 처마 · 굽도리, 높이가 다른 윗층(타워는 +9m), 길 쪽 벽면 창문 줄 · 문(문 앞엔 소품 안 놓음), 사이트 벽 · 바깥 벽 머리돌 — 모두 충돌 없는 상자(윗층만 충돌, 손 닿지 않는 높이). 재질 Trim · Door · Window · Concrete 추가. `export_level.py`는 Dressing 폴더를 지도에서 뺌. [x] 뷰포트 화면, [x] PIE 봇 설치 · 폭발승 · 섬멸승, [ ] 직접 플레이로 단상 오르내리기 · 시야 확인
  - [ ] 3차 — 사이트 표지 · 길 안내, 바닥 데칼, 실내 조명, 먼지, 환경음, 맵 밖 배경
- [x] 미니맵 이미지 · 지역 이름 콜아웃 — `AWDMapInfo::Callouts`(이름 · 중심 · 반크기, 겹치면 작은 쪽), 미니맵 아래에 지금 있는 곳, 지도 화면에 각 이름. L_TestRange는 8곳(A/B 사이트 · 연결로 · A/B 통로 · 미드 · 양 진영). 이미지는 `Tools/Map`

## 6. 매치 흐름 · UI
- [x] HUD 하단 나침반 띠 제거(`UWDCompassWidget` 삭제, 미니맵 방위 표시는 그대로)
- [x] 로비 = 사람 한 팀 대 봇 팀 — 로비의 사람은 모두 `AWDLobbyGameMode::PlayersTeam`(0팀), 최대 5명(로비 `MaxPlayers`도 5로 묶음). 준비 · 팀 바꾸기 없음. 방장은 언제든 START MATCH(빈 팀원 자리는 봇), 새로 들어온 사람으로 5명이 차면 `FullCountdown`(5초) 뒤 저절로 시작 · 그 사이 누가 나가면 취소(매치에서 돌아와 5명인 경우는 방장이 시작). 로비는 `MatchRules`(기본 `Quick`) 규칙으로 매치를 엶. 매치 쪽: 로비에서 시작한 매치(`bFromLobby`)는 중간 참가자도 사람 팀으로, 접속 상한 5. `Quick` 규칙: 첫 공격 팀 무작위(`bRandomFirstAttackers`) · 3라운드 후 교대 · 최대 6라운드(`MaxRounds`, 4승이면 먼저 끝, 3:3 무승부) · 연장전 없음. [ ] PIE 확인: 카운트다운 · 취소, 방장 시작, 무작위 진영 · 6라운드 종료 · 무승부, 중간 참가자 팀
  - 그대로인 것: 팀은 심리스 이동으로 매치에 넘어가고(`AWDLobbyPlayerState::CopyProperties`) 경기 뒤 로비로 돌아옴. 로비에서 시작한 매치는 팀 변경 거절(`Locked`) · 자동 균형 안 함, 빈자리는 봇. PIE 확인은 `net.AllowPIESeamlessTravel 1` 필요(로비→매치 확인, 매치→로비는 PIE 심리스 이동 중 엔진 크래시라 미확인)
- [x] 점수판 — 처치 · 사망 · 도움 · 크레딧 · 궁극기 상태. 레벨 · 요원 · 이름 · 궁극기(포인트/비용, 다 차면 READY) · 크레딧(우리 팀만, 돈은 모두에게 복제) · K/D/A. 도움 = 피해자를 다친 적이 있는 다른 적(`AWDCharacter::GetAttackers`, 섬광은 아직 안 침)
- [x] 적 · 아군 구분 — 적은 몸에 빨간 윤곽 광(`M_EnemyHighlight` 오버레이, 프레넬 · 반투명 · 벽에 가려짐, `AWDCharacter::EnemyHighlightMaterial`, 팀 · 사망 이벤트로만 갱신), 아군은 머리 위 파란 ◆ + 이름(월드 마커, 벽 너머도 보임). 색약 옵션: 설정 > 일반 "Enemy colour" 빨강 · 노랑 · 보라(`UWDGameUserSettings::EnemyColorIndex`). HUD의 적 색은 `WDUIStyle::GetEnemyColor()`, 몸 윤곽은 빨강이 아니면 `M_EnemyHighlight`의 Color 파라미터를 바꾼 동적 인스턴스. HUD 노랑은 확인, 몸 윤곽 색은 화면 확인 못 함
- [x] 킬피드 · 핑 정리 — 폭탄 핑(차량 핑은 0단계에서 제거). 킬피드에 HEADSHOT(마지막 피해의 뼈가 `HeadBone` 아래, 로그에도 표시). 떨어지거나 설치된 폭탄 200 안에 핑 → BOMB 핑(주황, 폭탄을 따라감, 누가 주우면 사라짐 — 들고 있는 사람 위치 노출 방지). 폭탄 핑은 시점 조작이 안 돼 화면 확인 못 함
- [x] 매치 결과 화면 — 라운드 기록, 개인 성적. 점수판 아래 라운드 칸(이긴 팀 색, K 섬멸 · T 시간 · B 폭발 · D 해체, `AWDGameState::GetRoundHistory`), 경기 뒤엔 내 성적 줄(처치 · 사망 · 도움 · 헤드샷 처치). 따로 화면을 만들진 않고 경기 뒤 배너 + 점수판을 씀
- [x] 항복 투표(선택) — 메뉴 VOTE TO SURRENDER 또는 콘솔 `Surrender`. 팀의 사람 전원이 30초 안에 찬성하면(봇은 따름) 상대 팀 승리, 투표마다 팀에 "n of m" 알림, 시간이 지나면 실패 알림. 혼자일 때 PIE 확인, 여러 사람 투표는 미확인

## 7. 네트워크 · 마무리
- [x] 세션 — 방 목록(Online Subsystem). LAN만: OnlineSubsystemNull(`DefaultPlatformService=Null`), `UWDSessionSubsystem`. 로비가 BeginPlay에서 세션을 알리고(listen · 데디 둘 다) 메인 메뉴로 오면 세션을 나감. 매치가 시작되면 엔진(AGameSession)이 세션을 시작해 목록에서 빠지고, 매치가 끝나 로비로 오면 다시 보임(`bAllowJoinInProgress` 끔). 꽉 찬 방은 Null이 검색에 답하지 않음. 메인 메뉴 FIND GAMES → "이름  인원/최대" 고르기 + JOIN. IP 참가는 진행 중 매치에도 됨. IP 참가는 그대로. PIE 2창(Standalone)으로 호스트 → 검색 → 참가 확인. 인터넷 방 목록은 Steam/EOS 서브시스템이 있어야 함
- [ ] 데디케이티드 서버 빌드 검증 — `MultiFPSServer.Target.cs`는 있지만 설치판(런처) 엔진은 서버 타깃을 못 만듦("Server targets are not currently supported from this engine distribution"). 소스 빌드 엔진 필요, 사용자
- [ ] 사운드 — 라운드 알림, 스킬(폭탄 경고음은 1단계 폭탄 항목)
- [x] 다국어 — 새 글 번역. 1~7단계에서 늘어난 90개(요원 · 스킬 · 무기 이름, 콜아웃, 점수판 · 라운드 기록(섬 · 시 · 폭 · 해), 로비 팀, 항복 · 색약 · 방 찾기)를 `ko/Game.po`에 번역, PIE 한국어로 메인 메뉴 · 매치 HUD 확인

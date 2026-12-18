# MultiFPS

**언리얼 엔진 5.8 C++로 만든 5대5 라운드제 전술 FPS**

라운드마다 무기를 사고, 요원의 전술 장비로 길을 열고, 폭탄을 설치하거나 해체합니다.

**다운로드 (Windows 64비트):** [MultiFPS_v1.0.5.zip](https://drive.google.com/file/d/1kTaGOsTUNTDEDKnJMgpmne75O1hIYmuY/view?usp=drive_link) — 압축을 풀고 `MultiFPS.exe` 실행

![메인 메뉴](Docs/Images/main_menu.jpg)

---

## 특징

| | |
|---|---|
| 🎯 **라운드제 5대5** | 13승 선승, 12라운드마다 공수 교대, 연장은 2승 차 |
| 💰 **경제** | 구매 시간에 무기 · 방어구 · 능력 충전을 사고, 라운드 결과에 따라 돈을 받음 |
| 💣 **폭탄** | 공격팀은 A/B 구역에 설치, 수비팀은 해체 |
| 🧑‍✈️ **요원 3명** | 능력은 판타지가 아닌 현대 전술 장비(섬광탄, 바리게이트, 재머 …) |
| 🔫 **사격** | 히트스캔, 벽 관통(표면별 배율), 서버 지연 보상 |
| 🤖 **봇** | 빈자리를 봇이 채움. 분대 역할 · 공격 계획 · 팀 경제 판단 · 연막 대응, 난이도 4단계. 혼자서도 5대5 가능 |
| 🏆 **MVP 하이라이트** | 전투 점수(피해 · 첫 킬 · 설치 · 해체 · 클러치)로 MVP를 뽑고, 서버가 기록해 둔 그 선수의 최고 연속 처치 장면을 매치 끝에 모든 화면에서 같이 재생 |
| 🗣️ **음성 · 자막** | 요원 선택 · 능력 · 사망 대사와 자막, `F1` 능력 설명, 킬피드 어시스트(피해 50 이상) |
| 🏹 **연습장** | 메인 메뉴에서 혼자 입장. 표적(정지 · 좌우 이동) · 적 봇 추가, 언제든 무료 구매, 능력 재충전, 폭탄 설치 · 해체 연습 |
| 🌐 **멀티플레이** | 리슨 서버, LAN 방 찾기 또는 IP 직접 접속 |
| ⚙️ **설정** | 키 바꾸기, 조준선 꾸미기(색 · 외곽선 · 점 · 선 길이 · 두께 · 간격), 첫 실행 자동 품질 · 세부 그래픽 옵션 |
| ⚡ **성능** | GTX 1660 · 1080p · 봇 10명 기준 중간 옵션 약 168fps |
| 🌏 **다국어** | 한국어 · 영어 |

## 요원

<table>
<tr>
<td align="center" width="33%"><img src="Tools/Portraits/T_Portrait_Volt.png" width="160" alt="볼트"><br><b>볼트</b> · 돌파</td>
<td align="center" width="33%"><img src="Tools/Portraits/T_Portrait_Atlas.png" width="160" alt="아틀라스"><br><b>아틀라스</b> · 전략</td>
<td align="center" width="33%"><img src="Tools/Portraits/T_Portrait_Warden.png" width="160" alt="워든"><br><b>워든</b> · 수호</td>
</tr>
<tr>
<td>섬광탄, 돌파 대시, 가스 발판, 아드레날린</td>
<td>연막 투하, 연막 잠행, 최루탄, 재머</td>
<td>바리게이트, 구급상자, 철조망, 제세동기</td>
</tr>
</table>

## 스크린샷

<table>
<tr>
<td width="50%"><img src="Docs/Images/agent_select.jpg" alt="요원 선택"><br>요원 선택</td>
<td width="50%"><img src="Docs/Images/buy_phase.jpg" alt="구매 시간"><br>구매 시간</td>
</tr>
<tr>
<td><img src="Docs/Images/buy_menu.jpg" alt="상점"><br>상점</td>
<td><img src="Docs/Images/combat.jpg" alt="교전"><br>교전</td>
</tr>
<tr>
<td colspan="2"><img src="Docs/Images/victory.jpg" alt="결과 화면"><br>결과 화면</td>
</tr>
</table>

## 시작하기

### 준비물
- **Unreal Engine 5.8**
- **Visual Studio 2022** (C++ 게임 개발 워크로드)
- Windows 10/11

### 빌드 · 실행
1. 저장소를 받습니다.
2. `MultiFPS/MultiFPS.uproject`를 우클릭 → **Generate Visual Studio project files**.
3. `MultiFPS.sln`을 열고 `MultiFPSEditor` · `Development Editor` · `Win64`로 빌드합니다.
4. 에디터에서 `L_MainMenu` 맵을 열고 **Play**.

> 혼자 해 보려면 메인 메뉴에서 **봇전** → **시작**, 연습만 하려면 위쪽 **연습장**(표적 · 봇은 `Esc` 메뉴에서 추가). 매치 맵(`L_Outpost`, `L_TestRange`)을 바로 Play해도 됩니다.

### 조작

| 키 | 동작 |
|---|---|
| `1` `2` `3` `4` | 주무기 · 보조무기 · 근접 · 폭탄 |
| `C` `Q` `E` `X` | 요원 능력 (`E` 시그니처, `X` 궁극기) |
| `B` | 상점 (구매 시간에만 구매 가능, 연습장은 언제든) |
| `F1` | 내 요원 능력 설명 |
| `Esc` | 게임 메뉴 (설정 · 나가기, 연습장 도구) |
| `F3` | 디버그 통계 |

키는 게임 안 **설정**에서 바꿀 수 있습니다.

## 프로젝트 구조

```
Unreal_Project_MultiFPS/
├── MultiFPS/
│   ├── Source/MultiFPS/   C++ 코드 (Game, Player, Character, Weapon, UI, AI …)
│   ├── Plugins/           게임 클래스를 모르는 재사용 플러그인 (사격 판정 · 전술 핑)
│   ├── Content/           에셋 (맵, 블루프린트, 데이터, UI)
│   └── Config/            프로젝트 설정
├── Tools/                 에디터 파이썬 스크립트 (맵, 초상화, 무기 데이터)
└── Docs/                  개발 문서
```

## 플러그인

게임 모듈에 의존하지 않아 다른 프로젝트에 그대로 옮겨 쓸 수 있습니다.

| 플러그인 | 내용 |
|---|---|
| [WDHitRegistration](MultiFPS/Plugins/WDHitRegistration/README.md) | 히트스캔 사격 판정: 클라이언트 판정 + 서버 지연 보상(캡슐 되감기) · 벽 관통 재측정 |
| [WDTacticalPing](MultiFPS/Plugins/WDTacticalPing/README.md) | 팀 핑(위치 · 적 · 목표물): 서버가 대상을 정해 같은 팀에만 전달, 게임과는 인터페이스 하나로 연결 |

## 문서

| 문서 | 내용 |
|---|---|
| [Architecture.md](Docs/Architecture.md) | 개발 구조: 클래스 계층, 호출 경로, 네트워크 |
| [DevelopmentPlan.md](Docs/DevelopmentPlan.md) | 할 일 · 진행 상황 |
| [ImplementationNotes.md](Docs/ImplementationNotes.md) | 항목별 구현 상세 |
| [AIWorkNotes.md](Docs/AIWorkNotes.md) | AI와 함께 개발하며 알게 된 것 |
| [CLAUDE.md](CLAUDE.md) | 빌드 명령, 규칙, 치트 명령 |

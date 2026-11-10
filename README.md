# MultiFPS

**언리얼 엔진 5.8 C++로 만든 5대5 라운드제 전술 FPS**

라운드마다 무기를 사고, 요원의 전술 장비로 길을 열고, 폭탄을 설치하거나 해체합니다.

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
| 🤖 **봇** | 빈자리를 봇이 채움. 혼자서도 5대5 가능 |
| 🌐 **멀티플레이** | 리슨 서버, LAN 방 찾기 또는 IP 직접 접속 |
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

> 혼자 해 보려면 메인 메뉴에서 **봇전** → **시작**. 매치 맵(`L_Outpost`, `L_TestRange`)을 바로 Play해도 됩니다.

### 조작

| 키 | 동작 |
|---|---|
| `1` `2` `3` `4` | 주무기 · 보조무기 · 근접 · 폭탄 |
| `C` `Q` `E` `X` | 요원 능력 (`E` 시그니처, `X` 궁극기) |
| `B` | 상점 (구매 시간에만 구매 가능) |
| `F3` | 디버그 통계 |

키는 게임 안 **설정**에서 바꿀 수 있습니다.

## 프로젝트 구조

```
Unreal_Project_MultiFPS/
├── MultiFPS/
│   ├── Source/MultiFPS/   C++ 코드 (Game, Player, Character, Weapon, UI, AI …)
│   ├── Content/           에셋 (맵, 블루프린트, 데이터, UI)
│   └── Config/            프로젝트 설정
├── Tools/                 에디터 파이썬 스크립트 (맵, 초상화, 무기 데이터)
└── Docs/                  개발 문서
```

## 문서

| 문서 | 내용 |
|---|---|
| [Architecture.md](Docs/Architecture.md) | 개발 구조: 클래스 계층, 호출 경로, 네트워크 |
| [DevelopmentPlan.md](Docs/DevelopmentPlan.md) | 할 일 · 진행 상황 |
| [ImplementationNotes.md](Docs/ImplementationNotes.md) | 항목별 구현 상세 |
| [AIWorkNotes.md](Docs/AIWorkNotes.md) | AI와 함께 개발하며 알게 된 것 |
| [CLAUDE.md](CLAUDE.md) | 빌드 명령, 규칙, 치트 명령 |

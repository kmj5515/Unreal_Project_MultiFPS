// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CheatManager.h"
#include "WDCheatManager.generated.h"

class AWDCharacter;
class AWDWeapon;

/**
 * 테스트용 콘솔 명령. 치트가 허용되는 곳(PIE, 개발 빌드)에서만 쓴다. 서버 상태를 직접 바꾸므로
 * 스탠드얼론과 리슨 서버 자신의 플레이어에서만 동작하고 원격 클라이언트에서는 안 된다.
 */
UCLASS()
class MULTIFPS_API UWDCheatManager : public UCheatManager
{
	GENERATED_BODY()

public:
	/** 로컬 플레이어의 캐릭터에 무기처럼 피해를 준다. */
	UFUNCTION(Exec)
	void WDDamageSelf(float Amount = 1000.f);

	/** 로컬 플레이어의 잔액에 Amount를 더한다. 음수면 뺀다. */
	UFUNCTION(Exec)
	void WDAddMoney(int32 Amount);

	/** 로컬 플레이어의 이번 매치 경험치에 Amount를 더한다. */
	UFUNCTION(Exec)
	void WDAddExperience(int32 Amount);

	/** Team(0부터)이 이긴 것으로 매치를 끝낸다. -1이면 무승부. */
	UFUNCTION(Exec)
	void WDEndMatch(int32 Team = 0);

	/** 팀 인원이 얼마나 치우치든 로컬 플레이어를 Number(1부터)번 팀으로 옮긴다. 균형 테스트용. 서버 전용. */
	UFUNCTION(Exec)
	void WDForceTeam(int32 Number);

	/**
	 * 시야 안에서 가장 가까운 적을 향해 돌아서 든 무기를 한 발 쏜다. 발사 입력과 같다.
	 * 입력만 쓰므로 클라이언트에서도 되며, 마우스 없이 명중 테스트를 할 때 쓴다. TargetName이 있으면 이름에 그 글자가
	 * 든 적만 대상으로 한다. 시야에 적이 없으면 능력을 쓸 때처럼 보는 방향으로 쏜다. bHead면 몸 가운데 대신 머리를 겨눈다.
	 */
	UFUNCTION(Exec)
	void WDShoot(const FString& TargetName = TEXT(""), bool bHead = false);

	/**
	 * Seconds 동안 Interval초마다 WDShoot(시야 안 가장 가까운 적). 클라이언트에서 지연 보상 인정 비율을 잴 때
	 * (서버 wd.LagComp.Stats). Seconds가 0 이하면 멈춘다.
	 */
	UFUNCTION(Exec)
	void WDAutoShoot(float Seconds = 60.f, float Interval = 0.4f);

	/** 방아쇠를 Seconds 동안 당긴다(지금 든 무기 · 능력을 시점 방향으로). 마우스 없이 능력을 써 볼 때. */
	UFUNCTION(Exec)
	void WDFire(float Seconds = 0.1f);

	/** 조준 키를 누른 것처럼 조준을 켜고 끈다. 1이면 켬, 0이면 끔. 마우스 없이 조준 · 스코프를 볼 때 쓴다. 클라이언트에서도 된다. */
	UFUNCTION(Exec)
	void WDAim(int32 Enable = 1);

	/** 든 무기의 탄창을 Ammo발로 줄이고 재장전 키를 누른 것처럼 재장전한다. 장전 모습 확인용. 서버(리슨 · 혼자 PIE)에서만 탄이 맞다. */
	UFUNCTION(Exec)
	void WDReload(int32 Ammo = 0);

	/** 병사(이름이 없으면 나)의 폭탄 동작 자세만 켠다(0 끔 · 1 설치 · 2 해체). 폭탄 · 진행은 없다. 손 움직임 확인용, 이 머신에서만. */
	UFUNCTION(Exec)
	void WDBombPose(int32 Action = 2, const FString& Name = TEXT(""));

	/**
	 * 병사(이름이 없으면 나)를 밖에서 보는 카메라로 시점을 옮긴다. Angle은 몸 정면 기준(0 = 앞에서, 90 = 오른쪽에서, 도).
	 * 카메라가 병사에 붙어 따라간다. 3인칭 자세 확인용, 이 머신에서만. WDUnwatch로 되돌린다.
	 */
	UFUNCTION(Exec)
	void WDWatch(float Angle = 60.f, const FString& Name = TEXT(""));

	UFUNCTION(Exec)
	void WDUnwatch();

	/** 든 무기에 우클릭을 한 번 누른 것처럼(능력의 보조 사용 · 벽 돌리기). 클라이언트에서도 된다. */
	UFUNCTION(Exec)
	void WDAlt();

	/** 살펴보기 키를 누른 것처럼. */
	UFUNCTION(Exec)
	void WDInspect();

	/** 이름에 Name이 들어간 죽은 병사(없으면 아무 죽은 병사)를 그 자리에 되살린다. 서버에서. */
	UFUNCTION(Exec)
	void WDRevive(const FString& Name = TEXT(""));

	/** 이름에 Name이 들어간 살아 있는 병사 하나에게 Amount 피해(기본은 죽을 만큼). 능력 시험용. 서버에서. */
	UFUNCTION(Exec)
	void WDKill(const FString& Name, float Amount = 10000.f);

	/** 로컬 플레이어(Name이 있으면 이름에 그것이 들어간 병사)를 (X, Y, Z) 바닥 위로 옮긴다. 발판 · 흔적 시험용. 서버에서(ServerExec). */
	UFUNCTION(Exec)
	void WDTeleport(float X, float Y, float Z, const FString& Name = TEXT(""));

	/**
	 * 클래스 이름에 Name(예: Shotgun)이 들어간 카탈로그 무기를 해당 슬롯의 무기 대신 지급하고 든다.
	 * Target이 있으면 이름에 그것이 들어간 살아 있는 병사(봇 3인칭 모습 확인용). 서버 전용.
	 */
	UFUNCTION(Exec)
	void WDGiveWeapon(const FString& Name, const FString& Target = TEXT(""));

	/** 클래스 이름에 Name이 들어간 카탈로그 무기를 구매 메뉴와 같은 서버 경로(AWDGameMode::BuyWeapon)로 산다. 결과는 로그. 서버 전용. */
	UFUNCTION(Exec)
	void WDBuy(const FString& Name);

	/** 로컬 플레이어 요원의 모든 능력을 최대 충전 수로 채운다. bBots면 살아 있는 봇 전부도. 서버 전용. */
	UFUNCTION(Exec)
	void WDFillAbilities(bool bBots = false);

	/**
	 * 이름이나 에셋 이름에 Name(예: Volt, Entry)이 들어간 요원으로 즉시 바꿔 모든 능력을 채운다.
	 * 페이즈나 팀의 선택과 상관없다. 서버 전용.
	 */
	UFUNCTION(Exec)
	void WDAgent(const FString& Name);

	/** 로컬 플레이어 자리에 상대 팀의 전파 방해 지역(아틀라스 X)을 놓는다. 정보 차단 확인용. 서버 전용. */
	UFUNCTION(Exec)
	void WDEnemyFog();

	/**
	 * 로컬 플레이어 시선 앞 Distance(cm) 바닥에 섬광탄(볼트 Q)을 떨어뜨린다. 퓨즈 뒤 터진다. Yaw(도)만큼 옆으로 돌려 놓으면
	 * 비스듬히 본 약한 섬광을 볼 수 있다. 서버 전용.
	 */
	UFUNCTION(Exec)
	void WDFlashbang(float Distance = 500.f, float Yaw = 0.f);

	/** 내가 보는 쪽 Distance(cm) 앞 땅에 폭탄 폭발 연출만 띄운다(피해 · 라운드 없음, 이 머신만). 연출 확인용. */
	UFUNCTION(Exec)
	void WDBombBlast(float Distance = 2500.f);

	/** 로컬 플레이어 발밑에 그 플레이어의 연막(아틀라스 E와 같은 것)을 바로 편다. 연막 잠행 시험용. 서버 전용. */
	UFUNCTION(Exec)
	void WDSmokeHere();

	/** 로컬 플레이어의 시야를 Seconds 동안 좁힌다(아틀라스 Q 최루탄). 서버 전용. */
	UFUNCTION(Exec)
	void WDNearsight(float Seconds = 4.f);

	/** 라운드의 폭탄을 위치와 상관없이 로컬 플레이어에게 준다. 서버 전용. */
	UFUNCTION(Exec)
	void WDGiveBomb();

	/** F1 능력 설명을 누른 것처럼 켜거나 끈다(합성 키 입력 없이 화면 확인용). */
	UFUNCTION(Exec)
	void WDAbilityHelp(int32 bShow = 1);

	/** 연습장 게임 메뉴 버튼과 같은 요청(EWDPracticeCommand 번호): 0 선 표적, 1 움직이는 표적, 2 적 봇, 3 봇 모두 제거, 4 폭탄. */
	UFUNCTION(Exec)
	void WDPractice(int32 Command);

	/** 로컬 플레이어를 Name이라는 폭탄 지점의 중앙으로 옮긴다. 이름이 없으면 첫 지점. 서버 전용. */
	UFUNCTION(Exec)
	void WDGoToBombSite(const FString& Name = TEXT(""));

	/**
	 * 지금 가능한 설치 또는 해체를 시작해 끝날 때까지 이어간다. Name이 있으면 그 병사가 한다(봇의 3인칭 동작 확인용):
	 * 폭탄이 설치 전이면 공격 팀인 그 병사에게 주고, 지점 밖이면 첫 지점 가운데로 옮긴다. 해체는 폭탄 옆으로 옮긴다. 서버 전용.
	 */
	UFUNCTION(Exec)
	void WDBombAction(const FString& Name = TEXT(""));

	/**
	 * 라운드마다 전투가 시작되고 Seconds 뒤 폭탄을 든 병사를 죽여 폭탄을 떨어뜨린다(봇이 줍는지 확인용). 0이면 끈다.
	 * 실행 시점을 못 맞추는 -ExecCmds로도 쓸 수 있게 한 번 켜면 계속 간다. 서버 전용.
	 */
	UFUNCTION(Exec)
	void WDKillCarrier(float Seconds = 15.f);

	/** 모든 봇의 난이도를 바로 바꾼다: Easy · Normal · Hard · Expert. 서버 전용. */
	UFUNCTION(Exec)
	void WDBotSkill(const FString& Skill);

	/** 내가 폭탄 지점(A · B, 비우면 첫 지점) 가운데에 위치 핑을 찍은 것으로 한다(봇의 핑 따르기 확인용). 서버 전용. */
	UFUNCTION(Exec)
	void WDPingSite(const FString& Name);

	/**
	 * 라운드마다 전투가 시작되고 Seconds 뒤 Command를 이 콘솔에서 실행한다. -ExecCmds로 헤드리스 시험 순서를 짜는 용도.
	 * 여러 번 부르면 쌓인다. Seconds가 음수면 모두 지운다.
	 */
	UFUNCTION(Exec)
	void WDRoundExec(float Seconds, const FString& Command);

	/**
	 * 모든 봇이 Slot번 슬롯(0-7, SelectSlot과 같음)의 것을 꺼내고, bUse면 한 번 사용한다. 다른 플레이어에게
	 * 어떻게 보이는지 확인하는 용도다. 구매 시간처럼 쓸 수 없는 곳에서는 사용 효과만 재생된다. 봇은 계속
	 * 판단하므로 다시 집어넣을 수 있다. 효과가 보이는 리슨 서버나 스탠드얼론에서만 쓴다.
	 */
	UFUNCTION(Exec)
	void WDBotsHold(int32 Slot, bool bUse = false);

	/** 이름이나 플레이어 이름에 Name이 들어간 살아 있는 캐릭터(아군 포함)를 바라본다. 이름이 없으면 가장 가까운 캐릭터. */
	UFUNCTION(Exec)
	void WDLookAt(const FString& Name = TEXT(""));

	/** 조준점 아래 표면(물리 재질 · 표면 종류 · 관통 배율)을 로그에 남긴다. bDown이면 발밑. 탄과 같은 복합 충돌로 잰다. */
	UFUNCTION(Exec)
	void WDSurface(bool bDown = false);

private:
	AWDCharacter* GetLocalCharacter() const;
	/** Name이 비면 로컬 캐릭터, 아니면 플레이어 이름에 Name이 들어간 살아 있는 병사(없으면 nullptr). */
	AWDCharacter* FindLivingCharacter(const FString& Name) const;
	/** 클래스 이름에 Name이 들어간 첫 카탈로그 무기. 없으면 로그를 남기고 nullptr. */
	TSubclassOf<AWDWeapon> FindCatalogWeapon(const FString& Name) const;
	/** 클라이언트에서는 서버 상태를 바꿀 수 없으므로 false. */
	bool HasServerAuthority() const;
	static void ApplyDamage(AWDCharacter& Target, float Amount);
	void HandleKillCarrierPhase(class AWDGameState* GameState);

	void HandleRoundExecPhase(class AWDGameState* GameState);

	/** WDRoundExec로 쌓은 명령과 지연(초). */
	TArray<TPair<float, FString>> RoundCommands;
	FDelegateHandle RoundExecHandle;
	TArray<FTimerHandle> RoundExecTimers;
	int32 RoundExecRound = 0;

	/** WDShoot가 돌아선 뒤 쏘기까지(초). 카메라가 돌아간 다음 프레임이어야 시점 방향으로 나간다. */
	static constexpr float ShootDelay = 0.1f;
	FTimerHandle AutoShootTimer;
	FTimerHandle AutoShootEndTimer;
	FTimerHandle FireReleaseTimer;

	UPROPERTY(Transient)
	TObjectPtr<class ACameraActor> WatchCamera;

	float KillCarrierDelay = 0.f;
	FDelegateHandle KillCarrierHandle;
	FTimerHandle KillCarrierTimer;
};

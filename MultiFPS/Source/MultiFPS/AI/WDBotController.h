// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "Perception/AIPerceptionTypes.h"
#include "WDBotController.generated.h"

class AWDBomb;
class AWDBombSite;
class AWDDeviceWeapon;
class AWDProjectileWeapon;
class AWDWeapon;
class APlayerStart;
enum class EWDWeaponSlot : uint8;
class AWDCharacter;
class AWDGameState;
class UAISenseConfig_Damage;
class UAISenseConfig_Hearing;
class UAISenseConfig_Sight;

/**
 * 병사로 뛰는 서버 측 팀원. 플레이어처럼 PlayerState와 팀이 있으며 게임 모드가 같은 방식으로
 * 스폰, 점수 계산, 리스폰한다.
 *
 * 살아 있는 캐릭터가 있고 매치가 진행 중이면 ThinkInterval 타이머로 판단하고, 아니면 멈춘다.
 * - 목표: 보이는 가장 가까운 적. 시야는 모든 폰을 보고하므로 팀 확인은 여기서 살아 있는 PlayerState
 *   팀으로 한다. 폰의 팀은 스폰 뒤에 정해지기 때문이다.
 * - 무기: 목표를 ReactionTime만큼 본 뒤 점사로 쏜다. 조준은 원뿔 안에서 흔들리며, 같은 목표를 오래 볼수록
 *   원뿔이 AimErrorAngle에서 SettledAimErrorAngle로 좁아진다. 목표가 없으면 재장전하고 든 무기가 비면 무기를 바꾼다.
 * - 능력: 때때로 요원의 능력 중 상황에 맞는 것(WantsToUse)을 꺼내 손에 들면 한 번 쓰고 총으로 돌아간다.
 *   다친 때 치유, 들은 적이나 차지할 지점 근처 탐지, 목표에 방어막, 수류탄, 포격, 충전되면 궁극기.
 *   목표가 없으면 들은 적이나 점령할 지점에 섬광을 던지고 터질 때까지 시선을 돌린다. 점령할 지점의 먼 쪽이나
 *   해체하러 가는 설치된 폭탄에 연막을 치고, 그 지점이나 폭탄으로 돌진한다.
 * - 경계: 보이지 않는 적에게 맞거나 총성, 폭발을 들으면 AlertMemory 동안 그쪽으로 몸을 돌려 시야가
 *   적을 잡게 한다. 피격은 플레이어가 이끌지 않는 한 그쪽으로 가게 하고, 소음은 InvestigateDistance 안일 때
 *   그렇게 한다.
 * - 이동: 목표가 있으면 멈춰 쏜다. 없으면 폭탄 목표(UpdateBombObjective)를 수행하거나 위 경계를 따르거나
 *   위치(GetPost)를 지킨다. 수비는 폭탄 지점에 흩어져 자기 지점을 지키고, 공격은 라운드의 지점을 향해 Entry와
 *   Recon 요원이 먼저 가고 나머지는 폭탄 소지자와 함께하며 설치된 뒤에는 폭탄을 지킨다. WanderPause마다 위치 안의
 *   다른 지점으로 옮기고, 지점을 지키거나 설치된 폭탄을 지킬 때는 적이 오는 방향에서 엄폐가 되는 지점을 고른다(PickCoverSpot).
 */
UCLASS(Config = Game)
class MULTIFPS_API AWDBotController : public AAIController
{
	GENERATED_BODY()

public:
	AWDBotController(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	/** 봇의 PlayerState 팀. 지각과 팀이 플레이어와 일치하게 한다. */
	virtual FGenericTeamId GetGenericTeamId() const override;

	virtual FVector GetFocalPointOnActor(const AActor* Actor) const override;
	/** 지점을 향한 투척이 시점을 기울일 수 있게 한다. 엔진은 폰이 아니면 시점을 수평으로 유지한다. */
	virtual void UpdateControlRotation(float DeltaTime, bool bUpdatePawn = true) override;

	virtual void OnMoveCompleted(FAIRequestID RequestID, const FPathFollowingResult& Result) override;

	AWDCharacter* GetBotCharacter() const { return OwnedCharacter.Get(); }

	/** 구매 시간: 이미 주무기가 없으면 살 수 있는 가장 비싼 주무기를 사고, 남은 돈으로 방어구를 산다. */
	void BuyWeapons();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void OnPossess(APawn* InPawn) override;
	virtual void OnUnPossess() override;

	/** 봇이 목표를 고르고 방아쇠를 당기고 경로를 다시 잡는 주기. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot")
	float ThinkInterval = 0.25f;

	/** 새 목표를 쏘기 전에 보는 시간. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Combat")
	float ReactionTime = 0.4f;

	/** 새 목표에 대해 조준이 흔들리는 원뿔의 반각(도). */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Combat")
	float AimErrorAngle = 2.5f;

	/** 같은 목표를 AimSettleTime 동안 쏜 뒤 원뿔의 반각. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Combat")
	float SettledAimErrorAngle = 0.6f;

	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Combat")
	float AimSettleTime = 2.f;

	/** 목표 원점 위로 조준하는 높이. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Combat")
	float AimHeight = 30.f;

	/** 쏘는 최대 거리. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Combat")
	float MaxEngageDistance = 15000.f;

	/** 시야 거리. 시야는 조금 더 멀리서 잃는다. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Senses")
	float SightRadius = 15000.f;

	/** 맞았거나 들었지만 볼 수 없는 적 쪽으로 계속 몸을 돌리는 시간. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Senses")
	float AlertMemory = 8.f;

	/** 이 거리 안의 소음은 가서 확인하고, 더 먼 것은 몸만 돌린다. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Senses")
	float InvestigateDistance = 5000.f;

	/** 경계 출처에 얼마나 가까이 가는지. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Senses")
	float InvestigateRadius = 800.f;

	/** 피격 후 이 시간 동안은 소음이 피해가 온 쪽에서 봇을 끌어내지 못한다. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Senses")
	float UnderFireTime = 3.f;

	/** 자동 무기의 방아쇠를 누르고 있는 시간과 그 뒤의 쉬는 시간. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Combat")
	float BurstDuration = 0.5f;

	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Combat")
	float BurstPause = 0.4f;

	/** 능력 사이의 최소 간격. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Combat", meta = (ClampMin = "0", Units = "s"))
	float AbilityPause = 4.f;

	/** 다른 지점으로 옮기기 전에 한 지점에서 기다리는 시간. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Movement")
	FVector2D WanderPause = FVector2D(2.f, 6.f);

	/** 폭탄 지점이 없는 레벨에서 수비 스폰에서 다음 지점까지의 거리. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Movement", meta = (ClampMin = "0", Units = "cm"))
	float WanderRadius = 1500.f;

	/** 지점을 지키거나 점령할 때 지점 주변 위치의 반경. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Movement", meta = (ClampMin = "0", Units = "cm"))
	float SiteRadius = 700.f;

	/** 호위가 폭탄 소지자에게, 경비가 설치된 폭탄에 유지하는 거리. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Movement", meta = (ClampMin = "0", Units = "cm"))
	float EscortRadius = 600.f;

	/**
	 * 내비메시는 내비게이션 인보커 주변에만 만들어진다. 봇이 조종하는 폰과 활성
	 * 구역이다. 더 먼 곳으로의 경로는 만들어진 범위 끝에서 끝나고 봇이 움직이면서 이어진다(경로 재탐색).
	 */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Navigation", meta = (Units = "cm"))
	float NavigationRadius = 6000.f;

	/** 만들어진 내비메시는 봇이 이만큼 멀어지면 버려진다. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Navigation", meta = (Units = "cm"))
	float NavigationRemovalRadius = 8000.f;

	UPROPERTY(VisibleAnywhere, Category = "Bot")
	TObjectPtr<UAISenseConfig_Sight> SightConfig;

	UPROPERTY(VisibleAnywhere, Category = "Bot")
	TObjectPtr<UAISenseConfig_Hearing> HearingConfig;

	UPROPERTY(VisibleAnywhere, Category = "Bot")
	TObjectPtr<UAISenseConfig_Damage> DamageConfig;

private:
	AWDGameState* GetWDGameState() const;

	/** 빙의한 병사를 추적한다. */
	void SetOwnedCharacter(AWDCharacter* NewCharacter);

	/** 진행 중인 매치에 살아 있는 캐릭터가 있으면 판단한다. */
	void UpdateThinking();
	void Think();
	void StopActing();

	void UpdateTarget();
	void UpdateWeapon();
	/** 상황에 맞는 능력을 꺼내 쓰고 집어넣는다. 능력을 처리하는 동안 true. */
	bool UpdateAbilities();

	/** 능력들을 비교할 기준. 모든 능력에 대해 한 번 계산한다. */
	struct FAbilitySituation
	{
		FVector Location = FVector::ZeroVector;
		const AWDCharacter* TargetCharacter = nullptr;
		float TargetDistance = 0.f;
		bool bAttacker = false;
		const AWDBomb* Bomb = nullptr;
		/** 공격이 곧 올라설 지점. 아직 올라서지 않았다. */
		const AWDBombSite* SiteAhead = nullptr;
		float SiteDistance = 0.f;
		float BombDistance = 0.f;
		/** 설치된 폭탄을 해체하러 가는 중. */
		bool bGoingToDefuse = false;
	};
	FAbilitySituation GetAbilitySituation() const;
	/** 능력 Weapon이 지금 쓸모가 있는지와, 지점에 던지는 능력이면 던질 지점. */
	bool WantsToUse(const AWDWeapon& Weapon, const FAbilitySituation& Situation, TOptional<FVector>& OutSpot) const;
	bool WantsToUseDevice(const AWDDeviceWeapon& Device, const FAbilitySituation& Situation) const;
	bool WantsToThrow(const AWDProjectileWeapon& Thrown, const FAbilitySituation& Situation, TOptional<FVector>& OutSpot) const;
	/** 가로막는 것 위로 포물선을 그려 Weapon의 투사체가 Spot에 떨어지게 하는 바라볼 지점. 닿지 않으면 false. */
	bool GetThrowAim(const AWDProjectileWeapon& Weapon, const FVector& Spot, FVector& OutAimPoint) const;
	void UpdateMovement();

	/** 경계 출처를 바라보고 가서 확인한다. 처리할 경계가 없으면 false. */
	bool UpdateInvestigation();
	/**
	 * 폭탄을 쫓는다. 소지자는 설치 지점으로, 공격은 떨어진 폭탄으로, 수비는 설치된 폭탄을 해체하러 간다.
	 * 폭탄이 이 봇에게 할 일을 주지 않으면 false.
	 */
	bool UpdateBombObjective();

	/**
	 * 폭탄이 할 일을 주지 않을 때 있어야 할 곳. 클래스 설명 참고. 거기서 얼마나 벗어나도 되는지와,
	 * 그곳을 지킬 때 적이 오는 방향. 폭탄 지점이 없는 레벨이면 false.
	 */
	bool GetPost(FVector& OutLocation, float& OutRadius, TOptional<FVector>& OutThreatFrom) const;
	/** Tag가 붙은 PlayerStart들. */
	TArray<const APlayerStart*> GetStarts(FName Tag) const;
	/** Tag가 붙은 PlayerStart들의 중심. 없으면 false. */
	bool GetStartsCenter(FName Tag, FVector& OutCenter) const;
	/**
	 * Center에서 Radius 안의 내비메시 지점 몇 곳 중 ThreatFrom에 대한 엄폐가 가장 좋은 곳. 그쪽으로 가슴
	 * 높이의 물체가 가까이 있고 그 위로 시야가 트인 곳. 내비메시가 없으면 false.
	 */
	bool PickCoverSpot(const FVector& Center, float Radius, const FVector& ThreatFrom, FVector& OutSpot) const;
	/** 이번 라운드 공격이 점령할 지점. 폭탄 소지자의 지점, 아니면 폭탄에 가장 가까운 지점. */
	AWDBombSite* GetAttackSite() const;
	bool HasAlert() const;
	/** 볼 수 없는 적이 피해를 준 방향이나 소음이 난 곳을 기억한다. */
	void Alert(const FVector& Location, bool bFromDamage);

	bool IsEnemy(const AWDCharacter* Other) const;
	/** 자극을 일으킨 병사. 캐릭터 자신이나 투사체를 던진 사람. */
	static AWDCharacter* GetSoldierBehind(AActor* Actor);
	/** 지금 조준 원뿔의 반각. 목표를 오래 볼수록 좁아진다. */
	float GetAimErrorAngle() const;
	/**
	 * MoveNear처럼 Goal을 향해 출발한다. 이미 가는 중(목표가 Goal의 Radius + Slack 안)이거나 실패한 경로 뒤
	 * 쉬는 시간을 기다리는 중이면 하지 않는다.
	 */
	void HeadFor(const FVector& Goal, float Radius, float Slack, const TOptional<FVector>& ThreatFrom = TOptional<FVector>());
	void HaltMovement();
	/** Location에서 Radius 안의 무작위 지점으로 간다. ThreatFrom이 있으면 그에 대해 엄폐가 되는 지점. */
	void MoveNear(const FVector& Location, float Radius, const TOptional<FVector>& ThreatFrom = TOptional<FVector>());
	void SetTriggerHeld(bool bHeld);

	UFUNCTION()
	void HandleTargetPerceptionUpdated(AActor* Actor, FAIStimulus Stimulus);

	void HandleCharacterDied(AWDCharacter* DeadCharacter);
	void HandlePhaseChanged(AWDGameState* GameState);

	/** 시야가 현재 보고하는 캐릭터. */
	TArray<TWeakObjectPtr<AWDCharacter>> SeenCharacters;

	TWeakObjectPtr<AWDCharacter> Target;
	double TargetTime = 0.0;
	FVector AimErrorDirection = FVector::ZeroVector;

	FVector AlertLocation = FVector::ZeroVector;
	double AlertTime = -UE_BIG_NUMBER;
	bool bAlertFromDamage = false;
	/** 마지막으로 향한 경계 위치. 실패한 경로를 판단마다 다시 시도하지 않게 한다. */
	TOptional<FVector> InvestigateGoal;

	bool bTriggerHeld = false;
	double BurstEndTime = 0.0;
	double NextBurstTime = 0.0;

	/** 사용하려고 꺼낸 능력 슬롯. 사용할 때까지. */
	TOptional<EWDWeaponSlot> PendingAbility;
	double PendingAbilityTime = 0.0;
	/** 대기 중인 능력을 던질 곳과 그러기 위해 바라보는 점. UpdateControlRotation이 따른다. */
	TOptional<FVector> PendingAbilitySpot;
	TOptional<FVector> ThrowAimPoint;
	/** 던진 섬광. 터질 때까지 시선을 돌린다. */
	FVector FlashSpot = FVector::ZeroVector;
	double LookAwayEndTime = -1.0;
	/** 충전이 남은 능력을 쓴 뒤 총으로 돌아가는 시각. 음수면 돌아갈 예정 없음. */
	double ReturnToArmsTime = -1.0;
	double NextAbilityTime = 0.0;

	bool bMoving = false;
	FVector MoveGoal = FVector::ZeroVector;
	double NextWanderTime = 0.0;

	/** 이번 라운드 소지자가 향하는 지점. 라운드마다 한 번 고른다. */
	TWeakObjectPtr<AWDBombSite> ObjectiveSite;

	TWeakObjectPtr<AWDCharacter> OwnedCharacter;

	FTimerHandle ThinkTimer;
	FDelegateHandle DiedHandle;
	FDelegateHandle PhaseChangedHandle;
};

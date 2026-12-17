// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "Perception/AIPerceptionTypes.h"
#include "Game/WDPractice.h"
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
class UWDBotSquad;
class UAISenseConfig_Damage;
class UAISenseConfig_Hearing;
class UAISenseConfig_Sight;
struct FWDBotOrder;
struct FWDBotSkillLevel;

/** 분대가 구매 시간에 봇에게 주는 한도(UWDBotSquad::BuyForRound). */
struct FWDBuyBudget
{
	/** 이만큼은 남긴다(에코). */
	int32 KeepMoney = 0;
	/** 이보다 비싼 주무기는 사지 않는다. */
	int32 MaxPrimaryPrice = MAX_int32;
	/** 살 수 있으면 이 주무기를 산다(풀바이의 기본 소총). 아니면 상한 아래 가장 비싼 것. */
	TSubclassOf<AWDWeapon> PreferredPrimary;
};

/**
 * 병사로 뛰는 서버 측 팀원. 플레이어처럼 PlayerState와 팀이 있으며 게임 모드가 같은 방식으로
 * 스폰, 점수 계산, 리스폰한다.
 *
 * 살아 있는 캐릭터가 있고 매치가 진행 중이면 ThinkInterval 타이머로 판단하고, 아니면 멈춘다.
 * - 목표: 보이는 적 중 거리, 시선을 돌릴 각도, 설치 · 해체 중인지, 나를 겨누는지로 고른다(GetTargetCost).
 *   시야는 모든 폰을 보고하므로 팀 확인은 여기서 살아 있는 PlayerState 팀으로 한다. 폰의 팀은 스폰 뒤에 정해지기 때문이다.
 *   놓친 목표는 사라진 곳을 LostTargetHoldTime 동안 겨누고 기다린 뒤 경계로 확인하러 간다.
 * - 조준: 시선은 MaxTurnRate까지의 속도로 돌아가고(UpdateControlRotation), 목표를 ReactionTime만큼 본 뒤 조준이
 *   목표에 닿아야 쏜다. 교전마다 HeadAimChance로 머리나 몸통을 노린다. 조준은 원뿔 안에서 흔들리며, 같은 목표를
 *   오래 볼수록 원뿔이 AimErrorAngle에서 SettledAimErrorAngle로 좁아진다. 자동 무기는 점사(먼 거리는 짧게), 단발은
 *   퍼짐이 가라앉을 때마다 쏜다. 목표가 없으면 재장전하고 든 무기가 비면 무기를 바꾼다.
 * - 교전 이동(UpdateCombatMovement): 멈춰 쏘기와 옆으로 비키기를 번갈아 하고, 먼 거리 연사는 앉아서 한다. 체력이
 *   RetreatHealth 아래거나 탄창이 비면 적의 시야가 막힌 곳으로 물러난다.
 * - 능력: 때때로 요원의 능력 중 상황에 맞는 것(WantsToUse)을 꺼내 손에 들면 한 번 쓰고 총으로 돌아간다.
 *   다친 때 치유, 들은 적이나 차지할 지점 근처 탐지, 목표에 방어막, 수류탄, 포격, 충전되면 궁극기.
 *   목표가 없으면 들은 적이나 점령할 지점에 섬광을 던지고 터질 때까지 시선을 돌린다. 점령할 지점의 먼 쪽이나
 *   해체하러 가는 설치된 폭탄에 연막을 치고, 그 지점이나 폭탄으로 돌진한다.
 * - 경계: 보이지 않는 적에게 맞거나 총성, 폭발을 들으면 AlertMemory 동안 그쪽으로 몸을 돌려 시야가
 *   적을 잡게 한다. 피격은 그쪽으로 가게 하고, 소음은 InvestigateDistance 안일 때 그렇게 한다. 가까워지면
 *   걸어서 발소리를 줄이고, 다쳤거나 재장전 중이면 가지 않고 그쪽을 겨눈 채 기다린다.
 * - 이동: 목표가 있으면 교전 이동. 없으면 폭탄 목표(UpdateBombObjective)를 수행하거나 위 경계를 따르거나
 *   위치(GetPost)를 지킨다. 수비는 폭탄 지점에 흩어져 자기 지점을 지키고, 공격은 라운드의 지점을 향해 Entry와
 *   Recon 요원이 먼저 가고 나머지는 폭탄 소지자와 함께하며 설치된 뒤에는 폭탄을 지킨다. WanderPause마다 위치 안의
 *   다른 지점으로 옮기고, 지점을 지키거나 설치된 폭탄을 지킬 때는 적이 오는 방향에서 엄폐가 되는 지점을 고른다(PickCoverSpot).
 * - 분대(UWDBotSquad): 폭탄이 떨어지거나 설치되면 팀 분대가 역할을 준다. 줍는 봇 하나만 폭탄에 정확히 올라서고(가까우면
 *   교전 중에도) 나머지는 그 주변을 엄호한다. 설치 뒤 공격은 분대가 고른 자리에 멈춰 맡은 입구를 겨누고, 수비는 하나가
 *   해체하고 나머지가 엄호한다. 설치 전 수비는 지점에 찍어 둔 자리(AWDTacticalSpot)를 받으면 거기서 화살표 쪽을 겨눈다.
 *   역할이 있으면 위 기본 판단보다 먼저 따른다. 본 적 · 누군지 아는 소리는 분대에 알리고(ReportEnemy), 팀원이 본 적은
 *   경계처럼 받는다(ReceiveCallout).
 * - 끼임: 이동 중 StuckTime 동안 제자리면 근처로 빠져나온다(CheckStuck).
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

	/**
	 * 구매 시간: Budget.KeepMoney를 남기고, 주무기가 없으면 상한 아래 살 수 있는 가장 비싼 주무기, 그다음 가장 좋은 방어구,
	 * 남은 돈으로 능력을 슬롯마다 돌아가며 산다.
	 */
	void BuyLoadout(const FWDBuyBudget& Budget);

	/** 난이도 수치를 반응 · 조준 · 능력 간격에 넣는다. 게임 모드가 봇을 만들 때와 난이도를 바꿀 때 부른다. */
	void ApplySkill(const FWDBotSkillLevel& Level);

	/** 팀원(사람 포함) 중 몇 번째인지. 수비가 지점을 나누는 순서. */
	int32 GetTeamOrder() const;

	/** 팀원이 Location에서 적을 봤다(UWDBotSquad). 교전 중이 아니면 그쪽을 경계한다. 자리를 지키는 봇은 자리를 떠나지 않는다. */
	void ReceiveCallout(const FVector& Location);

	/** 폭탄을 들면 설치하러 갈 지점. 분대가 수비가 몰린 것을 보고 바꿀 수 있다. */
	bool HasTarget() const;

	AWDBombSite* GetObjectiveSite() const;
	void SetObjectiveSite(AWDBombSite* Site);

	/** 연습장 표적으로 만든다: Drill대로만 움직이고 쏘거나 능력을 쓰지 않는다. Anchor는 서는 자리와 바라볼 방향(다시 설 때도). */
	void SetPracticeDrill(EWDPracticeDrill Drill, const FTransform& Anchor);
	EWDPracticeDrill GetPracticeDrill() const { return PracticeDrill; }
	const FTransform& GetPracticeAnchor() const { return PracticeAnchor; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void OnPossess(APawn* InPawn) override;
	virtual void OnUnPossess() override;

	/** 봇이 목표를 고르고 방아쇠를 당기고 경로를 다시 잡는 주기. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot")
	float ThinkInterval = 0.25f;

	/** 목표가 있는 동안의 판단 주기. 비키기와 멈추기를 이 단위로 정한다. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot", meta = (ClampMin = "0.02", Units = "s"))
	float CombatThinkInterval = 0.1f;

	/** 새 목표를 쏘기 전에 보는 시간. 목표마다 ±ReactionJitter 비율만큼 달라진다. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Combat")
	float ReactionTime = 0.3f;

	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Combat", meta = (ClampMin = "0", ClampMax = "1"))
	float ReactionJitter = 0.3f;

	/** 시선이 도는 최고 속도. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Aim", meta = (ClampMin = "1", Units = "deg/s"))
	float MaxTurnRate = 540.f;

	/** 남은 각도에 곱해 도는 속도를 낸다. 클수록 빨리 붙는다. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Aim", meta = (ClampMin = "0.1"))
	float AimGain = 10.f;

	/** 남은 각도가 작아도 이 속도로는 돈다. 끝에 붙는 데 너무 오래 걸리지 않게. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Aim", meta = (ClampMin = "0", Units = "deg/s"))
	float MinTurnRate = 15.f;

	/** 조준점에서 이 거리(목표의 반폭) 안을 겨눠야 쏜다. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Aim", meta = (ClampMin = "1", Units = "cm"))
	float OnTargetRadius = 25.f;

	/** 교전마다 몸통 대신 머리를 노릴 확률. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Aim", meta = (ClampMin = "0", ClampMax = "1"))
	float HeadAimChance = 0.35f;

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

	/** 경계 출처에 이만큼 가까워지면 걷는다. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Senses", meta = (ClampMin = "0", Units = "cm"))
	float CautiousDistance = 2500.f;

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

	/** 이보다 먼 목표에는 점사를 짧게 하고 앉아서 쏠 수 있다. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Combat", meta = (ClampMin = "0", Units = "cm"))
	float LongRangeDistance = 1500.f;

	/** 먼 목표에 연사할 때 앉을 확률(멈춰 쏘기마다). */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Combat", meta = (ClampMin = "0", ClampMax = "1"))
	float CrouchChance = 0.5f;

	/** 멈춰 쏘는 시간과 그 사이 옆으로 비키는 시간(최소, 최대). */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Combat", meta = (Units = "s"))
	FVector2D ShootTime = FVector2D(0.6f, 1.4f);

	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Combat", meta = (Units = "s"))
	FVector2D StrafeTime = FVector2D(0.25f, 0.5f);

	/** 한 번 비킬 때 옆으로 가는 거리(최소, 최대). */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Combat", meta = (Units = "cm"))
	FVector2D StrafeDistance = FVector2D(150.f, 300.f);

	/** 이 체력 비율 아래로 맞으면 교전마다 한 번 물러난다. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Combat", meta = (ClampMin = "0", ClampMax = "1"))
	float RetreatHealth = 0.35f;

	/** 물러날 곳을 찾는 반경과 물러나는 데 쓰는 최대 시간. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Combat", meta = (ClampMin = "0", Units = "cm"))
	float RetreatRadius = 1000.f;

	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Combat", meta = (ClampMin = "0", Units = "s"))
	float RetreatTime = 2.5f;

	/** 놓친 목표가 사라진 곳을 겨누고 기다리는 시간. 그 뒤 확인하러 간다. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Combat", meta = (ClampMin = "0", Units = "s"))
	float LostTargetHoldTime = 1.5f;

	/** 연막 속에서 난 적의 소리 · 맞은 쪽에 대고 쏠 확률. 경계마다 한 번 정한다. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Combat", meta = (ClampMin = "0", ClampMax = "1"))
	float SmokeSuppressChance = 0.7f;

	/** 연막에 대고 쏘는 시간(경계마다, 반응 시간 뒤부터), 최대 거리, 조준점을 소리 난 곳에서 흩는 반경. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Combat", meta = (ClampMin = "0", Units = "s"))
	float SmokeSuppressTime = 1.5f;

	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Combat", meta = (ClampMin = "0", Units = "cm"))
	float SmokeSuppressRange = 3000.f;

	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Combat", meta = (ClampMin = "0", Units = "cm"))
	float SmokeSuppressSpread = 120.f;

	/** 연막 속 경계를 확인하러 갈 때 들어가지 않고 연막 가장자리에서 이만큼 떨어져 멈춘다. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Senses", meta = (ClampMin = "0", Units = "cm"))
	float SmokeEdgeStandOff = 250.f;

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

	/** 떨어진 폭탄을 줍는 봇은 폭탄이 이 거리 안이면 교전 중에도 쏘면서 주우러 간다. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Movement", meta = (ClampMin = "0", Units = "cm"))
	float RetrieveUnderFireDistance = 1000.f;

	/** 이동 중 StuckTime 동안 StuckDistance도 못 움직이면 끼었다고 보고 근처로 빠져나온다. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Movement", meta = (ClampMin = "0.5", Units = "s"))
	float StuckTime = 3.f;

	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Movement", meta = (ClampMin = "0", Units = "cm"))
	float StuckDistance = 50.f;

	/** 빠져나올 때 가는 거리(최소, 최대)와 그동안 다른 이동을 하지 않는 시간. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Movement", meta = (Units = "cm"))
	FVector2D UnstickDistance = FVector2D(300.f, 500.f);

	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Movement", meta = (ClampMin = "0", Units = "s"))
	float UnstickTime = 1.5f;

	/** 다른 병사 없이 끼였으면 가려던 쪽 앞을 이 반지름으로 이 시간 동안 내비메시에서 뺀다(AWDNavBlocker). */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Movement", meta = (ClampMin = "10", Units = "cm"))
	float StuckBlockerRadius = 40.f;

	UPROPERTY(Config, EditDefaultsOnly, Category = "Bot|Movement", meta = (ClampMin = "0", Units = "s"))
	float StuckBlockerTime = 600.f;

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
	/** 연습장 표적의 Think. */
	void ThinkDrill();
	void StopActing();

	EWDPracticeDrill PracticeDrill = EWDPracticeDrill::None;
	FTransform PracticeAnchor;
	/** 다음 Strafe 이동이 오른쪽인지. 도착할 때마다 바꾼다. */
	bool bDrillRight = false;

	/** 움직이는 표적이 놓인 자리에서 좌우로 가는 거리. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Practice", meta = (ClampMin = "0", Units = "cm"))
	float DrillStrafeDistance = 250.f;
	/** 판단 타이머 주기를 바꾼다. 같으면 그대로 둔다. */
	void SetThinkInterval(float Interval);

	void UpdateTarget();
	/** 낮을수록 먼저 노릴 적. 대략 m 단위. */
	float GetTargetCost(const AWDCharacter& Enemy, const AWDBomb* Bomb) const;
	/** 목표를 놓쳤다: 사라진 곳을 겨누고 기다렸다가 확인하러 간다. */
	void LoseTarget(const AWDCharacter& Lost);
	void UpdateWeapon();
	/** 시선이 조준점의 OnTargetRadius 안에 들어왔다. */
	bool IsAimOnTarget() const;
	/** Current에서 Desired로 이번 프레임에 돌 만큼 돈 시선. */
	FRotator TurnToward(const FRotator& Current, const FRotator& Desired, float DeltaTime) const;
	/** 목표가 있는 동안의 이동: 물러나기, 멈춰 쏘기, 옆으로 비키기. */
	void UpdateCombatMovement();
	/** 지금 물러나야 하는지: 다쳤거나(교전마다 한 번) 탄창이 비었다. */
	bool ShouldRetreat() const;
	/** 목표의 반대쪽 옆으로 비킨다. 갈 곳이 없으면 false. */
	bool StartStrafe();
	void SetCrouching(bool bCrouch);
	void SetSlowWalking(bool bSlow);
	static float GetHealthFraction(const AWDCharacter& Character);
	/** 재장전 이펙트가 아직 재생 중이다. */
	bool IsReloading() const;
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
	/** 능력 Weapon이 지금 쓸모가 있는지와, 지점에 쓰는 능력이면 그 지점, 조준해 고르는 장치면 그 대상. */
	bool WantsToUse(const AWDWeapon& Weapon, const FAbilitySituation& Situation, TOptional<FVector>& OutSpot, const AWDCharacter*& OutAimTarget) const;
	bool WantsToUseDevice(const AWDDeviceWeapon& Device, const FAbilitySituation& Situation, TOptional<FVector>& OutSpot, const AWDCharacter*& OutAimTarget) const;
	/** Range 안에서 눈으로 보이는 팀원 하나. bDead면 되살릴 시체, 아니면 HurtFraction 아래에서 체력 비율이 가장 낮은 것. */
	const AWDCharacter* FindTeammateFor(float Range, bool bDead) const;
	bool WantsToThrow(const AWDProjectileWeapon& Thrown, const FAbilitySituation& Situation, TOptional<FVector>& OutSpot) const;
	/** 연막을 깔 곳: 수비가 지켜보는 지점의 먼 쪽, 또는 해체할 폭탄 위. 던지기와 지도 지정 연막이 같이 쓴다. */
	TOptional<FVector> GetSmokeSpot(const FAbilitySituation& Situation) const;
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
	/** RetreatRadius 안에서 ThreatEye의 시야가 막힌 가장 가까운 내비메시 지점. 없으면 false. */
	bool FindHidingSpot(const FVector& ThreatEye, FVector& OutSpot) const;
	/** ThreatEye에서 내 눈까지 벽이 없으면(연막은 안 막음) 숨을 곳으로 물러난다. 출발했으면 true. */
	bool HideFromUnseen(const FVector& ThreatEye);
	/** 연막에 대고 쏘는 중: 목표가 없고, 연막이 시야를 막고, 벽은 없고, SuppressStartTime ~ SuppressEndTime 사이. */
	bool IsSuppressing() const;
	/** 이번 라운드 공격이 점령할 지점. 폭탄 소지자의 지점, 아니면 폭탄에 가장 가까운 지점. */
	AWDBombSite* GetAttackSite() const;
	bool HasAlert() const;
	/** 볼 수 없는 적이 피해를 준 방향이나 소음이 난 곳을 기억한다. */
	void Alert(const FVector& Location, bool bFromDamage, bool bShared = false);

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
	/**
	 * Location에서 Radius 안의 무작위 지점으로 간다. ThreatFrom이 있으면 그에 대해 엄폐가 되는 지점.
	 * 무작위 지점이 없으면(내비메시 가장자리 등) Location에 가장 가까운 내비 지점으로 간다.
	 */
	void MoveNear(const FVector& Location, float Radius, const TOptional<FVector>& ThreatFrom = TOptional<FVector>());
	/** 분대가 준 역할(UWDBotSquad). 없으면 null. */
	const FWDBotOrder* GetOrder() const;
	UWDBotSquad* GetSquad() const;
	/** 정확히 Spot으로 가서 멈춰 있는다(배회하지 않음). 줍기 · 설치 뒤 자리 지키기. bDirect면 경로 찾기 없이 곧장. */
	void MoveExactly(const FVector& Spot, float Acceptance, bool bDirect = false);
	/** 아직 내비메시가 없는 먼 Location 쪽으로 내비메시가 있는 곳까지 간다. 못 가면 false. */
	bool StepToward(const FVector& Location, float Radius);
	/** 떨어진 폭탄에 정확히 올라선다. 줍는 반경이 작아 보통 이동의 도착 판정으로는 못 줍는다. */
	void FetchBomb(const AWDBomb& Bomb);
	/** 이동하는데 위치가 그대로면 근처로 빠져나온다. 판단마다 부른다. */
	void CheckStuck();
	void SetTriggerHeld(bool bHeld);

	UFUNCTION()
	void HandleTargetPerceptionUpdated(AActor* Actor, FAIStimulus Stimulus);

	void HandleCharacterDied(AWDCharacter* DeadCharacter);
	void HandlePhaseChanged(AWDGameState* GameState);

	/** 시야가 현재 보고하는 캐릭터. */
	TArray<TWeakObjectPtr<AWDCharacter>> SeenCharacters;

	TWeakObjectPtr<AWDCharacter> Target;
	double TargetTime = 0.0;
	/** 이번 목표에 대한 반응 시간(ReactionTime에 흔들림을 준 값). */
	float TargetReaction = 0.f;
	bool bAimHead = false;
	/** 이번 교전에서 이미 다쳐서 물러났다. 목표가 바뀌면 다시 할 수 있다. */
	bool bRetreatedThisFight = false;
	/** 멈춰 쏘기마다 바뀌는 흔들림 방향. 판단마다 바꾸면 시선이 떨린다. */
	FVector AimErrorDirection = FVector::ZeroVector;

	/** 교전 이동: 지금 비키는 중인지, 이 단계가 끝나는 시각, 다음에 비킬 쪽(+1 · -1). */
	bool bStrafing = false;
	double CombatStepEndTime = 0.0;
	float StrafeSign = 1.f;
	double RetreatEndTime = -1.0;
	/** 놓친 목표가 사라진 곳을 겨누고 기다리는 끝 시각. */
	double HoldAngleEndTime = -1.0;
	bool bCrouching = false;
	bool bSlowWalking = false;
	float CurrentThinkInterval = 0.f;

	FVector AlertLocation = FVector::ZeroVector;
	double AlertTime = -UE_BIG_NUMBER;
	bool bAlertFromDamage = false;
	/** 팀원이 알려 준 경계. 자리를 지키는 봇은 몸만 돌린다. */
	bool bAlertShared = false;
	/** 마지막으로 향한 경계 위치. 실패한 경로를 판단마다 다시 시도하지 않게 한다. */
	TOptional<FVector> InvestigateGoal;
	/** 연막에 대고 쏘기(Alert에서 정함). 점은 소리 난 곳에서 흩은 사람 높이. */
	double SuppressStartTime = -1.0;
	double SuppressEndTime = -1.0;
	FVector SuppressPoint = FVector::ZeroVector;

	bool bTriggerHeld = false;
	double BurstEndTime = 0.0;
	double NextBurstTime = 0.0;

	/** 사용하려고 꺼낸 능력 슬롯. 사용할 때까지. */
	TOptional<EWDWeaponSlot> PendingAbility;
	double PendingAbilityTime = 0.0;
	/** 대기 중인 능력을 던질 곳과 그러기 위해 바라보는 점. UpdateControlRotation이 따른다. */
	TOptional<FVector> PendingAbilitySpot;
	TOptional<FVector> ThrowAimPoint;
	/** 대기 중인 장치로 겨눌 팀원(시체). 장치가 이 대상을 고를 때 쓴다. */
	TWeakObjectPtr<const AWDCharacter> PendingAimTarget;
	/** 던진 섬광. 터질 때까지 시선을 돌린다. */
	FVector FlashSpot = FVector::ZeroVector;
	double LookAwayEndTime = -1.0;
	/** 충전이 남은 능력을 쓴 뒤 총으로 돌아가는 시각. 음수면 돌아갈 예정 없음. */
	double ReturnToArmsTime = -1.0;
	double NextAbilityTime = 0.0;

	bool bMoving = false;
	FVector MoveGoal = FVector::ZeroVector;
	double NextWanderTime = 0.0;
	/** 목표가 내비메시 밖이라 중간 지점으로 가는 중. MoveGoal은 최종 목표. */
	bool bMovingInSteps = false;
	/** MoveExactly가 실패한 뒤 다시 시도하는 시각. 실패한 경로를 판단마다 다시 찾지 않게. */
	double NextExactMoveTime = 0.0;

	/** 끼임 감시: 마지막으로 움직였다고 본 위치와 시각, 빠져나오는 중이면 그 끝 시각. */
	FVector StuckCheckLocation = FVector::ZeroVector;
	double StuckCheckTime = 0.0;
	double UnstickEndTime = -1.0;
	/** MoveExactly 자리 앞에서 막혀 도착으로 친 자리. 그 자리는 가까이만 있으면 다시 가지 않는다. */
	TOptional<FVector> ExactSettledSpot;

	/** 이번 라운드 소지자가 향하는 지점. 라운드마다 한 번 고른다. */
	TWeakObjectPtr<AWDBombSite> ObjectiveSite;

	TWeakObjectPtr<AWDCharacter> OwnedCharacter;

	FTimerHandle ThinkTimer;
	FDelegateHandle DiedHandle;
	FDelegateHandle PhaseChangedHandle;
};

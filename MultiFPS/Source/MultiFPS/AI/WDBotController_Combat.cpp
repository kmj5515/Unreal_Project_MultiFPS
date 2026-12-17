// Copyright Epic Games, Inc. All Rights Reserved.

#include "AI/WDBotController.h"
#include "AI/WDBotSquad.h"
#include "AbilitySystem/WDAttributeSet.h"
#include "Character/WDCharacter.h"
#include "Character/WDCharacterMovementComponent.h"
#include "WDPingSubsystem.h"
#include "Engine/World.h"
#include "Game/WDBomb.h"
#include "Game/WDGameState.h"
#include "HAL/IConsoleManager.h"
#include "MultiFPS.h"
#include "Navigation/PathFollowingComponent.h"
#include "NavigationSystem.h"
#include "Player/WDPlayerState.h"
#include "Weapon/WDEquipmentComponent.h"
#include "Weapon/WDSmokeSubsystem.h"
#include "Weapon/WDWeapon.h"

namespace WDBotCombat
{
	// 봇 근처 테스트용. 이동과 청각은 그대로지만 목표를 고르지 않아 쏘지 않는다
	static TAutoConsoleVariable<bool> CVarPassive(TEXT("WD.BotsPassive"), false,
		TEXT("Bots pick no targets, so they never shoot. Server."), ECVF_Cheat);

	// 시야가 좁아진 봇이 목표로 고르는 거리(cm)
	constexpr float NearsightedRange = 800.f;

	// 목표 비용(m 단위): 시선을 1도 더 돌리는 값, 지금 목표를 계속 노리는 값, 설치 · 해체 중인 적, 나를 겨누는 적
	constexpr float TurnCostPerDegree = 0.1f;
	constexpr float KeepTargetBonus = 10.f;
	constexpr float BombActionBonus = 30.f;
	constexpr float AimingAtMeBonus = 8.f;
	// 나를 겨눈다고 보는 시선 각도의 코사인(약 15도)
	constexpr float AimingAtMeCos = 0.966f;

	// 이보다 먼 적은 조준기로 노린다(cm). 가까우면 사람처럼 허리 사격. 서버 산포는 1인칭 조준 정도를 보므로 봇 명중률은 그대로고
	// 3인칭 조준 자세 · 하이라이트 1인칭 확대에 보인다
	constexpr float AimDownSightsDistance = 1000.f;

	// 먼 거리 점사는 이 비율로 짧게
	constexpr float LongRangeBurstScale = 0.4f;
	// 단발 무기는 연사 퍼짐이 최대의 이 비율 아래로 가라앉으면 쏜다
	constexpr float SemiAutoBloomLimit = 0.35f;

	// 이보다 가까운 적에게서는 물러나지 않는다. 등을 보이면 더 위험하다
	constexpr float MinRetreatDistance = 600.f;
	constexpr int32 HidingSamples = 10;
	constexpr float HidingEyeHeight = 150.f;
	// 비킬 곳을 내비메시에 맞출 때 허용하는 거리
	const FVector StrafeProjectExtent(100.f, 100.f, 200.f);
}

FVector AWDBotController::GetFocalPointOnActor(const AActor* Actor) const
{
	const APawn* BotPawn = GetPawn();
	if (!Actor || Actor != Target.Get() || !BotPawn)
	{
		return Super::GetFocalPointOnActor(Actor) + FVector(0.f, 0.f, AimHeight);
	}

	// 눈 위치는 앉으면 같이 내려간다
	FVector Point = bAimHead ? Target->GetPawnViewLocation() : Super::GetFocalPointOnActor(Actor) + FVector(0.f, 0.f, AimHeight);
	// 거리에 따라 빗나감이 커지므로 퍼짐을 각도로 둔다
	const float Distance = FVector::Dist(BotPawn->GetPawnViewLocation(), Point);
	Point += AimErrorDirection * Distance * FMath::Tan(FMath::DegreesToRadians(GetAimErrorAngle()));
	return Point;
}

void AWDBotController::UpdateControlRotation(float DeltaTime, bool bUpdatePawn)
{
	APawn* const BotPawn = GetPawn();
	if (!BotPawn)
	{
		return;
	}

	const FRotator Current = GetControlRotation();
	FRotator NewRotation = Current;
	const FVector FocalPoint = GetFocalPoint();
	if (ThrowAimPoint.IsSet())
	{
		// 던질 때는 포물선 계산이 끝난 방향으로 바로 맞춘다
		NewRotation = (ThrowAimPoint.GetValue() - BotPawn->GetPawnViewLocation()).Rotation();
	}
	else if (FAISystem::IsValidLocation(FocalPoint))
	{
		FRotator Desired = (FocalPoint - BotPawn->GetPawnViewLocation()).Rotation();
		// 길만 따라갈 때는 바닥의 경로점을 내려다보지 않는다
		if (!FAISystem::IsValidLocation(GetFocalPointForPriority(EAIFocusPriority::Gameplay)))
		{
			Desired.Pitch = 0.f;
		}
		NewRotation = TurnToward(Current, Desired, DeltaTime);
	}
	else if (bSetControlRotationFromPawnOrientation)
	{
		NewRotation = BotPawn->GetActorRotation();
	}

	SetControlRotation(NewRotation);
	if (bUpdatePawn && !BotPawn->GetActorRotation().Equals(NewRotation, 1e-3f))
	{
		BotPawn->FaceRotation(NewRotation, DeltaTime);
	}
}

FRotator AWDBotController::TurnToward(const FRotator& Current, const FRotator& Desired, float DeltaTime) const
{
	// 멀리 돌 때는 빠르게, 가까워질수록 느리게 붙는다
	const FRotator Delta = (Desired - Current).GetNormalized();
	const float Remaining = FMath::Sqrt(FMath::Square(Delta.Yaw) + FMath::Square(Delta.Pitch));
	const float Speed = FMath::Clamp(Remaining * AimGain, MinTurnRate, MaxTurnRate);
	const float Step = FMath::Min(Remaining, Speed * DeltaTime);
	if (Remaining <= KINDA_SMALL_NUMBER || Step >= Remaining)
	{
		return FRotator(Desired.Pitch, Desired.Yaw, 0.f);
	}
	const float Alpha = Step / Remaining;
	return FRotator(Current.Pitch + Delta.Pitch * Alpha, Current.Yaw + Delta.Yaw * Alpha, 0.f).GetNormalized();
}

bool AWDBotController::IsAimOnTarget() const
{
	const APawn* BotPawn = GetPawn();
	const FVector FocalPoint = GetFocalPoint();
	if (!BotPawn || !FAISystem::IsValidLocation(FocalPoint))
	{
		return false;
	}
	const FVector ToFocus = FocalPoint - BotPawn->GetPawnViewLocation();
	const float Distance = ToFocus.Size();
	if (Distance <= OnTargetRadius)
	{
		return true;
	}
	const float Tolerance = FMath::Atan2(OnTargetRadius, Distance);
	const float Off = FMath::Acos(FMath::Clamp(FVector::DotProduct(GetControlRotation().Vector(), ToFocus / Distance), -1.f, 1.f));
	return Off <= Tolerance;
}

float AWDBotController::GetAimErrorAngle() const
{
	const double OnTarget = GetWorld()->GetTimeSeconds() - TargetTime - TargetReaction;
	const float Settled = AimSettleTime > 0.f ? FMath::Clamp(static_cast<float>(OnTarget) / AimSettleTime, 0.f, 1.f) : 1.f;
	return FMath::Lerp(AimErrorAngle, SettledAimErrorAngle, Settled);
}

float AWDBotController::GetTargetCost(const AWDCharacter& Enemy, const AWDBomb* Bomb) const
{
	const FVector View = GetPawn()->GetPawnViewLocation();
	const FVector ToEnemy = Enemy.GetActorLocation() - View;
	const float Distance = ToEnemy.Size();
	const FVector Direction = Distance > 0.f ? ToEnemy / Distance : FVector::ForwardVector;
	const float TurnDegrees = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(GetControlRotation().Vector(), Direction), -1.f, 1.f)));

	float Cost = Distance / 100.f + TurnDegrees * WDBotCombat::TurnCostPerDegree;
	if (&Enemy == Target.Get())
	{
		Cost -= WDBotCombat::KeepTargetBonus;
	}
	if (Bomb && Bomb->GetActionCharacter() == &Enemy)
	{
		Cost -= WDBotCombat::BombActionBonus;
	}
	if (FVector::DotProduct(Enemy.GetBaseAimRotation().Vector(), -Direction) >= WDBotCombat::AimingAtMeCos)
	{
		Cost -= WDBotCombat::AimingAtMeBonus;
	}
	return Cost;
}

void AWDBotController::UpdateTarget()
{
	SeenCharacters.RemoveAll([](const TWeakObjectPtr<AWDCharacter>& Seen) { return !Seen.IsValid() || Seen->IsDead(); });

	const AWDGameState* WDGameState = GetWDGameState();
	const AWDBomb* Bomb = WDGameState ? WDGameState->GetBomb() : nullptr;
	AWDCharacter* Best = nullptr;
	float BestCost = TNumericLimits<float>::Max();
	// 섬광에 눈이 멀면 본 것은 기억하지만 다시 볼 수 있을 때까지 목표로 고르지 않는다. 수동 봇은 고르지 않는다
	const bool bPicksNone = GetBotCharacter()->IsBlinded() || WDBotCombat::CVarPassive.GetValueOnGameThread();
	// 시야가 좁아지면 가까운 적만 고른다
	const bool bNearsighted = GetBotCharacter()->IsNearsighted();
	for (const TWeakObjectPtr<AWDCharacter>& Seen : SeenCharacters)
	{
		AWDCharacter* Enemy = Seen.Get();
		if (bPicksNone || !IsEnemy(Enemy)
			|| (bNearsighted && FVector::DistSquared(Enemy->GetActorLocation(), GetBotCharacter()->GetActorLocation()) > FMath::Square(WDBotCombat::NearsightedRange)))
		{
			continue;
		}
		const float Cost = GetTargetCost(*Enemy, Bomb);
		if (Cost < BestCost)
		{
			Best = Enemy;
			BestCost = Cost;
		}
	}

	AWDCharacter* Previous = Target.Get();
	if (Best != Previous)
	{
		if (Previous && !Previous->IsDead() && !Best)
		{
			LoseTarget(*Previous);
		}
		const double Now = GetWorld()->GetTimeSeconds();
		Target = Best;
		TargetTime = Now;
		TargetReaction = ReactionTime * FMath::FRandRange(1.f - ReactionJitter, 1.f + ReactionJitter);
		bAimHead = FMath::FRand() < HeadAimChance;
		bRetreatedThisFight = false;
		AimErrorDirection = FMath::VRand();
		// 새 목표는 먼저 멈춰 서서 쏜다
		if (bStrafing && bMoving)
		{
			HaltMovement();
		}
		bStrafing = false;
		CombatStepEndTime = Now + TargetReaction + FMath::FRandRange(ShootTime.X, ShootTime.Y);
		// 새로 찾은 적을 알려 같은 팀 플레이어도 보게 한다
		UWDPingSubsystem* Pings = GetWorld()->GetSubsystem<UWDPingSubsystem>();
		if (Best && Pings)
		{
			Pings->PingEnemy(GetPlayerState<AWDPlayerState>(), Best);
		}
	}

	if (Best)
	{
		SetFocus(Best, EAIFocusPriority::Gameplay);
		// 찾던 것을 찾았다
		AlertTime = -UE_BIG_NUMBER;
		HoldAngleEndTime = -1.0;
	}
	else if (const AWDCharacter* Self = GetBotCharacter(); Self && Self->GetBombAction() != EWDBombAction::None)
	{
		// 설치 · 해체 중엔 손이 가는 폭탄을 내려다본다. 몸(손)이 폭탄 쪽을 향해야 동작이 맞는다
		SetFocalPoint(Self->GetBombActionTarget(), EAIFocusPriority::Gameplay);
	}
	else if (HasAlert())
	{
		// 사람이 서 있을 만한 높이를 겨눈다. 연막에 대고 쏠 때는 흩은 점
		SetFocalPoint(IsSuppressing() ? SuppressPoint : AlertLocation + FVector(0.f, 0.f, AimHeight), EAIFocusPriority::Gameplay);
	}
	else if (const FWDBotOrder* Order = !bMoving ? GetOrder() : nullptr; Order && Order->WatchFrom.IsSet())
	{
		// 분대가 맡긴 입구를 겨누고 기다린다. 걷는 동안은 가는 쪽을 본다. WatchFrom은 바닥 높이라 사람 가슴께로 올린다
		SetFocalPoint(Order->WatchFrom.GetValue() + FVector(0.f, 0.f, 120.f), EAIFocusPriority::Gameplay);
	}
	else
	{
		ClearFocus(EAIFocusPriority::Gameplay);
	}
}

void AWDBotController::LoseTarget(const AWDCharacter& Lost)
{
	Alert(Lost.GetActorLocation(), true);
	HoldAngleEndTime = GetWorld()->GetTimeSeconds() + LostTargetHoldTime;
	SetCrouching(false);
	if (bStrafing && bMoving)
	{
		HaltMovement();
	}
	bStrafing = false;
}

void AWDBotController::UpdateWeapon()
{
	AWDCharacter* BotCharacter = GetBotCharacter();
	AWDWeapon* Weapon = BotCharacter->GetEquipment()->GetCurrentWeapon();
	// 아래에서 조준할 때만 다시 켠다(무기 없음 · 능력 · 폭탄 · 탄 없음으로 일찍 빠져도 풀려 있게)
	BotCharacter->SetAiming(false);
	if (!Weapon)
	{
		SetTriggerHeld(false);
		return;
	}
	if (!Weapon->HasAnyAmmo())
	{
		SetTriggerHeld(false);
		BotCharacter->GetEquipment()->CycleWeapon(1);
		return;
	}
	// 능력은 UpdateAbilities에서만 쓴다
	if (WDWeaponSlots::IsAbility(Weapon->Slot))
	{
		SetTriggerHeld(false);
		return;
	}
	// 폭탄은 설치하는 동안만 든다
	if (Weapon->Slot == EWDWeaponSlot::Bomb)
	{
		SetTriggerHeld(false);
		if (BotCharacter->GetBombAction() != EWDBombAction::Plant)
		{
			BotCharacter->GetEquipment()->EquipPreviousWeapon();
		}
		return;
	}

	const double Now = GetWorld()->GetTimeSeconds();
	const AWDCharacter* TargetCharacter = Target.Get();
	const bool bSuppress = !TargetCharacter && IsSuppressing();
	const float Distance = TargetCharacter ? FVector::Dist(BotCharacter->GetActorLocation(), TargetCharacter->GetActorLocation())
		: bSuppress ? FVector::Dist(BotCharacter->GetActorLocation(), SuppressPoint) : 0.f;
	// 달리면서 쏘면 탄이 퍼지므로 거의 멈췄을 때만 쏜다
	const bool bSteady = BotCharacter->GetVelocity().Size2D() <= Weapon->AccurateMoveSpeed;
	const bool bAim = TargetCharacter && Weapon->bCanAim && Distance >= WDBotCombat::AimDownSightsDistance
		&& !bStrafing && Now >= RetreatEndTime && !IsReloading();
	BotCharacter->SetAiming(bAim);
	const bool bCanShoot = (TargetCharacter || bSuppress) && BotCharacter->CanUseWeapons() && (bSuppress || Now - TargetTime >= TargetReaction)
		&& Distance <= FMath::Min(MaxEngageDistance, Weapon->MaxRange) && !bStrafing && Now >= RetreatEndTime && bSteady && IsAimOnTarget();
	if (!bCanShoot)
	{
		SetTriggerHeld(false);
		// 탄창이 비면 바로, 아니면 전투 사이에 보충한다
		const bool bEmpty = Weapon->bUsesAmmo && Weapon->GetAmmo() == 0;
		if ((bEmpty || (!TargetCharacter && Weapon->bUsesAmmo && Weapon->GetAmmo() < Weapon->MagazineSize / 2)) && Weapon->CanReload() && !IsReloading())
		{
			BotCharacter->Reload();
		}
		return;
	}

	if (Weapon->FireMode == EWDFireMode::Automatic)
	{
		if (bTriggerHeld)
		{
			if (Now >= BurstEndTime)
			{
				SetTriggerHeld(false);
				NextBurstTime = Now + BurstPause * FMath::FRandRange(0.75f, 1.25f);
			}
		}
		else if (Now >= NextBurstTime)
		{
			SetTriggerHeld(true);
			if (bSuppress)
			{
				UE_LOGF(LogMultiFPS, Verbose, "%ls fires into smoke at %.0f m", *GetNameSafe(GetPlayerState<APlayerState>()), Distance / 100.f);
			}
			const float BurstScale = Distance > LongRangeDistance ? WDBotCombat::LongRangeBurstScale : 1.f;
			BurstEndTime = Now + BurstDuration * BurstScale * FMath::FRandRange(0.75f, 1.25f);
		}
	}
	else if (Weapon->GetSpreadBloom(Now) <= Weapon->MaxSpreadBloom * WDBotCombat::SemiAutoBloomLimit)
	{
		// 한 발씩. 퍼짐이 가라앉기를 기다리고, 나머지는 무기 자체의 연사 속도가 제한한다
		BotCharacter->StartFiring();
		BotCharacter->StopFiring();
		if (bSuppress)
		{
			UE_LOGF(LogMultiFPS, Verbose, "%ls fires into smoke at %.0f m", *GetNameSafe(GetPlayerState<APlayerState>()), Distance / 100.f);
		}
	}
}

bool AWDBotController::IsReloading() const
{
	const AWDCharacter* BotCharacter = GetBotCharacter();
	const AWDWeapon* Weapon = BotCharacter ? BotCharacter->GetEquipment()->GetCurrentWeapon() : nullptr;
	return Weapon && Weapon->GetLastReloadEffectTime() >= 0.0 && GetWorld()->GetTimeSeconds() - Weapon->GetLastReloadEffectTime() < Weapon->GetLastReloadDuration();
}

void AWDBotController::SetTriggerHeld(bool bHeld)
{
	if (bTriggerHeld == bHeld)
	{
		return;
	}
	bTriggerHeld = bHeld;

	if (AWDCharacter* BotCharacter = GetBotCharacter())
	{
		if (bHeld)
		{
			BotCharacter->StartFiring();
		}
		else
		{
			BotCharacter->StopFiring();
		}
	}
}

void AWDBotController::UpdateCombatMovement()
{
	AWDCharacter* BotCharacter = GetBotCharacter();
	const AWDCharacter* TargetCharacter = Target.Get();
	SetSlowWalking(false);
	if (!TargetCharacter || BotCharacter->IsHeldInPlace())
	{
		return;
	}

	const double Now = GetWorld()->GetTimeSeconds();
	if (Now < RetreatEndTime)
	{
		// 숨을 곳에 닿으면 끝낸다
		if (!bMoving)
		{
			RetreatEndTime = -1.0;
		}
		return;
	}
	if (ShouldRetreat())
	{
		FVector Spot;
		if (FindHidingSpot(TargetCharacter->GetPawnViewLocation(), Spot)
			&& MoveToLocation(Spot, 50.f, true, true, false, /*bCanStrafe*/ true) == EPathFollowingRequestResult::RequestSuccessful)
		{
			bMoving = true;
			MoveGoal = Spot;
			bStrafing = false;
			bRetreatedThisFight = true;
			RetreatEndTime = Now + RetreatTime;
			SetCrouching(false);
			return;
		}
		// 숨을 곳이 없으면 버틴다
		bRetreatedThisFight = true;
	}

	if (Now < CombatStepEndTime)
	{
		return;
	}
	if (!bStrafing && StartStrafe())
	{
		SetCrouching(false);
		bStrafing = true;
		CombatStepEndTime = Now + FMath::FRandRange(StrafeTime.X, StrafeTime.Y);
		return;
	}

	// 멈춰 서서 쏜다. 먼 적에게 연사할 때는 앉기도 한다
	if (bMoving)
	{
		HaltMovement();
	}
	bStrafing = false;
	CombatStepEndTime = Now + FMath::FRandRange(ShootTime.X, ShootTime.Y);
	AimErrorDirection = FMath::VRand();
	const AWDWeapon* Weapon = BotCharacter->GetEquipment()->GetCurrentWeapon();
	const bool bLongSpray = Weapon && Weapon->FireMode == EWDFireMode::Automatic
		&& FVector::Dist(BotCharacter->GetActorLocation(), TargetCharacter->GetActorLocation()) > LongRangeDistance;
	SetCrouching(bLongSpray && FMath::FRand() < CrouchChance);
}

bool AWDBotController::ShouldRetreat() const
{
	const AWDCharacter* BotCharacter = GetBotCharacter();
	const AWDCharacter* TargetCharacter = Target.Get();
	if (!TargetCharacter || FVector::Dist(BotCharacter->GetActorLocation(), TargetCharacter->GetActorLocation()) < WDBotCombat::MinRetreatDistance)
	{
		return false;
	}
	const AWDWeapon* Weapon = BotCharacter->GetEquipment()->GetCurrentWeapon();
	const bool bEmpty = Weapon && Weapon->bUsesAmmo && Weapon->GetAmmo() == 0 && Weapon->GetReserveAmmo() > 0;
	return bEmpty || (!bRetreatedThisFight && GetHealthFraction(*BotCharacter) < RetreatHealth);
}

bool AWDBotController::StartStrafe()
{
	const UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	const AWDCharacter* BotCharacter = GetBotCharacter();
	const AWDCharacter* TargetCharacter = Target.Get();
	if (!Navigation || !TargetCharacter)
	{
		return false;
	}

	// 대개 지난번 반대쪽으로 비켜 같은 자리를 읽히지 않게 한다
	if (FMath::FRand() < 0.7f)
	{
		StrafeSign = -StrafeSign;
	}
	const FVector Location = BotCharacter->GetActorLocation();
	const FVector ToTarget = (TargetCharacter->GetActorLocation() - Location).GetSafeNormal2D();
	const FVector Side(-ToTarget.Y, ToTarget.X, 0.f);
	const float Distance = FMath::FRandRange(StrafeDistance.X, StrafeDistance.Y);
	for (const float Sign : { StrafeSign, -StrafeSign })
	{
		FNavLocation Point;
		if (Navigation->ProjectPointToNavigation(Location + Side * Sign * Distance, Point, WDBotCombat::StrafeProjectExtent)
			&& MoveToLocation(Point.Location, 20.f, false, true, false, /*bCanStrafe*/ true) == EPathFollowingRequestResult::RequestSuccessful)
		{
			StrafeSign = Sign;
			bMoving = true;
			MoveGoal = Point.Location;
			return true;
		}
	}
	return false;
}

bool AWDBotController::FindHidingSpot(const FVector& ThreatEye, FVector& OutSpot) const
{
	const UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (!Navigation)
	{
		return false;
	}
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BotHide), false, GetPawn());
	Params.AddIgnoredActor(Target.Get());
	const FCollisionObjectQueryParams Geometry(FCollisionObjectQueryParams::InitType::AllStaticObjects);
	const FVector Location = GetBotCharacter()->GetActorLocation();

	// 가까울수록, 적에게서 멀수록 좋다
	float BestCost = TNumericLimits<float>::Max();
	for (int32 Sample = 0; Sample < WDBotCombat::HidingSamples; ++Sample)
	{
		FNavLocation Point;
		if (!Navigation->GetRandomPointInNavigableRadius(Location, RetreatRadius, Point))
		{
			continue;
		}
		FHitResult Hit;
		const FVector Eye = Point.Location + FVector(0.f, 0.f, WDBotCombat::HidingEyeHeight);
		if (!GetWorld()->LineTraceSingleByObjectType(Hit, ThreatEye, Eye, Geometry, Params))
		{
			continue;
		}
		const float Cost = FVector::Dist(Location, Point.Location) - 0.5f * FVector::Dist(ThreatEye, Point.Location);
		if (Cost < BestCost)
		{
			BestCost = Cost;
			OutSpot = Point.Location;
		}
	}
	return BestCost < TNumericLimits<float>::Max();
}

bool AWDBotController::HideFromUnseen(const FVector& ThreatEye)
{
	const UWorld* World = GetWorld();
	const FVector Eye = GetPawn()->GetPawnViewLocation();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BotHideUnseen), false, GetPawn());
	const FCollisionObjectQueryParams Geometry(FCollisionObjectQueryParams::InitType::AllStaticObjects);
	FHitResult Hit;
	// 벽 뒤면 이미 숨었다. 연막은 총알을 막지 않으므로 가려졌다고 보지 않는다
	if (World->LineTraceSingleByObjectType(Hit, ThreatEye, Eye, Geometry, Params))
	{
		return false;
	}
	FVector Spot;
	if (!FindHidingSpot(ThreatEye, Spot) || MoveToLocation(Spot, 50.f, true, true, false, /*bCanStrafe*/ true) != EPathFollowingRequestResult::RequestSuccessful)
	{
		return false;
	}
	bMoving = true;
	MoveGoal = Spot;
	RetreatEndTime = World->GetTimeSeconds() + RetreatTime;
	SetCrouching(false);
	UE_LOGF(LogMultiFPS, Verbose, "%ls hides from an unseen shooter", *GetNameSafe(GetPlayerState<APlayerState>()));
	return true;
}

bool AWDBotController::IsSuppressing() const
{
	const double Now = GetWorld()->GetTimeSeconds();
	const AWDCharacter* BotCharacter = GetBotCharacter();
	if (Target.IsValid() || Now < SuppressStartTime || Now >= SuppressEndTime || !BotCharacter
		|| BotCharacter->IsBlinded() || WDBotCombat::CVarPassive.GetValueOnGameThread())
	{
		return false;
	}
	const FVector Eye = BotCharacter->GetPawnViewLocation();
	if (FVector::DistSquared(Eye, SuppressPoint) > FMath::Square(SmokeSuppressRange))
	{
		return false;
	}
	// 연막이 가린 적만. 그냥 안 보이는 곳(벽 뒤)에 쏘면 탄만 버리고 위치를 알린다
	const UWDSmokeSubsystem* Smoke = GetWorld()->GetSubsystem<UWDSmokeSubsystem>();
	if (!Smoke || !Smoke->BlocksSight(Eye, SuppressPoint))
	{
		return false;
	}
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BotSuppress), false, BotCharacter);
	FHitResult Hit;
	return !GetWorld()->LineTraceSingleByObjectType(Hit, Eye, SuppressPoint, FCollisionObjectQueryParams(FCollisionObjectQueryParams::InitType::AllStaticObjects), Params);
}

void AWDBotController::SetCrouching(bool bCrouch)
{
	AWDCharacter* BotCharacter = GetBotCharacter();
	if (bCrouching == bCrouch || !BotCharacter)
	{
		return;
	}
	bCrouching = bCrouch;
	if (bCrouch)
	{
		BotCharacter->Crouch();
	}
	else
	{
		BotCharacter->UnCrouch();
	}
}

void AWDBotController::SetSlowWalking(bool bSlow)
{
	AWDCharacter* BotCharacter = GetBotCharacter();
	if (bSlowWalking == bSlow || !BotCharacter)
	{
		return;
	}
	bSlowWalking = bSlow;
	BotCharacter->GetWDMovement()->SetWantsToSlowWalk(bSlow);
}

float AWDBotController::GetHealthFraction(const AWDCharacter& Character)
{
	const AWDPlayerState* WDPlayerState = Character.GetWDPlayerState();
	const UWDAttributeSet* Attributes = WDPlayerState ? WDPlayerState->GetAttributeSet() : nullptr;
	return Attributes && Attributes->GetMaxHealth() > 0.f ? Attributes->GetHealth() / Attributes->GetMaxHealth() : 1.f;
}

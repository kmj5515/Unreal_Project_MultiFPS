// Copyright Epic Games, Inc. All Rights Reserved.

#include "Weapon/WDAgentDevices.h"
#include "AbilitySystem/WDAttributeSet.h"
#include "AbilitySystem/WDHealEffect.h"
#include "AbilitySystemComponent.h"
#include "Camera/CameraComponent.h"
#include "Character/WDCharacter.h"
#include "Character/WDCharacterMovementComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/WDGameMode.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Net/UnrealNetwork.h"
#include "Player/WDPlayerState.h"
#include "TimerManager.h"
#include "Weapon/WDLaunchPad.h"
#include "Weapon/WDProjectile.h"
#include "Weapon/WDRevealTrail.h"
#include "Weapon/WDShieldWall.h"
#include "Weapon/WDWeaponAbilities.h"
#include "MultiFPS.h"

namespace WDAgentDevices
{
	/** Self를 제외한 살아 있는 병사. bTeammates면 Self의 팀, 아니면 상대 팀이다. */
	template <typename FunctionType>
	void ForEachSoldier(UWorld& World, const AWDCharacter& Self, bool bTeammates, FunctionType&& Function)
	{
		const FGenericTeamId Team = Self.GetGenericTeamId();
		for (TActorIterator<AWDCharacter> It(&World); It; ++It)
		{
			AWDCharacter* Other = *It;
			if (Other != &Self && !Other->IsDead() && Other->GetGenericTeamId() != FGenericTeamId::NoTeam
				&& (Other->GetGenericTeamId() == Team) == bTeammates)
			{
				Function(*Other);
			}
		}
	}
}

AWDDashDevice::AWDDashDevice()
{
	Slot = EWDWeaponSlot::Signature;
	UseRecoveryTime = 0.2f;
	bUseAtOnce = true;
}

void AWDDashDevice::Use(AWDCharacter& User, bool bAuthority)
{
	// 가속 방향은 소유 클라이언트에서는 이동 입력, 서버에서는 해당 이동에서 가져온다
	FVector Direction = User.GetCharacterMovement()->GetCurrentAcceleration().GetSafeNormal2D();
	if (Direction.IsNearlyZero())
	{
		Direction = FRotator(0.f, User.GetControlRotation().Yaw, 0.f).Vector();
	}
	// 양쪽에서 모두 발사해 소유 클라이언트의 예측이 서버 이동과 맞는다
	User.LaunchCharacter(Direction * DashSpeed + FVector::UpVector * DashLift, true, true);

	if (bAuthority && TrailClass)
	{
		FActorSpawnParameters SpawnParams;
		SpawnParams.Owner = &User;
		SpawnParams.Instigator = &User;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (AWDRevealTrail* Trail = GetWorld()->SpawnActor<AWDRevealTrail>(TrailClass, User.GetActorTransform(), SpawnParams))
		{
			Trail->Follow(User);
		}
	}
}

AWDLaunchPadDevice::AWDLaunchPadDevice()
{
	Slot = EWDWeaponSlot::Ability1;
	UseRecoveryTime = 0.3f;
	PadClass = AWDLaunchPad::StaticClass();
}

bool AWDLaunchPadDevice::GetPlacement(const AWDCharacter& User, FVector& OutLocation) const
{
	// 조준점(벽이면 벽 앞) 아래 바닥. 허공을 조준하면 사거리 끝 아래
	const FVector Aimed = TraceAim(User, PlaceRange);
	FHitResult Ground;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(WDPadPlace), false, &User);
	if (!GetWorld()->LineTraceSingleByChannel(Ground, Aimed, Aimed - FVector(0.f, 0.f, PlaceRange), ECC_Visibility, Params))
	{
		return false;
	}
	OutLocation = Ground.Location;
	return true;
}

bool AWDLaunchPadDevice::CanUse(const AWDCharacter& User) const
{
	FVector Location;
	return PadClass && GetPlacement(User, Location);
}

void AWDLaunchPadDevice::Use(AWDCharacter& User, bool bAuthority)
{
	FVector Location;
	if (!bAuthority || !PadClass || !GetPlacement(User, Location))
	{
		return;
	}
	FActorSpawnParameters SpawnParams;
	SpawnParams.Owner = &User;
	SpawnParams.Instigator = &User;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (AWDLaunchPad* Pad = GetWorld()->SpawnActor<AWDLaunchPad>(PadClass, Location, FRotator(0.f, User.GetControlRotation().Yaw, 0.f), SpawnParams))
	{
		Pad->SetLifetime(Lifetime);
		UE_LOGF(LogMultiFPS, Verbose, "%ls placed %ls at %ls", *User.GetName(), *Pad->GetName(), *Location.ToCompactString());
	}
}

AWDSurgeDevice::AWDSurgeDevice()
{
	Slot = EWDWeaponSlot::Ultimate;
	UseRecoveryTime = 0.2f;
	bUseAtOnce = true;
}

bool AWDSurgeDevice::CanUse(const AWDCharacter& User) const
{
	return !User.IsSurging();
}

void AWDSurgeDevice::Use(AWDCharacter& User, bool bAuthority)
{
	// 양쪽에서 시작해 소유 클라이언트의 이동이 서버와 맞는다. 서버 값이 복제되면 그것으로 맞춰진다
	User.StartSurge(Duration, MoveSpeedScale, ReloadTimeScale, KillExtension);
	UE_LOGF(LogMultiFPS, Verbose, "%ls surging for %.1fs", *User.GetName(), Duration);
}

AWDBoostDevice::AWDBoostDevice()
{
	Slot = EWDWeaponSlot::Ability1;
	UseRecoveryTime = 0.2f;
	bUseAtOnce = true;
}

void AWDBoostDevice::Use(AWDCharacter& User, bool bAuthority)
{
	// 양쪽에서 모두 시작해 소유 클라이언트의 이동이 서버와 맞는다
	if (UWDCharacterMovementComponent* Movement = Cast<UWDCharacterMovementComponent>(User.GetCharacterMovement()))
	{
		Movement->StartSpeedBoost(SpeedScale, Duration);
	}
}

namespace WDAgentDevices
{
	bool IsHurt(const AWDCharacter& Character)
	{
		const AWDPlayerState* State = Character.GetWDPlayerState();
		const UWDAttributeSet* Attributes = State ? State->GetAttributeSet() : nullptr;
		return Attributes && Attributes->GetHealth() < Attributes->GetMaxHealth();
	}
}

AWDHealDevice::AWDHealDevice()
{
	Slot = EWDWeaponSlot::Ability1;
	UseRecoveryTime = 0.5f;
	AltFireAbility = UWDGameplayAbility_UseDeviceAlt::StaticClass();
}

bool AWDHealDevice::CanUse(const AWDCharacter& User) const
{
	if (TargetRange > 0.f)
	{
		const AWDCharacter* Target = FindTarget(User);
		return Target && WDAgentDevices::IsHurt(*Target);
	}
	// 체력이 가득하고 치료할 다른 사람도 없으면 소모하지 않는다
	return Radius > 0.f || ArmorAmount > 0.f || WDAgentDevices::IsHurt(User);
}

bool AWDHealDevice::CanUseAlternate(const AWDCharacter& User) const
{
	return SelfHealAmount > 0.f && WDAgentDevices::IsHurt(User);
}

void AWDHealDevice::UseAlternate(AWDCharacter& User, bool bAuthority)
{
	if (bAuthority)
	{
		Heal(User, SelfHealAmount);
	}
}

AWDCharacter* AWDHealDevice::FindTarget(const AWDCharacter& User) const
{
	// 서버에서는 원격 플레이어의 카메라가 시점대로 돌아가 있지 않으므로 기본 조준 회전을 쓴다
	FRotator AimRotation = User.GetBaseAimRotation();
	AimRotation.Pitch = FRotator::NormalizeAxis(AimRotation.Pitch);
	const FVector Aim = AimRotation.Vector();
	const FVector Eye = User.GetFirstPersonCamera()->GetComponentLocation();
	const float MinCos = FMath::Cos(FMath::DegreesToRadians(TargetConeAngle));
	AWDCharacter* Best = nullptr;
	float BestCos = MinCos;
	WDAgentDevices::ForEachSoldier(*GetWorld(), User, true, [&](AWDCharacter& Teammate)
	{
		const FVector ToTeammate = Teammate.GetActorLocation() - Eye;
		const float Cos = FVector::DotProduct(Aim, ToTeammate.GetSafeNormal());
		if (Cos < BestCos || ToTeammate.Size() > TargetRange)
		{
			return;
		}
		FHitResult Blocked;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(WDHealAim), false, &User);
		Params.AddIgnoredActor(&Teammate);
		if (!GetWorld()->LineTraceSingleByChannel(Blocked, Eye, Teammate.GetActorLocation(), ECC_Visibility, Params))
		{
			Best = &Teammate;
			BestCos = Cos;
		}
	});
	return Best;
}

FText AWDHealDevice::GetAimTargetDetail(const AWDCharacter& Target) const
{
	const AWDPlayerState* State = Target.GetWDPlayerState();
	const UWDAttributeSet* Attributes = State ? State->GetAttributeSet() : nullptr;
	if (!Attributes)
	{
		return FText::GetEmpty();
	}
	const FText Health = FText::AsNumber(FMath::CeilToInt(Attributes->GetHealth()));
	const FText MaxHealth = FText::AsNumber(FMath::RoundToInt(Attributes->GetMaxHealth()));
	return WDAgentDevices::IsHurt(Target)
		? FText::Format(NSLOCTEXT("WDDevices", "HealTargetHealth", "Health {0}/{1}"), Health, MaxHealth)
		: FText::Format(NSLOCTEXT("WDDevices", "HealTargetFull", "Health {0}/{1} (full)"), Health, MaxHealth);
}

void AWDHealDevice::Use(AWDCharacter& User, bool bAuthority)
{
	if (!bAuthority)
	{
		return;
	}
	if (TargetRange > 0.f)
	{
		AWDCharacter* Target = FindTarget(User);
		if (Target && WDAgentDevices::IsHurt(*Target))
		{
			Heal(*Target, HealAmount);
		}
		return;
	}
	Heal(User, HealAmount);
	if (Radius <= 0.f)
	{
		return;
	}

	const FVector Eye = User.GetFirstPersonCamera()->GetComponentLocation();
	WDAgentDevices::ForEachSoldier(*GetWorld(), User, true, [this, &User, &Eye](AWDCharacter& Teammate)
	{
		if (FVector::Dist(User.GetActorLocation(), Teammate.GetActorLocation()) > Radius)
		{
			return;
		}
		FHitResult Blocked;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(WDHealSight), false, &User);
		Params.AddIgnoredActor(&Teammate);
		if (!GetWorld()->LineTraceSingleByChannel(Blocked, Eye, Teammate.GetActorLocation(), ECC_Visibility, Params))
		{
			Heal(Teammate, HealAmount);
		}
	});
}

void AWDHealDevice::Heal(AWDCharacter& Target, float Amount) const
{
	AWDPlayerState* TargetState = Target.GetWDPlayerState();
	UAbilitySystemComponent* AbilitySystem = TargetState ? TargetState->GetAbilitySystemComponent() : nullptr;
	if (!AbilitySystem)
	{
		return;
	}
	const UWDAttributeSet* Attributes = TargetState->GetAttributeSet();
	if (HealTime > 0.f)
	{
		FGameplayEffectSpecHandle Spec = AbilitySystem->MakeOutgoingSpec(UWDGameplayEffect_Heal::StaticClass(), 1.f, AbilitySystem->MakeEffectContext());
		Spec.Data->SetSetByCallerMagnitude(UWDGameplayEffect_Heal::DurationDataName, UWDGameplayEffect_Heal::MakeDuration(HealTime));
		Spec.Data->SetSetByCallerMagnitude(UWDGameplayEffect_Heal::TickAmountDataName, Amount / UWDGameplayEffect_Heal::GetTickCount(HealTime));
		AbilitySystem->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
	}
	else
	{
		AbilitySystem->SetNumericAttributeBase(UWDAttributeSet::GetHealthAttribute(),
			FMath::Min(Attributes->GetHealth() + Amount, Attributes->GetMaxHealth()));
	}
	UE_LOGF(LogMultiFPS, Verbose, "%ls healing %ls by %.0f over %.1fs, health now %.0f", *GetName(), *Target.GetName(), Amount, HealTime, Attributes->GetHealth());
	if (ArmorAmount > 0.f)
	{
		TargetState->SetArmor(FMath::Max(TargetState->GetArmor(), ArmorAmount), FMath::Max(TargetState->GetMaxArmor(), ArmorAmount));
	}
}

AWDShieldDevice::AWDShieldDevice()
{
	Slot = EWDWeaponSlot::Ability2;
	WallClass = AWDShieldWall::StaticClass();
	// 미리보기가 조준을 따라가는 동안만 켠다
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
}

void AWDShieldDevice::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME_CONDITION(AWDShieldDevice, bRotated, COND_SkipOwner);
}

bool AWDShieldDevice::GetPlacement(const AWDCharacter& User, FVector& OutLocation, FRotator& OutRotation) const
{
	FCollisionQueryParams Params(SCENE_QUERY_STAT(WDShieldPlace), false, &User);
	FHitResult Ground;
	if (PlaceRange <= 0.f)
	{
		// 앞쪽 바닥에, 낭떠러지면 사용자 발밑에
		OutRotation = FRotator(0.f, User.GetControlRotation().Yaw, 0.f);
		const FVector Feet = User.GetActorLocation() - FVector(0.f, 0.f, User.GetSimpleCollisionHalfHeight());
		const FVector Ahead = Feet + OutRotation.Vector() * PlaceDistance;
		OutLocation = GetWorld()->LineTraceSingleByChannel(Ground, Ahead + FVector(0.f, 0.f, 100.f), Ahead - FVector(0.f, 0.f, 300.f), ECC_Visibility, Params)
			? Ground.Location : Feet;
		return true;
	}

	// 조준점(벽이면 벽 앞) 아래 바닥. 허공을 조준하면 사거리 끝 아래
	const FVector Aimed = TraceAim(User, PlaceRange);
	if (!GetWorld()->LineTraceSingleByChannel(Ground, Aimed, Aimed - FVector(0.f, 0.f, PlaceRange), ECC_Visibility, Params))
	{
		return false;
	}
	OutLocation = Ground.Location;
	OutRotation = FRotator(0.f, User.GetBaseAimRotation().Yaw + (bRotated ? 90.f : 0.f), 0.f);
	return true;
}

bool AWDShieldDevice::CanUse(const AWDCharacter& User) const
{
	FVector Location;
	FRotator Rotation;
	return GetPlacement(User, Location, Rotation);
}

void AWDShieldDevice::Use(AWDCharacter& User, bool bAuthority)
{
	FVector Location;
	FRotator Rotation;
	if (!bAuthority || !WallClass || !GetPlacement(User, Location, Rotation))
	{
		return;
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.Owner = &User;
	SpawnParams.Instigator = &User;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (AWDShieldWall* Wall = GetWorld()->SpawnActor<AWDShieldWall>(WallClass, Location, Rotation, SpawnParams))
	{
		Wall->SetLifetime(Lifetime);
	}
}

bool AWDShieldDevice::HandleAltInput(AWDCharacter& User)
{
	if (PlaceRange <= 0.f)
	{
		return Super::HandleAltInput(User);
	}
	bRotated = !bRotated;
	if (!HasAuthority())
	{
		ServerSetRotated(bRotated);
	}
	return true;
}

void AWDShieldDevice::ServerSetRotated_Implementation(bool bInRotated)
{
	bRotated = bInRotated;
}

void AWDShieldDevice::SetEquipped(bool bEquipped)
{
	Super::SetEquipped(bEquipped);

	const bool bShowPreview = bEquipped && PlaceRange > 0.f && WallClass && IsHeldByLocalPlayer();
	if (bShowPreview && !Preview)
	{
		FActorSpawnParameters SpawnParams;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		SpawnParams.ObjectFlags |= RF_Transient;
		Preview = GetWorld()->SpawnActor<AWDShieldWall>(WallClass, FTransform::Identity, SpawnParams);
		if (Preview)
		{
			Preview->SetPreview(PreviewMaterial);
			Preview->SetActorHiddenInGame(true);
		}
	}
	else if (!bShowPreview)
	{
		DestroyPreview();
	}
	SetActorTickEnabled(Preview != nullptr);
}

void AWDShieldDevice::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	const AWDCharacter* User = Cast<AWDCharacter>(GetOwner());
	FVector Location = FVector::ZeroVector;
	FRotator Rotation = FRotator::ZeroRotator;
	const bool bPlaceable = Preview && User && HasAnyAmmo() && GetPlacement(*User, Location, Rotation);
	if (Preview)
	{
		Preview->SetActorHiddenInGame(!bPlaceable);
		if (bPlaceable)
		{
			Preview->SetActorLocationAndRotation(Location, Rotation);
		}
	}
}

void AWDShieldDevice::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	DestroyPreview();

	Super::EndPlay(EndPlayReason);
}

void AWDShieldDevice::DestroyPreview()
{
	if (Preview)
	{
		Preview->Destroy();
		Preview = nullptr;
	}
}

AWDReviveDevice::AWDReviveDevice()
{
	Slot = EWDWeaponSlot::Ultimate;
	UseRecoveryTime = 0.5f;
	CastTime = 1.5f;
	CastMoveSpeedScale = 0.3f;
}

bool AWDReviveDevice::IsRevivable(const AWDCharacter* Body)
{
	return Body && Body->IsDead() && Body->GetPlayerState();
}

void AWDReviveDevice::BeginCast(AWDCharacter& User)
{
	CastTarget = FindTarget(User);
}

bool AWDReviveDevice::CanFinishCast(const AWDCharacter& User, bool bAlternate) const
{
	return IsRevivable(CastTarget.Get());
}

AWDCharacter* AWDReviveDevice::FindTarget(const AWDCharacter& User) const
{
	FRotator AimRotation = User.GetBaseAimRotation();
	AimRotation.Pitch = FRotator::NormalizeAxis(AimRotation.Pitch);
	const FVector Aim = AimRotation.Vector();
	const FVector Eye = User.GetFirstPersonCamera()->GetComponentLocation();
	const FGenericTeamId Team = User.GetGenericTeamId();
	float BestCos = FMath::Cos(FMath::DegreesToRadians(TargetConeAngle));
	AWDCharacter* Best = nullptr;
	for (TActorIterator<AWDCharacter> It(GetWorld()); It; ++It)
	{
		// 되살아나 빙의가 풀린 시체는 PlayerState가 없다. 클라이언트에서도 같은 판단이 되도록 컨트롤러 대신 이것으로 본다
		AWDCharacter* Body = *It;
		if (!Body->IsDead() || !Body->GetPlayerState() || Body->GetGenericTeamId() != Team || Team == FGenericTeamId::NoTeam)
		{
			continue;
		}
		// 시체의 캡슐 자리. 래그돌은 머신마다 조금씩 다르게 쓰러지므로 쓰지 않는다
		const FVector ToBody = Body->GetActorLocation() - Eye;
		const float Cos = FVector::DotProduct(Aim, ToBody.GetSafeNormal());
		if (Cos < BestCos || ToBody.Size() > Range)
		{
			continue;
		}
		FHitResult Blocked;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(WDReviveAim), false, &User);
		Params.AddIgnoredActor(Body);
		if (!GetWorld()->LineTraceSingleByChannel(Blocked, Eye, Body->GetActorLocation(), ECC_Visibility, Params))
		{
			Best = Body;
			BestCos = Cos;
		}
	}
	return Best;
}

bool AWDReviveDevice::CanUse(const AWDCharacter& User) const
{
	return FindTarget(User) != nullptr;
}

void AWDReviveDevice::Use(AWDCharacter& User, bool bAuthority)
{
	AWDCharacter* Target = IsRevivable(CastTarget.Get()) ? CastTarget.Get() : FindTarget(User);
	CastTarget.Reset();
	AWDGameMode* GameMode = bAuthority ? GetWorld()->GetAuthGameMode<AWDGameMode>() : nullptr;
	if (Target && GameMode)
	{
		GameMode->Revive(*Target, &User);
	}
}

AWDScanDevice::AWDScanDevice()
{
	Slot = EWDWeaponSlot::Ability2;
	UseRecoveryTime = 0.5f;
}

void AWDScanDevice::Use(AWDCharacter& User, bool bAuthority)
{
	if (!bAuthority)
	{
		return;
	}
	Pulse(User);
	PulsingUser = &User;
	PulsesLeft = Pulses - 1;
	if (PulsesLeft > 0)
	{
		GetWorldTimerManager().SetTimer(PulseTimer, this, &ThisClass::OnPulseTimer, PulseInterval, true);
	}
}

void AWDScanDevice::OnPulseTimer()
{
	AWDCharacter* User = PulsingUser.Get();
	if (!User || User->IsDead() || --PulsesLeft < 0)
	{
		GetWorldTimerManager().ClearTimer(PulseTimer);
		return;
	}
	Pulse(*User);
	if (PulsesLeft == 0)
	{
		GetWorldTimerManager().ClearTimer(PulseTimer);
	}
}

void AWDScanDevice::Pulse(AWDCharacter& User) const
{
	const FVector Center = User.GetActorLocation();
	WDAgentDevices::ForEachSoldier(*GetWorld(), User, false, [this, &Center](AWDCharacter& Enemy)
	{
		if (Radius <= 0.f || FVector::Dist(Center, Enemy.GetActorLocation()) <= Radius)
		{
			Enemy.Reveal(RevealDuration);
		}
	});
}

AWDBarrageDevice::AWDBarrageDevice()
{
	Slot = EWDWeaponSlot::Ultimate;
	UseRecoveryTime = 0.8f;
}

bool AWDBarrageDevice::CanUse(const AWDCharacter& User) const
{
	return ShellClass != nullptr;
}

void AWDBarrageDevice::Use(AWDCharacter& User, bool bAuthority)
{
	if (!bAuthority)
	{
		return;
	}
	Caller = &User;
	GetWorldTimerManager().SetTimer(DropTimer, FTimerDelegate::CreateUObject(this, &ThisClass::DropShells, TraceAim(User, Range)), FMath::Max(Delay, 0.01f), false);
}

void AWDBarrageDevice::DropShells(FVector Target)
{
	AWDCharacter* User = Caller.Get();
	const AWDPlayerState* UserState = User ? User->GetWDPlayerState() : nullptr;
	UAbilitySystemComponent* AbilitySystem = UserState ? UserState->GetAbilitySystemComponent() : nullptr;
	if (!AbilitySystem || !ShellClass)
	{
		return;
	}
	UE_LOGF(LogMultiFPS, Verbose, "%ls: %d shells over %ls", *GetName(), Shells, *Target.ToCompactString());

	for (int32 Index = 0; Index < Shells; ++Index)
	{
		// 첫 번째는 표시 지점에, 나머지는 그 주변에
		const FVector2D Offset = Index == 0 ? FVector2D::ZeroVector : FVector2D(FMath::RandPointInCircle(SpreadRadius));
		const FVector Below = Target + FVector(Offset, 50.f);
		FVector Start = Below + FVector(0.f, 0.f, DropHeight);
		FHitResult Roof;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(WDBarrageRoof), false, User);
		if (GetWorld()->LineTraceSingleByChannel(Roof, Below, Start, ECC_Visibility, Params))
		{
			Start = Roof.Location - FVector(0.f, 0.f, 30.f);
		}

		const FRotator Down(-90.f, 0.f, 0.f);
		AWDProjectile* Shell = GetWorld()->SpawnActorDeferred<AWDProjectile>(ShellClass, FTransform(Down, Start), User, User,
			ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (Shell)
		{
			Shell->InitLaunch(AbilitySystem, this, Down.Vector() * ShellSpeed);
			Shell->FinishSpawning(FTransform(Down, Start));
		}
	}
}

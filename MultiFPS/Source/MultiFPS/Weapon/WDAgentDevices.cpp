// Copyright Epic Games, Inc. All Rights Reserved.

#include "Weapon/WDAgentDevices.h"
#include "AbilitySystem/WDAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "Camera/CameraComponent.h"
#include "Character/WDCharacter.h"
#include "Character/WDCharacterMovementComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Player/WDPlayerState.h"
#include "TimerManager.h"
#include "Weapon/WDProjectile.h"
#include "Weapon/WDShieldWall.h"
#include "MultiFPS.h"

namespace WDAgentDevices
{
	/** Living soldiers other than Self on Self's team (bTeammates) or the other ones. */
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
	// The acceleration comes from the movement input on the owning client and from its moves on the server
	FVector Direction = User.GetCharacterMovement()->GetCurrentAcceleration().GetSafeNormal2D();
	if (Direction.IsNearlyZero())
	{
		Direction = FRotator(0.f, User.GetControlRotation().Yaw, 0.f).Vector();
	}
	// Both sides launch, so the owning client's prediction matches the server's move
	User.LaunchCharacter(Direction * DashSpeed + FVector::UpVector * DashLift, true, true);
}

AWDBoostDevice::AWDBoostDevice()
{
	Slot = EWDWeaponSlot::Ability1;
	UseRecoveryTime = 0.2f;
	bUseAtOnce = true;
}

void AWDBoostDevice::Use(AWDCharacter& User, bool bAuthority)
{
	// Both sides start it, so the owning client's moves match the server's
	if (UWDCharacterMovementComponent* Movement = Cast<UWDCharacterMovementComponent>(User.GetCharacterMovement()))
	{
		Movement->StartSpeedBoost(SpeedScale, Duration);
	}
}

AWDHealDevice::AWDHealDevice()
{
	Slot = EWDWeaponSlot::Ability1;
	UseRecoveryTime = 0.5f;
}

bool AWDHealDevice::CanUse(const AWDCharacter& User) const
{
	// Not wasted on a user at full health with no one else to heal
	if (Radius > 0.f || ArmorAmount > 0.f)
	{
		return true;
	}
	const AWDPlayerState* UserState = User.GetWDPlayerState();
	const UWDAttributeSet* Attributes = UserState ? UserState->GetAttributeSet() : nullptr;
	return Attributes && Attributes->GetHealth() < Attributes->GetMaxHealth();
}

void AWDHealDevice::Use(AWDCharacter& User, bool bAuthority)
{
	if (!bAuthority)
	{
		return;
	}
	Heal(User);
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
			Heal(Teammate);
		}
	});
}

void AWDHealDevice::Heal(AWDCharacter& Target) const
{
	AWDPlayerState* TargetState = Target.GetWDPlayerState();
	UAbilitySystemComponent* AbilitySystem = TargetState ? TargetState->GetAbilitySystemComponent() : nullptr;
	if (!AbilitySystem)
	{
		return;
	}
	const UWDAttributeSet* Attributes = TargetState->GetAttributeSet();
	AbilitySystem->SetNumericAttributeBase(UWDAttributeSet::GetHealthAttribute(),
		FMath::Min(Attributes->GetHealth() + HealAmount, Attributes->GetMaxHealth()));
	if (ArmorAmount > 0.f)
	{
		TargetState->SetArmor(FMath::Max(TargetState->GetArmor(), ArmorAmount), FMath::Max(TargetState->GetMaxArmor(), ArmorAmount));
	}
}

AWDShieldDevice::AWDShieldDevice()
{
	Slot = EWDWeaponSlot::Ability2;
	WallClass = AWDShieldWall::StaticClass();
}

void AWDShieldDevice::Use(AWDCharacter& User, bool bAuthority)
{
	if (!bAuthority || !WallClass)
	{
		return;
	}

	// On the ground in front, or at the user's feet over a drop
	const FRotator Facing(0.f, User.GetControlRotation().Yaw, 0.f);
	const FVector Feet = User.GetActorLocation() - FVector(0.f, 0.f, User.GetSimpleCollisionHalfHeight());
	const FVector Ahead = Feet + Facing.Vector() * PlaceDistance;
	FHitResult Ground;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(WDShieldPlace), false, &User);
	const FVector Location = GetWorld()->LineTraceSingleByChannel(Ground, Ahead + FVector(0.f, 0.f, 100.f), Ahead - FVector(0.f, 0.f, 300.f), ECC_Visibility, Params)
		? Ground.Location : Feet;

	FActorSpawnParameters SpawnParams;
	SpawnParams.Owner = &User;
	SpawnParams.Instigator = &User;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (AWDShieldWall* Wall = GetWorld()->SpawnActor<AWDShieldWall>(WallClass, Location, Facing, SpawnParams))
	{
		Wall->SetLifeSpan(Lifetime);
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
		// The first on the mark, the rest around it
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

// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/WDCheatManager.h"
#include "AbilitySystem/WDDamageEffect.h"
#include "AbilitySystemComponent.h"
#include "Camera/CameraComponent.h"
#include "Character/WDCharacter.h"
#include "EngineUtils.h"
#include "Game/WDGameMode.h"
#include "Game/WDGameState.h"
#include "GameFramework/PlayerController.h"
#include "Player/WDPlayerController.h"
#include "Player/WDPlayerState.h"
#include "Squad/WDSquadComponent.h"
#include "TimerManager.h"
#include "Vehicle/WDVehiclePawn.h"
#include "Weapon/WDEquipmentComponent.h"
#include "Weapon/WDWeapon.h"
#include "Weapon/WDWeaponCatalog.h"
#include "World/WDDestructible.h"
#include "MultiFPS.h"

void UWDCheatManager::WDGiveWeapon(const FString& Name)
{
	AWDCharacter* Character = GetLocalCharacter();
	const AWDGameState* WDGameState = GetWorld()->GetGameState<AWDGameState>();
	const UWDWeaponCatalog* Catalog = WDGameState ? WDGameState->GetWeaponCatalog() : nullptr;
	if (!HasServerAuthority() || !Character || !Catalog || Name.IsEmpty())
	{
		return;
	}

	TSubclassOf<AWDWeapon> Given;
	for (const FWDWeaponShopItem& Item : Catalog->Items)
	{
		if (Item.WeaponClass && Item.WeaponClass->GetName().Contains(Name))
		{
			Given = Item.WeaponClass;
			break;
		}
	}
	if (!Given)
	{
		UE_LOGF(LogMultiFPS, Log, "Cheat: no catalog weapon named like %ls", *Name);
		return;
	}

	// Everything carried stays, but what was in the new weapon's slot
	const EWDWeaponSlot GivenSlot = GetDefault<AWDWeapon>(Given)->Slot;
	TArray<TSubclassOf<AWDWeapon>> Carried = { Given };
	for (const AWDWeapon* Weapon : Character->GetEquipment()->GetWeapons())
	{
		if (Weapon && Weapon->Slot != GivenSlot)
		{
			Carried.Add(Weapon->GetClass());
		}
	}
	Character->GetEquipment()->GiveWeapons(Carried);
	Character->GetEquipment()->EquipSlot(static_cast<int32>(GivenSlot));
	UE_LOGF(LogMultiFPS, Log, "Cheat: gave %ls", *Given->GetName());
}

AWDCharacter* UWDCheatManager::GetLocalCharacter() const
{
	const APlayerController* Controller = GetPlayerController();
	return Controller ? Cast<AWDCharacter>(Controller->GetPawn()) : nullptr;
}

bool UWDCheatManager::HasServerAuthority() const
{
	if (GetWorld()->GetNetMode() == NM_Client)
	{
		UE_LOGF(LogMultiFPS, Warning, "WD cheats change server state; run them on the server or in standalone");
		return false;
	}
	return true;
}

void UWDCheatManager::ApplyDamage(AWDCharacter& Target, float Amount)
{
	UAbilitySystemComponent* AbilitySystem = Target.GetAbilitySystemComponent();
	if (!AbilitySystem)
	{
		return;
	}
	FGameplayEffectSpecHandle Spec = AbilitySystem->MakeOutgoingSpec(UWDGameplayEffect_Damage::StaticClass(), 1.f, AbilitySystem->MakeEffectContext());
	Spec.Data->SetSetByCallerMagnitude(UWDGameplayEffect_Damage::DamageDataName, -Amount);
	AbilitySystem->ApplyGameplayEffectSpecToSelf(*Spec.Data);
}

void UWDCheatManager::WDDamageSelf(float Amount)
{
	AWDCharacter* Character = GetLocalCharacter();
	if (!HasServerAuthority() || !Character || Character->IsDead())
	{
		return;
	}
	ApplyDamage(*Character, Amount);
	UE_LOGF(LogMultiFPS, Log, "Cheat: %ls took %.0f damage", *Character->GetName(), Amount);
}

void UWDCheatManager::WDDownTeammate()
{
	const AWDCharacter* Character = GetLocalCharacter();
	if (!HasServerAuthority() || !Character)
	{
		return;
	}

	AWDCharacter* Best = nullptr;
	double BestDistance = TNumericLimits<double>::Max();
	for (TActorIterator<AWDCharacter> It(GetWorld()); It; ++It)
	{
		AWDCharacter* Other = *It;
		if (Other == Character || !Other->IsUp() || Other->IsSeated() || Other->GetGenericTeamId() != Character->GetGenericTeamId())
		{
			continue;
		}
		const double Distance = FVector::Dist(Character->GetActorLocation(), Other->GetActorLocation());
		if (Distance < BestDistance)
		{
			Best = Other;
			BestDistance = Distance;
		}
	}
	if (!Best)
	{
		UE_LOGF(LogMultiFPS, Warning, "Cheat: no teammate on foot to down");
		return;
	}

	// Enough to empty any health; a character that is up goes down rather than dying
	ApplyDamage(*Best, 10000.f);
	UE_LOGF(LogMultiFPS, Log, "Cheat: downed %ls, %.0f cm away", *Best->GetName(), BestDistance);
}

void UWDCheatManager::WDAddMoney(int32 Amount)
{
	const APlayerController* Controller = GetPlayerController();
	AWDPlayerState* WDPlayerState = Controller ? Controller->GetPlayerState<AWDPlayerState>() : nullptr;
	if (!HasServerAuthority() || !WDPlayerState)
	{
		return;
	}
	WDPlayerState->SetMoney(WDPlayerState->GetMoney() + Amount);
	UE_LOGF(LogMultiFPS, Log, "Cheat: balance now %d", WDPlayerState->GetMoney());
}

void UWDCheatManager::WDAddExperience(int32 Amount)
{
	const APlayerController* Controller = GetPlayerController();
	AWDPlayerState* WDPlayerState = Controller ? Controller->GetPlayerState<AWDPlayerState>() : nullptr;
	if (!HasServerAuthority() || !WDPlayerState || Amount <= 0)
	{
		return;
	}
	FWDMatchProgress Gained;
	Gained.Experience = Amount;
	WDPlayerState->AddMatchProgress(Gained);
	UE_LOGF(LogMultiFPS, Log, "Cheat: %d experience, level %d", WDPlayerState->GetTotalExperience(), WDPlayerState->GetPlayerLevel());
}

void UWDCheatManager::WDEndMatch(int32 Team)
{
	AWDGameMode* GameMode = HasServerAuthority() ? GetWorld()->GetAuthGameMode<AWDGameMode>() : nullptr;
	if (GameMode)
	{
		GameMode->FinishMatch(Team < 0 ? INDEX_NONE : Team);
	}
}

void UWDCheatManager::WDPickSquadSpawn()
{
	AWDPlayerController* Controller = Cast<AWDPlayerController>(GetPlayerController());
	const AWDPlayerState* WDPlayerState = Controller ? Controller->GetPlayerState<AWDPlayerState>() : nullptr;
	const UWDSquadComponent* Squads = UWDSquadComponent::Get(Controller);
	const FWDSquad* Squad = Squads && WDPlayerState ? Squads->FindSquadOf(WDPlayerState) : nullptr;
	if (!HasServerAuthority() || !Squad)
	{
		return;
	}
	for (AWDPlayerState* Member : Squad->Members)
	{
		if (Member && Member != WDPlayerState)
		{
			Controller->ServerSelectSquadSpawn(Member);
			UE_LOGF(LogMultiFPS, Log, "Cheat: spawning beside %ls", *Member->GetPlayerName());
			return;
		}
	}
}

void UWDCheatManager::WDPickZoneSpawn()
{
	if (AWDPlayerController* Controller = Cast<AWDPlayerController>(GetPlayerController()))
	{
		Controller->ServerSelectZoneSpawn();
		UE_LOGF(LogMultiFPS, Log, "Cheat: spawning around the active zone if the team holds it");
	}
}

void UWDCheatManager::WDForceTeam(int32 Number)
{
	APlayerController* Controller = GetPlayerController();
	AWDGameMode* GameMode = GetWorld()->GetAuthGameMode<AWDGameMode>();
	const AWDGameState* WDGameState = GetWorld()->GetGameState<AWDGameState>();
	if (!HasServerAuthority() || !Controller || !GameMode || !WDGameState || Number < 1 || Number > WDGameState->GetNumTeams())
	{
		return;
	}
	GameMode->MoveToTeam(*Controller, Number - 1, false);
	UE_LOGF(LogMultiFPS, Log, "Cheat: forced onto team %d", Number - 1);
}

void UWDCheatManager::WDShoot(const FString& TargetKind)
{
	AWDCharacter* Character = GetLocalCharacter();
	APlayerController* Controller = GetPlayerController();
	if (!Character || !Controller || !Character->CanUseWeapons())
	{
		return;
	}

	const bool bAtVehicle = TargetKind.Equals(TEXT("vehicle"), ESearchCase::IgnoreCase);
	// Any other word picks destructibles by name
	const bool bAtDestructible = !bAtVehicle && !TargetKind.IsEmpty();
	const FString DestructibleName = TargetKind.Equals(TEXT("destructible"), ESearchCase::IgnoreCase) ? FString() : TargetKind;
	const FGenericTeamId Team = Character->GetGenericTeamId();
	AActor* Target = nullptr;
	float BestDistance = TNumericLimits<float>::Max();
	auto Consider = [&](AActor* Other)
	{
		const float Distance = FVector::Dist(Character->GetActorLocation(), Other->GetActorLocation());
		if (Distance < BestDistance && Controller->LineOfSightTo(Other))
		{
			BestDistance = Distance;
			Target = Other;
		}
	};
	if (bAtVehicle)
	{
		for (TActorIterator<AWDVehiclePawn> It(GetWorld()); It; ++It)
		{
			Consider(*It);
		}
	}
	else if (bAtDestructible)
	{
		for (TActorIterator<AWDDestructible> It(GetWorld()); It; ++It)
		{
			if (!It->IsDestroyed() && (DestructibleName.IsEmpty() || It->GetName().Contains(DestructibleName)))
			{
				Consider(*It);
			}
		}
	}
	else
	{
		for (TActorIterator<AWDCharacter> It(GetWorld()); It; ++It)
		{
			AWDCharacter* Other = *It;
			if (Other != Character && Other->IsUp() && (Team == FGenericTeamId::NoTeam || Other->GetGenericTeamId() != Team))
			{
				Consider(Other);
			}
		}
	}
	if (!Target)
	{
		UE_LOGF(LogMultiFPS, Log, "Cheat: no %ls in sight to shoot", bAtVehicle ? TEXT("vehicle") : bAtDestructible ? TEXT("destructible") : TEXT("enemy"));
		return;
	}

	const FVector Eye = Character->GetFirstPersonCamera()->GetComponentLocation();
	const AWDDestructible* TargetDestructible = Cast<AWDDestructible>(Target);
	const FVector AimPoint = TargetDestructible ? TargetDestructible->GetAimPoint() : Target->GetActorLocation();
	Controller->SetControlRotation((AimPoint - Eye).Rotation());
	UE_LOGF(LogMultiFPS, Log, "Cheat: shooting at %ls, %.0f m away", *Target->GetName(), BestDistance / 100.f);

	// Once the camera has turned, since shots leave along the view
	TWeakObjectPtr<AWDCharacter> WeakCharacter = Character;
	FTimerHandle Handle;
	GetWorld()->GetTimerManager().SetTimer(Handle, [WeakCharacter]()
	{
		if (AWDCharacter* Shooter = WeakCharacter.Get())
		{
			Shooter->StartFiring();
			Shooter->StopFiring();
		}
	}, 0.1f, false);
}

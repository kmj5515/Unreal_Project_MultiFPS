// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/WDCheatManager.h"
#include "AbilitySystem/WDDamageEffect.h"
#include "AbilitySystem/WDGameplayTags.h"
#include "AbilitySystemComponent.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Character/WDAgentDefinition.h"
#include "Character/WDCharacter.h"
#include "Character/WDFirstPersonAnimComponent.h"
#include "WDPingSubsystem.h"
#include "EngineUtils.h"
#include "Game/WDBomb.h"
#include "Game/WDBombBlast.h"
#include "Game/WDBombSite.h"
#include "Game/WDGameMode.h"
#include "Game/WDGameState.h"
#include "WDSurfaceSettings.h"
#include "GameFramework/PlayerController.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "Player/WDPlayerController.h"
#include "Player/WDPlayerState.h"
#include "TimerManager.h"
#include "Weapon/WDAtlasDevices.h"
#include "Weapon/WDEquipmentComponent.h"
#include "Weapon/WDExplosion.h"
#include "Weapon/WDFlashProjectile.h"
#include "Weapon/WDFogZone.h"
#include "Weapon/WDNearsightProjectile.h"
#include "Weapon/WDProjectileWeapon.h"
#include "Weapon/WDSmokeProjectile.h"
#include "Weapon/WDWeapon.h"
#include "Weapon/WDWeaponCatalog.h"
#include "MultiFPS.h"

void UWDCheatManager::WDGiveWeapon(const FString& Name, const FString& Target)
{
	AWDCharacter* Character = FindLivingCharacter(Target);
	const TSubclassOf<AWDWeapon> Given = FindCatalogWeapon(Name);
	if (!HasServerAuthority() || !Character || !Given)
	{
		return;
	}
	Character->GetEquipment()->GiveWeapon(Given);
	UE_LOGF(LogMultiFPS, Log, "Cheat: gave %ls to %ls", *Given->GetName(), *Character->GetName());
}

void UWDCheatManager::WDBuy(const FString& Name)
{
	AWDCharacter* Character = GetLocalCharacter();
	AWDGameMode* GameMode = HasServerAuthority() ? GetWorld()->GetAuthGameMode<AWDGameMode>() : nullptr;
	const TSubclassOf<AWDWeapon> Bought = FindCatalogWeapon(Name);
	if (!Character || !GameMode || !Bought)
	{
		return;
	}
	const EWDBuyResult Result = GameMode->BuyWeapon(*Character, Bought);
	UE_LOGF(LogMultiFPS, Log, "Cheat: buy %ls -> %ls", *Bought->GetName(), *UEnum::GetValueAsString(Result));
}

TSubclassOf<AWDWeapon> UWDCheatManager::FindCatalogWeapon(const FString& Name) const
{
	const AWDGameState* WDGameState = GetWorld()->GetGameState<AWDGameState>();
	const UWDWeaponCatalog* Catalog = WDGameState ? WDGameState->GetWeaponCatalog() : nullptr;
	for (int32 Index = 0; Catalog && !Name.IsEmpty() && Index < Catalog->Items.Num(); ++Index)
	{
		const TSubclassOf<AWDWeapon> WeaponClass = Catalog->Items[Index].WeaponClass;
		if (WeaponClass && WeaponClass->GetName().Contains(Name))
		{
			return WeaponClass;
		}
	}
	UE_LOGF(LogMultiFPS, Log, "Cheat: no catalog weapon named like %ls", *Name);
	return nullptr;
}

void UWDCheatManager::WDAim(int32 Enable)
{
	if (AWDCharacter* Character = GetLocalCharacter())
	{
		Character->SetAiming(Enable != 0);
	}
}

void UWDCheatManager::WDReload(int32 Ammo)
{
	AWDCharacter* Character = GetLocalCharacter();
	AWDWeapon* Weapon = Character ? Character->GetEquipment()->GetCurrentWeapon() : nullptr;
	if (!Weapon)
	{
		return;
	}
	if (Character->HasAuthority())
	{
		Weapon->SetAmmo(FMath::Clamp(Ammo, 0, Weapon->GetMagazineSize() - 1));
	}
	if (UAbilitySystemComponent* AbilitySystem = Character->GetAbilitySystemComponent())
	{
		AbilitySystem->TryActivateAbilitiesByTag(FGameplayTagContainer(WDGameplayTags::Ability_Weapon_Reload));
	}
}

void UWDCheatManager::WDBombPose(int32 Action, const FString& Name)
{
	if (AWDCharacter* Character = FindLivingCharacter(Name))
	{
		// 실제 동작은 제자리에 붙잡혀 앉는다(UWDCharacterMovementComponent::IsHeldInPlace). 자세만 켤 때도 같게
		Action == 0 ? Character->UnCrouch() : Character->Crouch();
		Character->SetBombAction(Action == 1 ? EWDBombAction::Plant : Action == 2 ? EWDBombAction::Defuse : EWDBombAction::None);
	}
}

void UWDCheatManager::WDWatch(float Angle, const FString& Name)
{
	// 서 있는 병사의 허리 높이를 약간 위에서 내려다보는 거리 · 높이(cm, 캡슐 가운데 기준)
	constexpr float WatchDistance = 230.f;
	constexpr float WatchHeight = 30.f;
	constexpr float WatchFieldOfView = 60.f;

	AWDCharacter* Character = FindLivingCharacter(Name);
	APlayerController* Controller = GetPlayerController();
	if (!Character || !Controller)
	{
		UE_LOGF(LogMultiFPS, Log, "Cheat: no living soldier named %ls", *Name);
		return;
	}
	if (!WatchCamera)
	{
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		WatchCamera = GetWorld()->SpawnActor<ACameraActor>(Params);
		WatchCamera->GetCameraComponent()->SetConstraintAspectRatio(false);
		WatchCamera->GetCameraComponent()->SetFieldOfView(WatchFieldOfView);
	}
	const FVector Center = Character->GetActorLocation();
	const FRotator Facing(0.f, Character->GetActorRotation().Yaw + Angle, 0.f);
	const FVector Eye = Center + Facing.Vector() * WatchDistance + FVector(0.f, 0.f, WatchHeight);
	// 무릎 꿇은 자세도 보이게 캡슐 가운데보다 조금 아래를 본다
	const FVector LookAt = Center - FVector(0.f, 0.f, 30.f);
	WatchCamera->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	WatchCamera->SetActorLocationAndRotation(Eye, (LookAt - Eye).Rotation());
	WatchCamera->AttachToActor(Character, FAttachmentTransformRules::KeepWorldTransform);
	Controller->SetViewTargetWithBlend(WatchCamera);
}

void UWDCheatManager::WDUnwatch()
{
	if (APlayerController* Controller = GetPlayerController(); Controller && Controller->GetPawn())
	{
		Controller->SetViewTargetWithBlend(Controller->GetPawn());
	}
	if (WatchCamera)
	{
		WatchCamera->Destroy();
		WatchCamera = nullptr;
	}
}

void UWDCheatManager::WDAlt()
{
	if (AWDCharacter* Character = GetLocalCharacter())
	{
		AWDWeapon* Weapon = Character->GetEquipment()->GetCurrentWeapon();
		if (Weapon && Character->CanUseWeapons())
		{
			Weapon->HandleAltInput(*Character);
		}
	}
}

void UWDCheatManager::WDInspect()
{
	if (AWDCharacter* Character = GetLocalCharacter())
	{
		Character->GetFirstPersonAnim()->PlayInspect();
	}
}

void UWDCheatManager::WDRevive(const FString& Name)
{
	AWDGameMode* GameMode = GetWorld()->GetAuthGameMode<AWDGameMode>();
	for (TActorIterator<AWDCharacter> It(GetWorld()); GameMode && It; ++It)
	{
		const APlayerState* State = It->GetPlayerState();
		if (It->IsDead() && State && (Name.IsEmpty() || State->GetPlayerName().Contains(Name)) && GameMode->Revive(**It, nullptr))
		{
			return;
		}
	}
	UE_LOGF(LogMultiFPS, Log, "Cheat: no dead soldier to revive like %ls", *Name);
}

void UWDCheatManager::WDFillAbilities(bool bBots)
{
	if (!HasServerAuthority())
	{
		return;
	}
	TArray<AWDCharacter*> Filled;
	if (AWDCharacter* Character = GetLocalCharacter())
	{
		Filled.Add(Character);
	}
	for (TActorIterator<AWDCharacter> It(GetWorld()); bBots && It; ++It)
	{
		if (!It->IsDead() && !It->IsPlayerControlled() && It->GetController())
		{
			Filled.AddUnique(*It);
		}
	}
	for (AWDCharacter* Soldier : Filled)
	{
		for (AWDWeapon* Weapon : Soldier->GetEquipment()->GetWeapons())
		{
			if (Weapon && WDWeaponSlots::IsAbility(Weapon->Slot))
			{
				Weapon->SetAmmo(Weapon->MagazineSize);
			}
		}
	}
	UE_LOGF(LogMultiFPS, Log, "Cheat: abilities filled for %d", Filled.Num());
}

void UWDCheatManager::WDBotsHold(int32 Slot, bool bUse)
{
	if (!HasServerAuthority())
	{
		return;
	}
	int32 Count = 0;
	for (TActorIterator<AWDCharacter> It(GetWorld()); It; ++It)
	{
		AWDCharacter* Bot = *It;
		if (Bot->IsDead() || Bot->IsPlayerControlled() || !Bot->GetController())
		{
			continue;
		}
		// 아직 사지 않은 능력은 꺼낼 수 없다
		const TArray<TObjectPtr<AWDWeapon>>& Weapons = Bot->GetEquipment()->GetWeapons();
		if (Weapons.IsValidIndex(Slot) && Weapons[Slot] && WDWeaponSlots::IsAbility(Weapons[Slot]->Slot) && !Weapons[Slot]->HasAnyAmmo())
		{
			Weapons[Slot]->SetAmmo(Weapons[Slot]->MagazineSize);
		}
		Bot->GetEquipment()->EquipSlot(Slot);
		if (bUse)
		{
			// 손에 든 뒤
			FTimerHandle Handle;
			GetWorld()->GetTimerManager().SetTimer(Handle, FTimerDelegate::CreateWeakLambda(Bot, [Bot]()
			{
				AWDWeapon* Held = Bot->GetEquipment()->GetCurrentWeapon();
				if (!Bot->CanUseWeapons() && Held)
				{
					Held->PlayFireEffects();
					return;
				}
				Bot->StartFiring();
				Bot->StopFiring();
			}), 0.6f, false);
		}
		++Count;
	}
	UE_LOGF(LogMultiFPS, Log, "Cheat: %d bots hold slot %d%ls", Count, Slot, bUse ? TEXT(" and use it") : TEXT(""));
}

void UWDCheatManager::WDLookAt(const FString& Name)
{
	AWDCharacter* Character = GetLocalCharacter();
	APlayerController* Controller = GetPlayerController();
	if (!Character || !Controller)
	{
		return;
	}
	const FVector Eye = Character->GetFirstPersonCamera()->GetComponentLocation();
	const AWDCharacter* Best = nullptr;
	for (TActorIterator<AWDCharacter> It(GetWorld()); It; ++It)
	{
		const APlayerState* OtherState = It->GetPlayerState();
		const bool bNamed = Name.IsEmpty() || It->GetName().Contains(Name) || (OtherState && OtherState->GetPlayerName().Contains(Name));
		if (*It != Character && !It->IsDead() && bNamed
			&& (!Best || FVector::DistSquared(Eye, It->GetActorLocation()) < FVector::DistSquared(Eye, Best->GetActorLocation())))
		{
			Best = *It;
		}
	}
	if (!Best)
	{
		UE_LOGF(LogMultiFPS, Log, "Cheat: nobody called %ls", *Name);
		return;
	}
	Controller->SetControlRotation((Best->GetActorLocation() - Eye).Rotation());
	UE_LOGF(LogMultiFPS, Log, "Cheat: looking at %ls, %.0f m away", *Best->GetName(), FVector::Dist(Eye, Best->GetActorLocation()) / 100.f);
}

void UWDCheatManager::WDSurface(bool bDown)
{
	const AWDCharacter* Character = GetLocalCharacter();
	if (!Character)
	{
		return;
	}
	const UCameraComponent* Camera = Character->GetFirstPersonCamera();
	const FVector Start = bDown ? Character->GetActorLocation() : Camera->GetComponentLocation();
	const FVector End = Start + (bDown ? FVector::DownVector * 300.f : Camera->GetForwardVector() * 100000.f);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(WDCheatSurface), true, Character);
	Params.bReturnPhysicalMaterial = true;
	FHitResult Hit;
	if (!GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params))
	{
		UE_LOGF(LogMultiFPS, Log, "Cheat: no surface");
		return;
	}
	const UPhysicalMaterial* PhysMaterial = Hit.PhysMaterial.Get();
	const EPhysicalSurface Surface = UPhysicalMaterial::DetermineSurfaceType(PhysMaterial);
	UE_LOGF(LogMultiFPS, Log, "Cheat: surface %ls on %ls -> %ls (%ls), penetration x%.2f",
		*GetNameSafe(Hit.GetComponent()), *GetNameSafe(Hit.GetActor()), *GetNameSafe(PhysMaterial),
		*StaticEnum<EPhysicalSurface>()->GetDisplayNameTextByValue(Surface).ToString(), UWDSurfaceSettings::GetInfo(PhysMaterial).PenetrationScale);
}

void UWDCheatManager::WDAgent(const FString& Name)
{
	AWDPlayerController* Controller = Cast<AWDPlayerController>(GetOuterAPlayerController());
	AWDPlayerState* WDPlayerState = Controller ? Controller->GetPlayerState<AWDPlayerState>() : nullptr;
	AWDGameMode* GameMode = GetWorld()->GetAuthGameMode<AWDGameMode>();
	const AWDGameState* WDGameState = GetWorld()->GetGameState<AWDGameState>();
	if (!HasServerAuthority() || !WDPlayerState || !GameMode || !WDGameState || Name.IsEmpty())
	{
		return;
	}
	for (const UWDAgentDefinition* Agent : WDGameState->GetAgents())
	{
		if (Agent && (Agent->DisplayName.ToString().Contains(Name) || Agent->GetName().Contains(Name)))
		{
			GameMode->ChangeAgent(*WDPlayerState, Agent);
			WDFillAbilities();
			UE_LOGF(LogMultiFPS, Log, "Cheat: now playing %ls", *Agent->GetName());
			return;
		}
	}
	UE_LOGF(LogMultiFPS, Log, "Cheat: no agent named like %ls", *Name);
}

void UWDCheatManager::WDEnemyFog()
{
	AWDCharacter* Character = GetLocalCharacter();
	const AWDGameState* WDGameState = GetWorld()->GetGameState<AWDGameState>();
	if (!HasServerAuthority() || !Character || !WDGameState)
	{
		return;
	}
	// 요원 목록에서 전파 방해기의 지역을 찾는다
	TSubclassOf<AWDFogZone> ZoneClass;
	for (const UWDAgentDefinition* Agent : WDGameState->GetAgents())
	{
		for (const FWDAgentAbility& Ability : Agent ? Agent->Abilities : TArray<FWDAgentAbility>())
		{
			const AWDFogZoneDevice* Device = Ability.WeaponClass ? Cast<AWDFogZoneDevice>(Ability.WeaponClass->GetDefaultObject()) : nullptr;
			if (Device && Device->ZoneClass)
			{
				ZoneClass = Device->ZoneClass;
			}
		}
	}
	FHitResult Ground;
	const FVector Feet = Character->GetActorLocation();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(WDCheatFog), false, Character);
	if (!ZoneClass || !GetWorld()->LineTraceSingleByChannel(Ground, Feet, Feet - FVector(0.f, 0.f, 500.f), ECC_Visibility, Params))
	{
		UE_LOGF(LogMultiFPS, Log, "Cheat: no jammer zone to place");
		return;
	}
	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (AWDFogZone* Zone = GetWorld()->SpawnActor<AWDFogZone>(ZoneClass, Ground.Location, FRotator::ZeroRotator, SpawnParams))
	{
		// 두 팀(0, 1) 중 상대 팀
		Zone->Init(1 - Character->GetGenericTeamId().GetId());
		UE_LOGF(LogMultiFPS, Log, "Cheat: enemy jammer zone at %ls", *Ground.Location.ToCompactString());
	}
}

void UWDCheatManager::WDFlashbang(float Distance, float Yaw)
{
	AWDCharacter* Character = GetLocalCharacter();
	const AWDGameState* WDGameState = GetWorld()->GetGameState<AWDGameState>();
	if (!HasServerAuthority() || !Character || !WDGameState)
	{
		return;
	}
	// 요원 목록에서 섬광탄 능력의 탄을 찾는다(최루탄도 섬광 탄의 자식이라 뺀다)
	TSubclassOf<AWDProjectile> FlashClass;
	for (const UWDAgentDefinition* Agent : WDGameState->GetAgents())
	{
		for (const FWDAgentAbility& Ability : Agent ? Agent->Abilities : TArray<FWDAgentAbility>())
		{
			const AWDProjectileWeapon* Thrower = Ability.WeaponClass ? Cast<AWDProjectileWeapon>(Ability.WeaponClass->GetDefaultObject()) : nullptr;
			if (Thrower && Thrower->ProjectileClass && Thrower->ProjectileClass->IsChildOf<AWDFlashProjectile>()
				&& !Thrower->ProjectileClass->IsChildOf<AWDNearsightProjectile>())
			{
				FlashClass = Thrower->ProjectileClass;
			}
		}
	}
	if (!FlashClass)
	{
		UE_LOGF(LogMultiFPS, Log, "Cheat: no flashbang ability");
		return;
	}
	const FRotator Facing(0.f, Character->GetBaseAimRotation().Yaw + Yaw, 0.f);
	const FVector Spot = Character->GetPawnViewLocation() + Facing.Vector() * Distance - FVector(0.f, 0.f, 40.f);
	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	SpawnParams.Owner = Character;
	SpawnParams.Instigator = Character;
	// 거의 바로 아래로 쏘아 그 자리에 떨어진다
	GetWorld()->SpawnActor<AWDProjectile>(FlashClass, Spot, FRotator(-89.f, Facing.Yaw, 0.f), SpawnParams);
	UE_LOGF(LogMultiFPS, Log, "Cheat: flashbang at %ls", *Spot.ToCompactString());
}

void UWDCheatManager::WDBombBlast(float Distance)
{
	const APlayerController* Controller = GetOuterAPlayerController();
	if (!Controller || !Controller->PlayerCameraManager)
	{
		return;
	}
	const FRotator Facing(0.f, Controller->PlayerCameraManager->GetCameraRotation().Yaw, 0.f);
	const FVector Above = Controller->PlayerCameraManager->GetCameraLocation() + Facing.Vector() * Distance;
	FHitResult Hit;
	const FVector Origin = GetWorld()->LineTraceSingleByChannel(Hit, Above + FVector(0.f, 0.f, 500.f), Above - FVector(0.f, 0.f, 5000.f), ECC_Visibility)
		? Hit.ImpactPoint : Above;
	const AWDBomb* BombDefaults = GetDefault<AWDBomb>();
	FWDExplosionParams Params;
	Params.Radius = BombDefaults->GetExplosionRadius();
	WDExplosion::ShakeLocalViews(GetWorld(), Origin, Params);
	if (AWDBombBlast* Blast = GetWorld()->SpawnActor<AWDBombBlast>(AWDBombBlast::StaticClass(), Origin, FRotator::ZeroRotator))
	{
		Blast->Detonate(Params.Radius);
	}
	UE_LOGF(LogMultiFPS, Log, "Cheat: bomb blast at %ls", *Origin.ToCompactString());
}

void UWDCheatManager::WDSmokeHere()
{
	AWDCharacter* Character = GetLocalCharacter();
	const AWDGameState* WDGameState = GetWorld()->GetGameState<AWDGameState>();
	if (!HasServerAuthority() || !Character || !WDGameState)
	{
		return;
	}
	TSubclassOf<AWDSmokeProjectile> SmokeClass;
	for (const UWDAgentDefinition* Agent : WDGameState->GetAgents())
	{
		for (const FWDAgentAbility& Ability : Agent ? Agent->Abilities : TArray<FWDAgentAbility>())
		{
			const AWDFogOrbDevice* Device = Ability.WeaponClass ? Cast<AWDFogOrbDevice>(Ability.WeaponClass->GetDefaultObject()) : nullptr;
			if (Device && Device->SmokeClass)
			{
				SmokeClass = Device->SmokeClass;
			}
		}
	}
	FHitResult Ground;
	const FVector Feet = Character->GetActorLocation();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(WDCheatSmoke), false, Character);
	if (!SmokeClass || !GetWorld()->LineTraceSingleByChannel(Ground, Feet, Feet - FVector(0.f, 0.f, 500.f), ECC_Visibility, Params))
	{
		UE_LOGF(LogMultiFPS, Log, "Cheat: no smoke to place");
		return;
	}
	FActorSpawnParameters SpawnParams;
	// 연막 주인은 Instigator의 PlayerState
	SpawnParams.Owner = Character;
	SpawnParams.Instigator = Character;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (AWDSmokeProjectile* Smoke = GetWorld()->SpawnActor<AWDSmokeProjectile>(SmokeClass, Ground.Location + FVector(0.f, 0.f, 10.f), FRotator::ZeroRotator, SpawnParams))
	{
		Smoke->PlaceCloud();
		UE_LOGF(LogMultiFPS, Log, "Cheat: smoke at %ls", *Ground.Location.ToCompactString());
	}
}

void UWDCheatManager::WDNearsight(float Seconds)
{
	if (AWDCharacter* Character = GetLocalCharacter(); HasServerAuthority() && Character)
	{
		Character->Nearsight(Seconds);
	}
}

void UWDCheatManager::WDAbilityHelp(int32 bShow)
{
	if (AWDPlayerController* Controller = Cast<AWDPlayerController>(GetOuterAPlayerController()))
	{
		Controller->OnAbilityHelpRequested.Broadcast(bShow != 0);
	}
}

void UWDCheatManager::WDPractice(int32 Command)
{
	AWDPlayerController* Controller = Cast<AWDPlayerController>(GetOuterAPlayerController());
	if (Controller && Command >= 0 && Command < static_cast<int32>(EWDPracticeCommand::MAX))
	{
		Controller->ServerPracticeCommand(static_cast<EWDPracticeCommand>(Command));
	}
}

void UWDCheatManager::WDGiveBomb()
{
	AWDCharacter* Character = GetLocalCharacter();
	const AWDGameState* WDGameState = GetWorld()->GetGameState<AWDGameState>();
	AWDBomb* Bomb = WDGameState ? WDGameState->GetBomb() : nullptr;
	const AWDPlayerState* WDPlayerState = Character ? Character->GetWDPlayerState() : nullptr;
	// 수비가 폭탄을 들면 라운드가 꼬인다. WDRoundExec로 라운드마다 부를 때 수비 라운드는 건너뛴다
	if (HasServerAuthority() && Character && Bomb && WDPlayerState && WDGameState->IsAttacking(WDPlayerState->GetTeamIndex()))
	{
		Bomb->GiveTo(*Character);
	}
}

void UWDCheatManager::WDGoToBombSite(const FString& Name)
{
	AWDCharacter* Character = GetLocalCharacter();
	if (!HasServerAuthority() || !Character)
	{
		return;
	}
	for (TActorIterator<AWDBombSite> It(GetWorld()); It; ++It)
	{
		if (Name.IsEmpty() || It->SiteName.ToString().Equals(Name, ESearchCase::IgnoreCase))
		{
			Character->TeleportTo(It->GetActorLocation(), Character->GetActorRotation());
			return;
		}
	}
	UE_LOGF(LogMultiFPS, Log, "Cheat: no bomb site named %ls", *Name);
}

void UWDCheatManager::WDBombAction(const FString& Name)
{
	AWDCharacter* Character = FindLivingCharacter(Name);
	const AWDGameState* WDGameState = GetWorld()->GetGameState<AWDGameState>();
	AWDBomb* Bomb = WDGameState ? WDGameState->GetBomb() : nullptr;
	bool bTeleported = false;
	if (HasServerAuthority() && Character && Bomb && !Name.IsEmpty())
	{
		const AWDPlayerState* WDPlayerState = Character->GetWDPlayerState();
		const bool bAttacker = WDPlayerState && WDGameState->IsAttacking(WDPlayerState->GetTeamIndex());
		if (Bomb->GetState() == EWDBombState::Carried && bAttacker)
		{
			if (Bomb->GetCarrier() != Character)
			{
				Bomb->GiveTo(*Character);
			}
			TActorIterator<AWDBombSite> Site(GetWorld());
			if (Site && !AWDBombSite::FindAt(GetWorld(), Character->GetActorLocation()))
			{
				bTeleported = Character->TeleportTo(Site->GetActorLocation(), Character->GetActorRotation());
			}
		}
		else if (Bomb->GetState() == EWDBombState::Planted && !bAttacker)
		{
			// 폭탄 둘레 70cm에서 폭탄을 보고 선다. 벽에 막히면 다음 방향
			for (int32 Step = 0; Step < 8 && !bTeleported; ++Step)
			{
				const FRotator Facing(0.f, Bomb->GetActorRotation().Yaw + Step * 45.f, 0.f);
				const FVector Spot = Bomb->GetActorLocation() - Facing.Vector() * 70.f + FVector(0.f, 0.f, 100.f);
				bTeleported = Character->TeleportTo(Spot, Facing);
			}
		}
	}
	if (bTeleported)
	{
		// 옮긴 직후엔 공중이라 시작이 거절된다. 착지할 때까지 0.2초마다 최대 3초 다시 시도
		constexpr float RetryInterval = 0.2f;
		constexpr int32 MaxRetries = 15;
		TSharedRef<FTimerHandle> Handle = MakeShared<FTimerHandle>();
		TSharedRef<int32> Tries = MakeShared<int32>(0);
		GetWorld()->GetTimerManager().SetTimer(*Handle, FTimerDelegate::CreateWeakLambda(Bomb, [Bomb, Handle, Tries, WeakCharacter = TWeakObjectPtr<AWDCharacter>(Character)]
		{
			AWDCharacter* Landed = WeakCharacter.Get();
			const bool bStarted = Landed && Bomb->StartAction(*Landed);
			if (bStarted || !Landed || ++*Tries >= MaxRetries)
			{
				Bomb->GetWorldTimerManager().ClearTimer(*Handle);
				UE_LOGF(LogMultiFPS, Log, "Cheat: bomb action %ls", bStarted ? TEXT("started") : TEXT("not possible now"));
			}
		}), RetryInterval, true);
	}
	else if (HasServerAuthority() && Character && Bomb)
	{
		UE_LOGF(LogMultiFPS, Log, "Cheat: bomb action %ls", Bomb->StartAction(*Character) ? TEXT("started") : TEXT("not possible now"));
	}
}

AWDCharacter* UWDCheatManager::GetLocalCharacter() const
{
	const APlayerController* Controller = GetPlayerController();
	return Controller ? Cast<AWDCharacter>(Controller->GetPawn()) : nullptr;
}

AWDCharacter* UWDCheatManager::FindLivingCharacter(const FString& Name) const
{
	if (Name.IsEmpty())
	{
		return GetLocalCharacter();
	}
	for (TActorIterator<AWDCharacter> It(GetWorld()); It; ++It)
	{
		const APlayerState* State = It->GetPlayerState();
		if (!It->IsDead() && State && State->GetPlayerName().Contains(Name))
		{
			return *It;
		}
	}
	return nullptr;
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
	Spec.Data->SetSetByCallerMagnitude(UWDGameplayEffect_Damage::DamageDataName, Amount);
	AbilitySystem->ApplyGameplayEffectSpecToSelf(*Spec.Data);
}

void UWDCheatManager::WDTeleport(float X, float Y, float Z, const FString& Name)
{
	AWDCharacter* Character = FindLivingCharacter(Name);
	if (!HasServerAuthority() || !Character)
	{
		return;
	}
	const FVector Location(X, Y, Z + Character->GetSimpleCollisionHalfHeight() + 5.f);
	Character->TeleportTo(Location, Character->GetActorRotation());
	UE_LOGF(LogMultiFPS, Log, "Cheat: %ls teleported to %ls", *Character->GetName(), *Character->GetActorLocation().ToCompactString());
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

void UWDCheatManager::WDKill(const FString& Name, float Amount)
{
	if (!HasServerAuthority() || Name.IsEmpty())
	{
		return;
	}
	if (AWDCharacter* Character = FindLivingCharacter(Name))
	{
		ApplyDamage(*Character, Amount);
		UE_LOGF(LogMultiFPS, Log, "Cheat: %ls took %.0f damage", *Character->GetPlayerState()->GetPlayerName(), Amount);
		return;
	}
	UE_LOGF(LogMultiFPS, Log, "Cheat: no living soldier like %ls", *Name);
}

void UWDCheatManager::WDKillCarrier(float Seconds)
{
	AWDGameState* WDGameState = GetWorld()->GetGameState<AWDGameState>();
	if (!HasServerAuthority() || !WDGameState)
	{
		return;
	}
	KillCarrierDelay = Seconds;
	WDGameState->OnPhaseChanged.Remove(KillCarrierHandle);
	GetWorld()->GetTimerManager().ClearTimer(KillCarrierTimer);
	if (Seconds > 0.f)
	{
		KillCarrierHandle = WDGameState->OnPhaseChanged.AddUObject(this, &ThisClass::HandleKillCarrierPhase);
	}
	UE_LOGF(LogMultiFPS, Log, "Cheat: killing the bomb carrier %.0f s into each round (0 = off)", Seconds);
}

void UWDCheatManager::WDBotSkill(const FString& Skill)
{
	AWDGameMode* GameMode = GetWorld()->GetAuthGameMode<AWDGameMode>();
	if (!GameMode)
	{
		return;
	}
	GameMode->SetBotSkill(WDBotSkill::Parse(Skill, GameMode->GetBotSkill()));
}

void UWDCheatManager::WDPingSite(const FString& Name)
{
	const APlayerController* Controller = GetPlayerController();
	AWDPlayerState* WDPlayerState = Controller ? Controller->GetPlayerState<AWDPlayerState>() : nullptr;
	UWDPingSubsystem* Pings = GetWorld()->GetSubsystem<UWDPingSubsystem>();
	const AWDBombSite* Site = nullptr;
	for (TActorIterator<AWDBombSite> It(GetWorld()); It && !Site; ++It)
	{
		Site = Name.IsEmpty() || It->SiteName.ToString().Equals(Name, ESearchCase::IgnoreCase) ? *It : nullptr;
	}
	if (!HasServerAuthority() || !WDPlayerState || !Pings || !Site)
	{
		return;
	}
	const FVector Location = Site->GetActorLocation();
	// 시점 거리 검사만 통과하게 바로 위에서 본 것으로 한다
	const bool bPinged = Pings->Ping(WDPlayerState, Location + FVector(0.f, 0.f, 100.f), Location, nullptr);
	UE_LOGF(LogMultiFPS, Log, "Cheat: ping at %ls %ls", *Location.ToCompactString(), bPinged ? TEXT("sent") : TEXT("refused"));
}

void UWDCheatManager::WDRoundExec(float Seconds, const FString& Command)
{
	AWDGameState* WDGameState = GetWorld()->GetGameState<AWDGameState>();
	if (!WDGameState)
	{
		return;
	}
	if (Seconds < 0.f)
	{
		RoundCommands.Reset();
		WDGameState->OnPhaseChanged.Remove(RoundExecHandle);
		RoundExecHandle.Reset();
		return;
	}
	RoundCommands.Emplace(Seconds, Command);
	if (!RoundExecHandle.IsValid())
	{
		RoundExecHandle = WDGameState->OnPhaseChanged.AddUObject(this, &ThisClass::HandleRoundExecPhase);
	}
	UE_LOGF(LogMultiFPS, Log, "Cheat: each round %.0f s into combat: %ls", Seconds, *Command);
}

void UWDCheatManager::HandleRoundExecPhase(AWDGameState* GameState)
{
	FTimerManager& Timers = GetWorld()->GetTimerManager();
	if (!GameState || GameState->GetRound().Phase != EWDRoundPhase::Combat)
	{
		for (FTimerHandle& Timer : RoundExecTimers)
		{
			Timers.ClearTimer(Timer);
		}
		RoundExecTimers.Reset();
		return;
	}
	// 같은 전투 단계에서 여러 번 불려도(시간 갱신) 라운드마다 한 번만
	if (RoundExecRound == GameState->GetRound().Number)
	{
		return;
	}
	RoundExecRound = GameState->GetRound().Number;
	for (const TPair<float, FString>& Entry : RoundCommands)
	{
		FTimerHandle& Timer = RoundExecTimers.AddDefaulted_GetRef();
		const FString Command = Entry.Value;
		Timers.SetTimer(Timer, FTimerDelegate::CreateWeakLambda(this, [this, Command]()
		{
			if (APlayerController* Controller = GetPlayerController())
			{
				Controller->ConsoleCommand(Command);
			}
		}), FMath::Max(Entry.Key, KINDA_SMALL_NUMBER), false);
	}
}

void UWDCheatManager::HandleKillCarrierPhase(AWDGameState* GameState)
{
	// 같은 전투 단계에서 여러 번 불려도(시간 갱신) 타이머는 처음 한 번만
	FTimerManager& Timers = GetWorld()->GetTimerManager();
	if (!GameState || GameState->GetRound().Phase != EWDRoundPhase::Combat)
	{
		Timers.ClearTimer(KillCarrierTimer);
		return;
	}
	if (Timers.IsTimerActive(KillCarrierTimer))
	{
		return;
	}
	Timers.SetTimer(KillCarrierTimer, FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		const AWDGameState* WDGameState = GetWorld()->GetGameState<AWDGameState>();
		const AWDBomb* Bomb = WDGameState ? WDGameState->GetBomb() : nullptr;
		if (AWDCharacter* Carrier = Bomb && Bomb->GetState() == EWDBombState::Carried ? Bomb->GetCarrier() : nullptr)
		{
			UE_LOGF(LogMultiFPS, Log, "Cheat: killing bomb carrier %ls at %ls", *GetNameSafe(Carrier->GetPlayerState()),
				*Carrier->GetActorLocation().ToCompactString());
			ApplyDamage(*Carrier, 10000.f);
		}
	}), KillCarrierDelay, false);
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

void UWDCheatManager::WDShoot(const FString& TargetName, bool bHead)
{
	AWDCharacter* Character = GetLocalCharacter();
	APlayerController* Controller = GetPlayerController();
	if (!Character || !Controller || !Character->CanUseWeapons())
	{
		return;
	}

	const FGenericTeamId Team = Character->GetGenericTeamId();
	AWDCharacter* Target = nullptr;
	float BestDistance = TNumericLimits<float>::Max();
	for (TActorIterator<AWDCharacter> It(GetWorld()); It; ++It)
	{
		AWDCharacter* Other = *It;
		if (Other == Character || Other->IsDead() || (Team != FGenericTeamId::NoTeam && Other->GetGenericTeamId() == Team)
			|| (!TargetName.IsEmpty() && !Other->GetName().Contains(TargetName)))
		{
			continue;
		}
		const float Distance = FVector::Dist(Character->GetActorLocation(), Other->GetActorLocation());
		if (Distance < BestDistance && Controller->LineOfSightTo(Other))
		{
			BestDistance = Distance;
			Target = Other;
		}
	}
	if (Target)
	{
		const FVector Eye = Character->GetFirstPersonCamera()->GetComponentLocation();
		// 쏘기까지 ShootDelay 동안 움직일 만큼 앞을 겨눈다(움직이는 표적)
		const FVector Aim = (bHead ? Target->GetMesh()->GetBoneLocation(Target->GetHeadBone()) : Target->GetActorLocation()) + Target->GetVelocity() * ShootDelay;
		Controller->SetControlRotation((Aim - Eye).Rotation());
		UE_LOGF(LogMultiFPS, Log, "Cheat: shooting at %ls, %.0f m away", *Target->GetName(), BestDistance / 100.f);
	}
	else
	{
		UE_LOGF(LogMultiFPS, Log, "Cheat: no enemy in sight; firing straight ahead");
	}

	// 카메라가 돌아간 뒤여야 한다. 총알은 시점 방향으로 나간다
	TWeakObjectPtr<AWDCharacter> WeakCharacter = Character;
	FTimerHandle Handle;
	GetWorld()->GetTimerManager().SetTimer(Handle, [WeakCharacter]()
	{
		if (AWDCharacter* Shooter = WeakCharacter.Get())
		{
			Shooter->StartFiring();
			Shooter->StopFiring();
		}
	}, ShootDelay, false);
}

void UWDCheatManager::WDFire(float Seconds)
{
	AWDCharacter* Character = GetLocalCharacter();
	if (!Character)
	{
		return;
	}
	Character->StartFiring();
	GetWorld()->GetTimerManager().SetTimer(FireReleaseTimer, FTimerDelegate::CreateWeakLambda(Character, [Character]() { Character->StopFiring(); }),
		FMath::Max(Seconds, 0.02f), false);
}

void UWDCheatManager::WDAutoShoot(float Seconds, float Interval)
{
	FTimerManager& Timers = GetWorld()->GetTimerManager();
	Timers.ClearTimer(AutoShootTimer);
	Timers.ClearTimer(AutoShootEndTimer);
	if (Seconds <= 0.f)
	{
		return;
	}
	// 한 발마다 돌아서고 ShootDelay 뒤 쏘므로 그보다 짧으면 겨냥이 겹친다
	Timers.SetTimer(AutoShootTimer, FTimerDelegate::CreateWeakLambda(this, [this]() { WDShoot(); }), FMath::Max(Interval, ShootDelay * 2.f), true);
	Timers.SetTimer(AutoShootEndTimer, FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		GetWorld()->GetTimerManager().ClearTimer(AutoShootTimer);
		UE_LOGF(LogMultiFPS, Log, "Cheat: auto shoot finished");
	}), Seconds, false);
	UE_LOGF(LogMultiFPS, Log, "Cheat: auto shoot for %.0f s every %.2f s", Seconds, Interval);
}

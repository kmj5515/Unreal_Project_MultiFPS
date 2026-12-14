// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/WDAssetPreloadSubsystem.h"
#include "Character/WDAgentDefinition.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "MultiFPS.h"
#include "Weapon/WDWeapon.h"

void UWDAssetPreloadSubsystem::Preload(const UObject* WorldContext, TArray<FSoftObjectPath> Paths)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	UWDAssetPreloadSubsystem* Self = World ? World->GetSubsystem<UWDAssetPreloadSubsystem>() : nullptr;
	if (!Self)
	{
		return;
	}
	Paths.RemoveAll([Self](const FSoftObjectPath& Path)
	{
		bool bAlreadyRequested = false;
		Self->Requested.Add(Path, &bAlreadyRequested);
		return Path.IsNull() || bAlreadyRequested;
	});
	if (Paths.IsEmpty())
	{
		return;
	}
	UE_LOGF(LogMultiFPS, Verbose, "Preloading %d assets (%d total)", Paths.Num(), Self->Requested.Num());
	if (TSharedPtr<FStreamableHandle> Handle = UAssetManager::GetStreamableManager().RequestAsyncLoad(MoveTemp(Paths)))
	{
		Self->Handles.Add(MoveTemp(Handle));
	}
}

void UWDAssetPreloadSubsystem::AddAgentAssets(const UWDAgentDefinition* Agent, TArray<FSoftObjectPath>& OutPaths)
{
	if (!Agent)
	{
		return;
	}
	for (const TSoftObjectPtr<USkeletalMesh>& Part : Agent->Appearance.BodyParts)
	{
		OutPaths.Add(Part.ToSoftObjectPath());
	}
	OutPaths.Add(Agent->Appearance.Headwear.ToSoftObjectPath());
	OutPaths.Add(Agent->Portrait.ToSoftObjectPath());
	for (const FWDAgentAbility& Ability : Agent->Abilities)
	{
		AddWeaponAssets(Ability.WeaponClass, OutPaths);
	}
}

void UWDAssetPreloadSubsystem::AddWeaponAssets(TSubclassOf<AWDWeapon> WeaponClass, TArray<FSoftObjectPath>& OutPaths)
{
	if (const AWDWeapon* Weapon = WeaponClass.GetDefaultObject())
	{
		OutPaths.Add(Weapon->Icon.ToSoftObjectPath());
	}
}

bool UWDAssetPreloadSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UWDAssetPreloadSubsystem::Deinitialize()
{
	for (const TSharedPtr<FStreamableHandle>& Handle : Handles)
	{
		Handle->ReleaseHandle();
	}
	Handles.Reset();
	Requested.Reset();
	Super::Deinitialize();
}

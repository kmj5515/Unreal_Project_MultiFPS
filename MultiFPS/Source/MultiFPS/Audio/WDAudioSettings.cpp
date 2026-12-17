// Copyright Epic Games, Inc. All Rights Reserved.

#include "Audio/WDAudioSettings.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"

void UWDAudioSettings::GetInterfaceSoundPaths(TArray<FSoftObjectPath>& OutPaths) const
{
	for (const TSoftObjectPtr<USoundBase>* Sound : { &ButtonPressSound, &ButtonHoverSound, &ConfirmSound, &BuySound, &BuyFailSound, &ChatSound })
	{
		if (!Sound->IsNull())
		{
			OutPaths.Add(Sound->ToSoftObjectPath());
		}
	}
}

void UWDAudioSettings::PlayInterfaceSound(const UObject* WorldContext, const TSoftObjectPtr<USoundBase>& Sound)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (Sound.IsNull() || !World || World->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	if (USoundBase* Loaded = Sound.LoadSynchronous())
	{
		UGameplayStatics::PlaySound2D(WorldContext, Loaded);
	}
}

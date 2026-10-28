// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameplayEffect.h"
#include "WDBlindedEffect.generated.h"

/**
 * Blinded by a flash for as long as the caller sets under DurationDataName: grants State.Blinded, which keeps a bot
 * from picking targets. A player's whited-out view is played apart, by AWDPlayerController::ClientFlashed.
 */
UCLASS()
class MULTIFPS_API UWDGameplayEffect_Blinded : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UWDGameplayEffect_Blinded();

	static const FName DurationDataName;
};

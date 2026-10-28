// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineBaseTypes.h"
#include "Engine/GameInstance.h"
#include "WDGameInstance.generated.h"

class UNetDriver;

/**
 * Keeps why the last connection or travel failed. The engine then goes back to the default map, the main menu,
 * which shows the reason to the player once (TakeLastError). Set as the engine's GameInstanceClass.
 */
UCLASS()
class MULTIFPS_API UWDGameInstance : public UGameInstance
{
	GENERATED_BODY()

public:
	virtual void Init() override;
	virtual void Shutdown() override;

	/** Why the last connection or travel failed, cleared by the call; empty when nothing failed. */
	FText TakeLastError();

	/** Remembers Error for the main menu to show. */
	void SetLastError(const FText& Error) { LastError = Error; }

private:
	/** The engine reports every game instance's failures (several run side by side in PIE); only this one's count. */
	bool IsOwnFailure(const UWorld* World, const UNetDriver* NetDriver) const;

	void HandleNetworkFailure(UWorld* World, UNetDriver* NetDriver, ENetworkFailure::Type FailureType, const FString& ErrorString);
	void HandleTravelFailure(UWorld* World, ETravelFailure::Type FailureType, const FString& ErrorString);

	FText LastError;
};

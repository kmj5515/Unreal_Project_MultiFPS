// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "Progression/WDProgressionTypes.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "WDProfileSubsystem.generated.h"

class AWDPlayerState;

DECLARE_MULTICAST_DELEGATE(FWDOnProfileChanged);

/** Where profiles are kept. The local one is a save game; a backend would take its place behind this. */
class IWDProfileStore
{
public:
	virtual ~IWDProfileStore() = default;

	/** The stored profile, or false when there is none yet. */
	virtual bool Load(FWDPlayerProfile& OutProfile) = 0;
	virtual void Save(const FWDPlayerProfile& Profile) = 0;
};

/** The local profile store's file. */
UCLASS()
class MULTIFPS_API UWDProfileSaveGame : public USaveGame
{
	GENERATED_BODY()

public:
	UPROPERTY()
	FWDPlayerProfile Profile;
};

/**
 * The local player's profile: name, experience and record. Loaded when the game starts and sent to every server
 * joined (AWDPlayerController). The server counts what the player earns in a match on their AWDPlayerState; as
 * that replicates, RecordMatchProgress adds what is new to the profile, so leaving early keeps what was earned.
 * Saved a few seconds after a change, at the end of a match and on quitting.
 */
UCLASS()
class MULTIFPS_API UWDProfileSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	static UWDProfileSubsystem* Get(const UObject* WorldContextObject);

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	const FWDPlayerProfile& GetProfile() const { return Profile; }
	int32 GetLevel() const { return WDProgression::GetLevel(Profile.Experience); }

	/** Sanitized; takes effect from the next game joined. */
	void SetDisplayName(const FString& Name);

	/** Owning client: adds what the server counted on PlayerState since the last call for it. */
	void RecordMatchProgress(const AWDPlayerState& PlayerState);

	/** Fires on every change to the profile. */
	FWDOnProfileChanged OnProfileChanged;

private:
	void Changed(bool bSaveNow);
	void SaveNow();

	TUniquePtr<IWDProfileStore> Store;
	FWDPlayerProfile Profile;

	/** What RecordMatchProgress has already added from RecordedState. */
	TWeakObjectPtr<const AWDPlayerState> RecordedState;
	FWDMatchProgress RecordedProgress;
	int32 RecordedKills = 0;
	int32 RecordedDeaths = 0;

	FTimerHandle SaveTimer;
};

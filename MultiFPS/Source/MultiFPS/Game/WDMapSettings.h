// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "WDMapSettings.generated.h"

class UWorld;

/** A map a match can be played on, as the lobby offers it. */
USTRUCT(BlueprintType)
struct FWDMatchMap
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Maps")
	TSoftObjectPtr<UWorld> Map;

	/** Shown in the lobby. */
	UPROPERTY(EditAnywhere, Category = "Maps")
	FText DisplayName;
};

/**
 * The maps the game moves between, under Project Settings > Game > MultiFPS Maps and saved to DefaultGame.ini:
 * the main menu, the lobby players gather in before a match, and the maps a match can be played on.
 * The transition map seamless travel passes through is the engine's (Maps & Modes > Transition Map).
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "MultiFPS Maps"))
class MULTIFPS_API UWDMapSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	/** Where the game starts and where leaving a lobby or match goes. */
	UPROPERTY(Config, EditAnywhere, Category = "Maps", meta = (AllowedTypes = "World"))
	TSoftObjectPtr<UWorld> MainMenuMap;

	/** Hosted from the main menu; the match starts from here and comes back here when it ends. */
	UPROPERTY(Config, EditAnywhere, Category = "Maps", meta = (AllowedTypes = "World"))
	TSoftObjectPtr<UWorld> LobbyMap;

	/** The maps the host can pick in the lobby, the first one picked to begin with. */
	UPROPERTY(Config, EditAnywhere, Category = "Maps")
	TArray<FWDMatchMap> MatchMaps;

	/** Players a hosted game takes, the host included: two teams of AWDGameMode::MaxTeamSize. */
	UPROPERTY(Config, EditAnywhere, Category = "Lobby", meta = (ClampMin = "1"))
	int32 MaxPlayers = 10;

	/** Port a hosted game listens on and joining connects to when none is given. */
	UPROPERTY(Config, EditAnywhere, Category = "Lobby", meta = (ClampMin = "1", ClampMax = "65535"))
	int32 Port = 7777;

	/** The package name of a map, e.g. "/Game/Maps/L_Lobby", for travel URLs; empty when unset. */
	static FString GetMapName(const TSoftObjectPtr<UWorld>& Map) { return Map.IsNull() ? FString() : Map.ToSoftObjectPath().GetLongPackageName(); }
};

// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "WDDownedRegistry.generated.h"

class AWDCharacter;

DECLARE_MULTICAST_DELEGATE(FWDOnDownedCharactersChanged);

/**
 * The characters in this world that are downed and not yet dead, kept on every machine as their downed state
 * replicates. Lets the revive search and the HUD look at the few downed characters instead of querying the world.
 */
UCLASS()
class MULTIFPS_API UWDDownedRegistry : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	/** Called by AWDCharacter whenever it goes down, gets up, dies or leaves the world. */
	void SetDowned(AWDCharacter* Character, bool bDowned);

	/** Entries are weak; skip any that are no longer valid. */
	const TArray<TWeakObjectPtr<AWDCharacter>>& GetDownedCharacters() const { return DownedCharacters; }

	/** A character was added to or removed from GetDownedCharacters. */
	FWDOnDownedCharactersChanged OnDownedCharactersChanged;

private:
	TArray<TWeakObjectPtr<AWDCharacter>> DownedCharacters;
};

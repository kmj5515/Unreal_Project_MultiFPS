// Copyright Epic Games, Inc. All Rights Reserved.

#include "Character/WDDownedRegistry.h"
#include "Character/WDCharacter.h"

void UWDDownedRegistry::SetDowned(AWDCharacter* Character, bool bDowned)
{
	const bool bWasListed = DownedCharacters.Contains(Character);
	DownedCharacters.RemoveAll([Character](const TWeakObjectPtr<AWDCharacter>& Entry)
	{
		return !Entry.IsValid() || Entry.Get() == Character;
	});
	const bool bListed = bDowned && Character;
	if (bListed)
	{
		DownedCharacters.Add(Character);
	}

	if (bListed != bWasListed)
	{
		OnDownedCharactersChanged.Broadcast();
	}
}

// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CheatManager.h"
#include "WDCheatManager.generated.h"

class AWDCharacter;

/**
 * Console commands for testing, available where cheats are (PIE and development builds). They change server state
 * directly, so they work in standalone and on a listen server's own player, not from a remote client.
 */
UCLASS()
class MULTIFPS_API UWDCheatManager : public UCheatManager
{
	GENERATED_BODY()

public:
	/** Damages the local player's character as a weapon would: enough downs it, more while downed kills it. */
	UFUNCTION(Exec)
	void WDDamageSelf(float Amount = 1000.f);

	/** Downs the nearest living teammate, so bots can be watched reviving them. */
	UFUNCTION(Exec)
	void WDDownTeammate();

	/** Adds Amount to the local player's balance; negative takes it away. */
	UFUNCTION(Exec)
	void WDAddMoney(int32 Amount);

	/** Adds Amount experience to the local player's match, as earning it would. */
	UFUNCTION(Exec)
	void WDAddExperience(int32 Amount);

	/** Ends the match with Team (0-based) winning; -1 for a draw. */
	UFUNCTION(Exec)
	void WDEndMatch(int32 Team = 0);

	/** Moves the local player to team Number, from 1, however uneven that leaves the teams, to test balancing. Server only. */
	UFUNCTION(Exec)
	void WDForceTeam(int32 Number);

	/**
	 * Turns the local player to the nearest enemy in sight and fires one shot of the held weapon, as the fire input
	 * does. Only input, so it works on a client too, for testing hits without a mouse. With TargetName, only enemies
	 * whose name contains it. With none in sight it fires where the player looks, as for using an ability.
	 */
	UFUNCTION(Exec)
	void WDShoot(const FString& TargetName = TEXT(""));

	/**
	 * Gives the local player the catalog weapon whose class name contains Name, e.g. Shotgun, in place of
	 * what its slot holds, and holds it. Server only.
	 */
	UFUNCTION(Exec)
	void WDGiveWeapon(const FString& Name);

	/** Fills every ability of the local player's soldier to the most charges it carries. Server only. */
	UFUNCTION(Exec)
	void WDFillAbilities();

	/**
	 * Makes the local player play the agent whose name or asset name contains Name, e.g. Volt or Entry, at once and
	 * with every ability full, whatever the phase and the team's picks. Server only.
	 */
	UFUNCTION(Exec)
	void WDAgent(const FString& Name);

	/** Hands the round's bomb to the local player, wherever it is. Server only. */
	UFUNCTION(Exec)
	void WDGiveBomb();

	/** Moves the local player to the middle of the bomb site named Name, or the first one. Server only. */
	UFUNCTION(Exec)
	void WDGoToBombSite(const FString& Name = TEXT(""));

	/** Starts planting or defusing, whichever can be done here, and keeps on until done. Server only. */
	UFUNCTION(Exec)
	void WDBombAction();

	/**
	 * Has every bot take out what slot Slot holds (0-7, as SelectSlot) and, with bUse, use it once, to watch how others
	 * see it held and used; where it cannot be used, as in the buy phase, only the use's effects play. They keep
	 * thinking, so they may put it away again. Listen server or standalone, where the effects show.
	 */
	UFUNCTION(Exec)
	void WDBotsHold(int32 Slot, bool bUse = false);

	/** Turns the local player to the living character whose name or player name contains Name, friend or foe; the nearest without one. */
	UFUNCTION(Exec)
	void WDLookAt(const FString& Name = TEXT(""));

private:
	AWDCharacter* GetLocalCharacter() const;
	/** False on a client, where the server's state cannot be changed from here. */
	bool HasServerAuthority() const;
	static void ApplyDamage(AWDCharacter& Target, float Amount);
};

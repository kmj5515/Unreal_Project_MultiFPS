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

	/** Picks the local player's first squadmate to spawn beside, as clicking them on the deploy map does. */
	UFUNCTION(Exec)
	void WDPickSquadSpawn();

	/** Picks the active zone to spawn around, as clicking it on the deploy map does; only while the team holds it. */
	UFUNCTION(Exec)
	void WDPickZoneSpawn();

	/** Moves the local player to team Number, from 1, however uneven that leaves the teams, to test balancing. Server only. */
	UFUNCTION(Exec)
	void WDForceTeam(int32 Number);

	/**
	 * Turns the local player to the nearest enemy in sight and fires one shot of the held weapon, as the fire input
	 * does. Only input, so it works on a client too, for testing hits without a mouse. "vehicle" aims at the nearest
	 * vehicle in sight instead, of any team, and "destructible" at the nearest unbroken destructible; any other word at the
	 * nearest unbroken destructible whose name contains it, e.g. GreatWall.
	 */
	UFUNCTION(Exec)
	void WDShoot(const FString& TargetKind = TEXT(""));

	/**
	 * Gives the local player the catalog weapon whose class name contains Name, e.g. RocketLauncher, in place of
	 * what its slot holds, and holds it. Server only.
	 */
	UFUNCTION(Exec)
	void WDGiveWeapon(const FString& Name);

private:
	AWDCharacter* GetLocalCharacter() const;
	/** False on a client, where the server's state cannot be changed from here. */
	bool HasServerAuthority() const;
	static void ApplyDamage(AWDCharacter& Target, float Amount);
};

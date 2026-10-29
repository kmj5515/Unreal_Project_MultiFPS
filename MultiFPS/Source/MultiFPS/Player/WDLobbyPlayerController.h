// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "WDLobbyPlayerController.generated.h"

/** A player in the lobby: passes their lobby screen's requests to AWDLobbyGameMode, which decides. */
UCLASS()
class MULTIFPS_API AWDLobbyPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	/** Leader only. */
	UFUNCTION(Server, Reliable)
	void ServerSelectMap(int32 Index);

	/** Leader only; bots take the places nobody has. */
	UFUNCTION(Server, Reliable)
	void ServerStartMatch();

	/** The name of this player's profile (UWDProfileSubsystem). Ignored when empty. */
	UFUNCTION(Server, Reliable)
	void ServerSetPlayerName(const FString& Name);

protected:
	virtual void BeginPlay() override;
	virtual void OnRep_PlayerState() override;

private:
	/** Local: hands the server the profile's name once the PlayerState is there. */
	void SendProfileName();
	bool bSentProfileName = false;
};

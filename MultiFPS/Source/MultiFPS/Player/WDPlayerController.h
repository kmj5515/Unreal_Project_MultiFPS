// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "Game/WDEconomyTypes.h"
#include "Game/WDGameState.h"
#include "Game/WDKillfeedEntry.h"
#include "WDPlayerController.generated.h"

class AWDCharacter;
class APlayerStart;
class AWDPlayerState;
class AWDWeapon;
class UWDAgentDefinition;
class UWDChatComponent;
class UWDPingComponent;
class UWDPlayerInputConfig;

DECLARE_MULTICAST_DELEGATE_OneParam(FWDOnKillfeedEntry, const FWDKillfeedEntry& /*Entry*/);
DECLARE_MULTICAST_DELEGATE_TwoParams(FWDOnDamageTaken, const FVector& /*SourceLocation*/, float /*Damage*/);
DECLARE_MULTICAST_DELEGATE_OneParam(FWDOnHitConfirmed, bool /*bKilled*/);
DECLARE_MULTICAST_DELEGATE_OneParam(FWDOnScoreboardRequested, bool /*bVisible*/);
DECLARE_MULTICAST_DELEGATE(FWDOnShopRequested);
DECLARE_MULTICAST_DELEGATE(FWDOnMapRequested);
DECLARE_MULTICAST_DELEGATE(FWDOnGameMenuRequested);
DECLARE_MULTICAST_DELEGATE(FWDOnChatRequested);
DECLARE_MULTICAST_DELEGATE(FWDOnDebugStatsToggled);
DECLARE_MULTICAST_DELEGATE(FWDOnKeyBindingsChanged);
DECLARE_MULTICAST_DELEGATE_ThreeParams(FWDOnRewardReceived, EWDRewardReason /*Reason*/, int32 /*Amount*/, int32 /*Experience*/);
DECLARE_MULTICAST_DELEGATE(FWDOnSpectateChanged);
DECLARE_MULTICAST_DELEGATE_TwoParams(FWDOnTeamChangeResult, EWDTeamChangeResult /*Result*/, int32 /*Team*/);
DECLARE_MULTICAST_DELEGATE_OneParam(FWDOnNotice, const FText& /*Message*/);

/**
 * Handles input that works whatever the player is controlling: the scoreboard (Tab), the shop
 * key (B), the loadout screen (L), the map (M), pings (middle mouse), the chat box (Enter), the debug stats (F3) and
 * the number keys 1-4, which pick a weapon slot.
 *
 * While dead the player watches living teammates until the next round (CycleSpectate). The server picks whom to
 * watch, moves on when that teammate dies or leaves, and stops on respawn; the watched pawn's location counts as this
 * player's view for replication, so the teammate and what is around them reach this player however far away they are.
 */
UCLASS()
class MULTIFPS_API AWDPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	AWDPlayerController();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void GetPlayerViewPoint(FVector& OutLocation, FRotator& OutRotation) const override;

	/** Local: while dead, watches the next teammate (Direction 1) or the previous one (-1). */
	void CycleSpectate(int32 Direction) { ServerCycleSpectate(Direction); }

	/** Console command doing what the fire (1) or aim (-1) key does while dead. */
	UFUNCTION(Exec)
	void Spectate(int32 Direction = 1) { CycleSpectate(Direction); }

	/** The teammate this dead player watches, or null. */
	AWDPlayerState* GetSpectatedPlayer() const { return SpectatedPlayer; }
	/** The pawn of the watched teammate, once it has reached this machine. */
	APawn* GetSpectatedPawn() const;

	/** Server: this player died; starts watching a living teammate, if any. */
	void BeginSpectating();

	/** Server: the watched teammate died or left; moves on to the next one, or back to this player's own body. */
	void HandleSpectatedPlayerLost();

	/** Local: the watched teammate changed. */
	FWDOnSpectateChanged OnSpectateChanged;

	/** Pings for the team (UWDPingComponent). */
	UWDPingComponent* GetPingComponent() const { return PingComponent; }

	/** Text chat (UWDChatComponent). */
	UWDChatComponent* GetChatComponent() const { return ChatComponent; }

	/** Console commands sending Text to everyone or the team. Quote text with spaces. */
	UFUNCTION(Exec)
	void ChatAll(const FString& Text);
	UFUNCTION(Exec)
	void ChatTeam(const FString& Text);

	/** Console command doing what the debug stats key does. */
	UFUNCTION(Exec)
	void ToggleDebugStats() { Input_ToggleDebugStats(); }

	/** Console command doing what the ping key does. */
	UFUNCTION(Exec)
	void PlacePing() { Input_Ping(); }

	/** Console command doing what the key of Slot (an EWDWeaponSlot) does. */
	UFUNCTION(Exec)
	void SelectSlot(int32 Slot) { Input_SlotKey(Slot); }

	/** Console command showing the game in Culture, e.g. "ko", from now on; with none, lists the languages there are. */
	UFUNCTION(Exec)
	void Language(const FString& Culture = TEXT(""));

	/** Buys a new WeaponClass for this player's soldier (AWDGameMode::BuyWeapon); a failure comes back as a notice. */
	UFUNCTION(Server, Reliable)
	void ServerBuyWeapon(TSubclassOf<AWDWeapon> WeaponClass);

	/** Sells back the weapon in Slot (an EWDWeaponSlot) bought this buy phase (AWDGameMode::SellWeapon). */
	UFUNCTION(Server, Reliable)
	void ServerSellWeapon(uint8 Slot);

	/** Buys the catalog's Armors[Index] for this player's soldier (AWDGameMode::BuyArmor). */
	UFUNCTION(Server, Reliable)
	void ServerBuyArmor(uint8 Index);

	/** Sells back the armor bought this buy phase (AWDGameMode::SellArmor). */
	UFUNCTION(Server, Reliable)
	void ServerSellArmor();

	/** Picks Agent for this player in the agent select phase, if the team leaves it free (AWDGameMode::ChooseAgent). */
	UFUNCTION(Server, Reliable)
	void ServerChooseAgent(const UWDAgentDefinition* Agent);

	/** A purchase or sale did not go through, and why. */
	UFUNCTION(Client, Reliable)
	void ClientBuyFailed(EWDBuyResult Result);

	/**
	 * Starts planting the bomb (bPlant: the fire input with the bomb out) or defusing it (the use key), if this
	 * player's soldier can now.
	 */
	UFUNCTION(Server, Reliable)
	void ServerStartBombAction(bool bPlant);

	/** The key came up: stops planting or defusing. */
	UFUNCTION(Server, Reliable)
	void ServerStopBombAction();

	/** Drops the weapon or bomb in this player's soldier's hands. */
	UFUNCTION(Server, Reliable)
	void ServerDropHeld();

	/**
	 * The name and experience of this player's profile (UWDProfileSubsystem), kept on their machine. Sent once on
	 * joining; the server goes on from there. An empty name keeps the one the player has.
	 */
	UFUNCTION(Server, Reliable)
	void ServerSetProfile(const FString& Name, int32 Experience);

	/** Console command moving this player to team Number, from 1 (Alpha). */
	UFUNCTION(Exec)
	void ChangeTeam(int32 Number) { ServerRequestTeamChange(static_cast<uint8>(FMath::Clamp(Number - 1, 0, 255))); }

	/** Asks the game mode to move this player to Team; the answer comes back through ClientTeamChangeResult. */
	UFUNCTION(Server, Reliable)
	void ServerRequestTeamChange(uint8 Team);

	/** How this player's team change went, or that the server moved them to even the teams (Balanced). */
	UFUNCTION(Client, Reliable)
	void ClientTeamChangeResult(EWDTeamChangeResult Result, uint8 Team);

	/** What a team change result means to the player; Team is the team asked for or moved to. */
	static FText DescribeTeamChange(EWDTeamChangeResult Result, int32 Team);

	/** Console command voting for this player's team to give the match up (AWDGameMode::VoteSurrender). */
	UFUNCTION(Exec)
	void Surrender() { ServerVoteSurrender(); }

	UFUNCTION(Server, Reliable)
	void ServerVoteSurrender();

	/** The team's surrender vote has Votes of the Needed; 0 Needed when it ran out. */
	UFUNCTION(Client, Reliable)
	void ClientSurrenderVote(uint8 Votes, uint8 Needed);

	/** Local: shows Message on the HUD for a few seconds. */
	void ShowNotice(const FText& Message) { OnNotice.Broadcast(Message); }

	/** Local: the profile went from OldLevel to NewLevel; tells the player. */
	void NotifyLevelUp(int32 OldLevel, int32 NewLevel);

	UFUNCTION(Server, Reliable)
	void ServerCycleSpectate(int32 Direction);

	/** Someone died; shown in the killfeed. */
	UFUNCTION(Client, Reliable)
	void ClientAddKillfeedEntry(const FWDKillfeedEntry& Entry);

	/** This player took damage from SourceLocation. */
	UFUNCTION(Client, Unreliable)
	void ClientReceivedDamage(FVector_NetQuantize SourceLocation, float Damage);

	/**
	 * A flash blinded this player for Duration: the view goes white and the sound out, then both come back over the
	 * last part. A shorter flash during a longer one changes nothing.
	 */
	UFUNCTION(Client, Reliable)
	void ClientFlashed(float Duration);

	/** This player's attack hurt someone else, or killed them. */
	UFUNCTION(Client, Unreliable)
	void ClientConfirmedHit(bool bKilled);

	/** This player was paid Amount and earned Experience; the balance itself arrives with the PlayerState. */
	UFUNCTION(Client, Unreliable)
	void ClientReceivedReward(EWDRewardReason Reason, int32 Amount, int32 Experience);

	/** Local events the HUD listens to. The RPCs above arrive here; nothing on the server for remote players. */
	FWDOnKillfeedEntry OnKillfeedEntry;
	/** SourceLocation is where the damage came from, in the world. */
	FWDOnDamageTaken OnDamageTaken;
	/** This player's shot or grenade hurt someone. */
	FWDOnHitConfirmed OnHitConfirmed;
	/** The scoreboard key was pressed or released. */
	FWDOnScoreboardRequested OnScoreboardRequested;
	/** The shop key was pressed. Not while a menu has game input off; the menu handles the key itself then. */
	FWDOnShopRequested OnShopRequested;
	FWDOnRewardReceived OnRewardReceived;
	/** The map key was pressed. Not while a menu has game input off; the menu handles the key itself then. */
	FWDOnMapRequested OnMapRequested;
	/** The menu key was pressed. Not while a menu has game input off; the menu handles the key itself then. */
	FWDOnGameMenuRequested OnGameMenuRequested;
	/** The chat key was pressed. Not while a menu has game input off. */
	FWDOnChatRequested OnChatRequested;
	/** Local: the debug stats were shown or hidden (UWDGameUserSettings::IsDebugStatsShown). */
	FWDOnDebugStatsToggled OnDebugStatsToggled;
	/** Local: the keys in effect changed, as the player rebound one or a mapping context came or went. Key hints refresh on it. */
	FWDOnKeyBindingsChanged OnKeyBindingsChanged;
	FWDOnTeamChangeResult OnTeamChangeResult;
	/** A short message for the player, shown on the HUD (ShowNotice). */
	FWDOnNotice OnNotice;

	/** The input config this local controller set up; null before input is set up or when none is. */
	const UWDPlayerInputConfig* GetInputConfig() const { return LoadedInputConfig; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void SetupInputComponent() override;
	virtual void OnPossess(APawn* InPawn) override;
	/** Client: the team may have arrived on the PlayerState before the PlayerState reached this controller. */
	virtual void OnRep_PlayerState() override;

	/** Loads the input config on first use; null when none is set up. */
	UWDPlayerInputConfig* LoadInputConfig();

	void Input_SlotKey(int32 Slot);
	void Input_ShowScoreboard();
	void Input_HideScoreboard();
	void Input_ToggleShop();
	void Input_StartUse();
	void Input_Drop();
	void Input_StopUse();
	void Input_ToggleMap();
	void Input_ToggleGameMenu();
	void Input_Ping();
	void Input_OpenChat();
	void Input_ToggleDebugStats();

	UFUNCTION()
	void HandleControlMappingsRebuilt();

	/** Local: hands the server this machine's profile, once the PlayerState is there. */
	void SendProfile();
	bool bSentProfile = false;

	UPROPERTY(VisibleAnywhere, Category = "Ping")
	TObjectPtr<UWDPingComponent> PingComponent;

	UPROPERTY(VisibleAnywhere, Category = "Chat")
	TObjectPtr<UWDChatComponent> ChatComponent;

	/** Overrides the project's player input (UWDInputSettings::PlayerInput) when set. */
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TSoftObjectPtr<UWDPlayerInputConfig> InputConfig;

	/** InputConfig once loaded by a local controller. */
	UPROPERTY(Transient)
	TObjectPtr<UWDPlayerInputConfig> LoadedInputConfig;

private:
	/** Server: dead, or not spawned yet. */
	bool IsOutOfPlay() const;
	/** Server: a living teammate to watch after From in Direction; null when there is none. Never Excluded. */
	AWDPlayerState* FindSpectateTarget(const AWDPlayerState* From, int32 Direction, const AWDPlayerState* Excluded = nullptr) const;
	void SetSpectatedPlayer(AWDPlayerState* NewSpectatedPlayer);

	UFUNCTION()
	void OnRep_SpectatedPlayer();

	/** Server: the character this player controls on foot, kept while a vehicle is possessed instead. */
	TWeakObjectPtr<AWDCharacter> OwnedCharacter;

	UPROPERTY(ReplicatedUsing = OnRep_SpectatedPlayer)
	TObjectPtr<AWDPlayerState> SpectatedPlayer;

	/** When the current flash wears off, on this machine. */
	double FlashEndTime = 0.0;
	FTimerHandle FlashRecoverTimer;
};

// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "Game/WDEconomyTypes.h"
#include "Game/WDGameState.h"
#include "Game/WDKillfeedEntry.h"
#include "Game/WDVehicleShopTypes.h"
#include "Squad/WDSquadTypes.h"
#include "WDPlayerController.generated.h"

class AWDCharacter;
class APlayerStart;
class AWDPlayerState;
class AWDWeapon;
class UWDChatComponent;
class UWDPingComponent;
class UWDPlayerInputConfig;
class UWDVehicleSeatComponent;

DECLARE_MULTICAST_DELEGATE_OneParam(FWDOnKillfeedEntry, const FWDKillfeedEntry& /*Entry*/);
DECLARE_MULTICAST_DELEGATE_TwoParams(FWDOnDamageTaken, const FVector& /*SourceLocation*/, float /*Damage*/);
DECLARE_MULTICAST_DELEGATE_OneParam(FWDOnHitConfirmed, bool /*bKilled*/);
DECLARE_MULTICAST_DELEGATE_OneParam(FWDOnScoreboardRequested, bool /*bVisible*/);
DECLARE_MULTICAST_DELEGATE(FWDOnShopRequested);
DECLARE_MULTICAST_DELEGATE(FWDOnSquadMenuRequested);
DECLARE_MULTICAST_DELEGATE(FWDOnLoadoutRequested);
DECLARE_MULTICAST_DELEGATE(FWDOnMapRequested);
DECLARE_MULTICAST_DELEGATE(FWDOnGameMenuRequested);
DECLARE_MULTICAST_DELEGATE(FWDOnChatRequested);
DECLARE_MULTICAST_DELEGATE(FWDOnDebugStatsToggled);
DECLARE_MULTICAST_DELEGATE(FWDOnKeyBindingsChanged);
DECLARE_MULTICAST_DELEGATE_TwoParams(FWDOnLoadoutCharged, int32 /*Price*/, bool /*bFellBack*/);
DECLARE_MULTICAST_DELEGATE_OneParam(FWDOnSquadResult, EWDSquadResult /*Result*/);
DECLARE_MULTICAST_DELEGATE_ThreeParams(FWDOnRewardReceived, EWDRewardReason /*Reason*/, int32 /*Amount*/, int32 /*Experience*/);
DECLARE_MULTICAST_DELEGATE_TwoParams(FWDOnVehiclePurchaseResult, int32 /*ItemIndex*/, EWDVehiclePurchaseResult /*Result*/);
DECLARE_MULTICAST_DELEGATE(FWDOnDeployStateChanged);
DECLARE_MULTICAST_DELEGATE_TwoParams(FWDOnTeamChangeResult, EWDTeamChangeResult /*Result*/, int32 /*Team*/);
DECLARE_MULTICAST_DELEGATE_OneParam(FWDOnNotice, const FText& /*Message*/);

/**
 * Handles input that works whatever the player is controlling: entering and leaving vehicles and reviving teammates (F), the scoreboard (Tab),
 * the vehicle shop (B), the squad menu (P), the loadout screen (L), the map (M), pings (middle mouse), the chat box (Enter), the debug stats (F3) and the number keys 1-6, which pick a weapon slot on foot and a seat in a vehicle. Remembers the player's character while the player drives a vehicle pawn.
 *
 * While dead the player deploys when they choose to, once the respawn delay is over (RequestDeploy), and can watch
 * living teammates in the meantime, squadmates first (CycleSpectate). The server picks whom to watch, moves on when
 * that teammate dies or leaves, and stops on respawn; the watched pawn's location counts as this player's view for
 * replication, so the teammate and what is around them reach this player however far away they are.
 */
UCLASS()
class MULTIFPS_API AWDPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	AWDPlayerController();

	virtual void PawnLeavingGame() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void GetPlayerViewPoint(FVector& OutLocation, FRotator& OutRotation) const override;

	/** Local: while dead, watches the next teammate (Direction 1) or the previous one (-1). */
	void CycleSpectate(int32 Direction) { ServerCycleSpectate(Direction); }

	/** Local: respawns as soon as the respawn delay is over. */
	void RequestDeploy() { ServerRequestDeploy(); }

	/** Console commands doing what the fire (1) or aim (-1) key and the jump key do while dead. */
	UFUNCTION(Exec)
	void Spectate(int32 Direction = 1) { CycleSpectate(Direction); }

	UFUNCTION(Exec)
	void Deploy() { RequestDeploy(); }

	/** The teammate this dead player watches, or null. */
	AWDPlayerState* GetSpectatedPlayer() const { return SpectatedPlayer; }
	/** The pawn of the watched teammate, once it has reached this machine. */
	APawn* GetSpectatedPawn() const;

	/** This dead player asked to deploy and waits for the respawn delay. */
	bool HasRequestedDeploy() const { return bDeployRequested; }

	/** Server: the watched teammate died or left; moves on to the next one, or back to this player's own body. */
	void HandleSpectatedPlayerLost();

	/** Local: the watched teammate or the deploy request changed. */
	FWDOnDeployStateChanged OnDeployStateChanged;

	/** Pings for the team (UWDPingComponent). */
	UWDPingComponent* GetPingComponent() const { return PingComponent; }

	/** Text chat (UWDChatComponent). */
	UWDChatComponent* GetChatComponent() const { return ChatComponent; }

	/** Console commands sending Text to everyone, the team or the squad. Quote text with spaces. */
	UFUNCTION(Exec)
	void ChatAll(const FString& Text);
	UFUNCTION(Exec)
	void ChatTeam(const FString& Text);
	UFUNCTION(Exec)
	void ChatSquad(const FString& Text);

	/** Console command doing what the debug stats key does. */
	UFUNCTION(Exec)
	void ToggleDebugStats() { Input_ToggleDebugStats(); }

	/** Console command doing what the ping key does. */
	UFUNCTION(Exec)
	void PlacePing() { Input_Ping(); }

	/** Console command doing what number key Slot does. */
	UFUNCTION(Exec)
	void SelectSlot(int32 Slot) { Input_SlotKey(Slot); }

	/** Console command showing the game in Culture, e.g. "ko", from now on; with none, lists the languages there are. */
	UFUNCTION(Exec)
	void Language(const FString& Culture = TEXT(""));

	/** Console command buying vehicle catalog item ItemIndex. */
	UFUNCTION(Exec)
	void BuyVehicle(int32 ItemIndex) { ServerPurchaseVehicle(ItemIndex); }

	/** Asks the game mode to sell this player catalog item ItemIndex; the answer comes back through ClientVehiclePurchaseResult. */
	UFUNCTION(Server, Reliable)
	void ServerPurchaseVehicle(int32 ItemIndex);

	/** How this player's purchase of ItemIndex went. */
	UFUNCTION(Client, Reliable)
	void ClientVehiclePurchaseResult(int32 ItemIndex, EWDVehiclePurchaseResult Result);

	/**
	 * The weapons to buy at the next spawn, one per slot; empty for the default loadout. Ignored unless every
	 * weapon is in the weapon catalog and no two share a slot.
	 */
	UFUNCTION(Server, Reliable)
	void ServerSetLoadout(const TArray<TSubclassOf<AWDWeapon>>& Weapons);

	/**
	 * The name and experience of this player's profile (UWDProfileSubsystem), kept on their machine. Sent once on
	 * joining; the server goes on from there. An empty name keeps the one the player has.
	 */
	UFUNCTION(Server, Reliable)
	void ServerSetProfile(const FString& Name, int32 Experience);

	/** The team spawn to respawn at; null for any. Ignored unless Start is one of this player's team's. */
	UFUNCTION(Server, Reliable)
	void ServerSelectSpawn(APlayerStart* Start);

	/** The squadmate to respawn beside. Ignored unless they are in this player's squad. */
	UFUNCTION(Server, Reliable)
	void ServerSelectSquadSpawn(AWDPlayerState* Squadmate);

	/** Respawn around the active zone while this player's team holds it. Ignored unless the team holds it now. */
	UFUNCTION(Server, Reliable)
	void ServerSelectZoneSpawn();

	/** This player spawned with their loadout for Price, or with the default one because they could not pay. */
	UFUNCTION(Client, Reliable)
	void ClientLoadoutCharged(int32 Price, bool bFellBack);

	/** Console command making a squad led by this player. */
	UFUNCTION(Exec)
	void CreateSquad() { ServerCreateSquad(); }

	/** Console command joining the Number-th squad of this player's team, from 1 in name order. */
	UFUNCTION(Exec)
	void JoinSquad(int32 Number);

	/** Console command leaving this player's squad. */
	UFUNCTION(Exec)
	void LeaveSquad() { ServerLeaveSquad(); }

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

	/** Local: shows Message on the HUD for a few seconds. */
	void ShowNotice(const FText& Message) { OnNotice.Broadcast(Message); }

	/** Local: the profile went from OldLevel to NewLevel; tells the player, with the weapons it unlocked. */
	void NotifyLevelUp(int32 OldLevel, int32 NewLevel);

	/** Squad requests, decided by the squad component on the server. The answer comes back through ClientSquadResult. */
	UFUNCTION(Server, Reliable)
	void ServerCreateSquad();
	UFUNCTION(Server, Reliable)
	void ServerJoinSquad(int32 SquadId);
	UFUNCTION(Server, Reliable)
	void ServerLeaveSquad();
	UFUNCTION(Server, Reliable)
	void ServerKickSquadMember(AWDPlayerState* Member);
	UFUNCTION(Server, Reliable)
	void ServerPromoteSquadMember(AWDPlayerState* Member);
	UFUNCTION(Server, Reliable)
	void ServerSetSquadLocked(bool bLocked);

	/** How this player's last squad request went. */
	UFUNCTION(Client, Reliable)
	void ClientSquadResult(EWDSquadResult Result);

	UFUNCTION(Server, Reliable)
	void ServerCycleSpectate(int32 Direction);

	UFUNCTION(Server, Reliable)
	void ServerRequestDeploy();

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
	/** The squad key was pressed. Not while a menu has game input off; the menu handles the key itself then. */
	FWDOnSquadMenuRequested OnSquadMenuRequested;
	FWDOnSquadResult OnSquadResult;
	FWDOnRewardReceived OnRewardReceived;
	FWDOnVehiclePurchaseResult OnVehiclePurchaseResult;
	/** The loadout key was pressed. Not while a menu has game input off; the menu handles the key itself then. */
	FWDOnLoadoutRequested OnLoadoutRequested;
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
	FWDOnLoadoutCharged OnLoadoutCharged;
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

	void Input_Interact();
	void Input_StopInteract();
	void Input_SlotKey(int32 Slot);
	void Input_ShowScoreboard();
	void Input_HideScoreboard();
	void Input_ToggleShop();
	void Input_ToggleLoadout();
	void Input_ToggleMap();
	void Input_ToggleGameMenu();
	void Input_Ping();
	void Input_OpenChat();
	void Input_ToggleDebugStats();

	UFUNCTION()
	void HandleControlMappingsRebuilt();

	/** Local: hands the server this machine's profile and the loadout it saved last, once the PlayerState is there. */
	void SendSavedLoadout();
	bool bSentSavedLoadout = false;
	void Input_ToggleSquadMenu();

	/** Gives up while downed, leaves the current vehicle, or starts reviving the closest downed teammate or else enters the closest vehicle with a free seat. */
	UFUNCTION(Server, Reliable)
	void ServerInteract();

	/** Interact released; ends a revive in progress. */
	UFUNCTION(Server, Reliable)
	void ServerStopInteract();

	UFUNCTION(Server, Reliable)
	void ServerSwitchSeat(int32 SeatIndex);

	/** Closest vehicle with a free seat whose collision is within VehicleEnterRange of OnFootCharacter. */
	UWDVehicleSeatComponent* FindVehicleToEnter(const AWDCharacter* OnFootCharacter) const;

	UPROPERTY(EditDefaultsOnly, Category = "Vehicle", meta = (ClampMin = "0", Units = "cm"))
	float VehicleEnterRange = 300.f;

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
	bool IsWaitingToDeploy() const;
	/** Server: a living teammate to watch after From in Direction, squadmates first; null when there is none. Never Excluded. */
	AWDPlayerState* FindSpectateTarget(const AWDPlayerState* From, int32 Direction, const AWDPlayerState* Excluded = nullptr) const;
	void SetSpectatedPlayer(AWDPlayerState* NewSpectatedPlayer);
	void SetDeployRequested(bool bRequested);

	UFUNCTION()
	void OnRep_DeployState();

	/** Server: the character this player controls on foot, kept while a vehicle is possessed instead. */
	TWeakObjectPtr<AWDCharacter> OwnedCharacter;

	UPROPERTY(ReplicatedUsing = OnRep_DeployState)
	TObjectPtr<AWDPlayerState> SpectatedPlayer;

	UPROPERTY(ReplicatedUsing = OnRep_DeployState)
	bool bDeployRequested = false;

	/** When the current flash wears off, on this machine. */
	double FlashEndTime = 0.0;
	FTimerHandle FlashRecoverTimer;
};

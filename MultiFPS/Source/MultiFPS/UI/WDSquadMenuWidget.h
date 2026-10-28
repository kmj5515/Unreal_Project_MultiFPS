// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "GenericTeamAgentInterface.h"
#include "Squad/WDSquadTypes.h"
#include "UI/WDMenuWidget.h"
#include "WDSquadMenuWidget.generated.h"

class AWDGameState;
enum class EWDTeamChangeResult : uint8;
class AWDPlayerController;
class AWDPlayerState;
class UButton;
class UPanelWidget;
class UTextBlock;
class UWDSquadComponent;

DECLARE_DELEGATE_OneParam(FWDOnSquadMemberClicked, AWDPlayerState* /*Member*/);
DECLARE_DELEGATE_OneParam(FWDOnSquadJoinClicked, int32 /*SquadId*/);
DECLARE_DELEGATE_OneParam(FWDOnTeamClicked, int32 /*Team*/);

/**
 * A team in the squad menu's team row: its name and players, the local player's own team marked. Clicking it asks to
 * move there. Created and kept up to date by UWDSquadMenuWidget.
 *
 * Without a designer layout the widget builds a default one in code. A Blueprint subclass can supply its own
 * layout instead and bind any of the BindWidgetOptional widgets by name.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDTeamButtonWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** Players counts players only, not the bots that fill the team. bAllowed says whether the local player may move there. */
	void SetTeam(int32 InTeam, int32 Players, bool bOwnTeam, bool bAllowed);

	FWDOnTeamClicked OnClicked;

protected:
	virtual void NativeOnInitialized() override;

	UPROPERTY(BlueprintReadOnly, Category = "Squad", meta = (BindWidgetOptional))
	TObjectPtr<UButton> TeamButton;

	UPROPERTY(BlueprintReadOnly, Category = "Squad", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> LabelText;

private:
	void BuildDefaultLayout();
	UFUNCTION()
	void HandleButtonClicked();

	int32 Team = INDEX_NONE;
};

/**
 * One member line of a squad: name, whether they lead, and promote and kick buttons the leader sees for the others.
 * Created and kept up to date by UWDSquadEntryWidget.
 *
 * Without a designer layout the widget builds a default one in code. A Blueprint subclass can supply its own
 * layout instead and bind any of the BindWidgetOptional widgets by name.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDSquadMemberWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** bLeaderControls shows the promote and kick buttons. */
	void SetMember(AWDPlayerState* InMember, bool bIsLeader, bool bIsLocalPlayer, bool bLeaderControls);

	FWDOnSquadMemberClicked OnPromoteClicked;
	FWDOnSquadMemberClicked OnKickClicked;

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeDestruct() override;

	UPROPERTY(BlueprintReadOnly, Category = "Squad", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> NameText;

	/** Marks the leader. */
	UPROPERTY(BlueprintReadOnly, Category = "Squad", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> RoleText;

	UPROPERTY(BlueprintReadOnly, Category = "Squad", meta = (BindWidgetOptional))
	TObjectPtr<UButton> PromoteButton;

	UPROPERTY(BlueprintReadOnly, Category = "Squad", meta = (BindWidgetOptional))
	TObjectPtr<UButton> KickButton;

private:
	void BuildDefaultLayout();

	void UnbindMember();
	void HandleMemberInfoChanged(AWDPlayerState* InMember);
	void UpdateName();

	UFUNCTION()
	void HandlePromoteButtonClicked();
	UFUNCTION()
	void HandleKickButtonClicked();

	TWeakObjectPtr<AWDPlayerState> Member;
	bool bLocalPlayer = false;
};

/**
 * One squad in the squad menu: name, head count, whether it is locked, a join button and a line per member.
 * Created and kept up to date by UWDSquadMenuWidget.
 *
 * Without a designer layout the widget builds a default one in code. A Blueprint subclass can supply its own
 * layout instead and bind any of the BindWidgetOptional widgets by name; member lines go into MemberList.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDSquadEntryWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UWDSquadEntryWidget(const FObjectInitializer& ObjectInitializer);

	/** Shows Squad as LocalPlayer sees it. JoinCheck says whether LocalPlayer may join it. */
	void SetSquad(const FWDSquad& Squad, const FText& Name, int32 MaxSize, const AWDPlayerState* LocalPlayer, EWDSquadResult JoinCheck);

	int32 GetSquadId() const { return SquadId; }
	UButton* GetJoinButton() const { return JoinButton; }

	FWDOnSquadJoinClicked OnJoinClicked;
	FWDOnSquadMemberClicked OnPromoteClicked;
	FWDOnSquadMemberClicked OnKickClicked;

protected:
	virtual void NativeOnInitialized() override;

	/** Created for each member. */
	UPROPERTY(EditDefaultsOnly, Category = "Squad")
	TSubclassOf<UWDSquadMemberWidget> MemberClass;

	UPROPERTY(BlueprintReadOnly, Category = "Squad", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> NameText;

	/** Members against the squad size. */
	UPROPERTY(BlueprintReadOnly, Category = "Squad", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> CountText;

	/** The local player's squad, or why they cannot join. */
	UPROPERTY(BlueprintReadOnly, Category = "Squad", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> StatusText;

	UPROPERTY(BlueprintReadOnly, Category = "Squad", meta = (BindWidgetOptional))
	TObjectPtr<UButton> JoinButton;

	/** Holds a line per member. */
	UPROPERTY(BlueprintReadOnly, Category = "Squad", meta = (BindWidgetOptional))
	TObjectPtr<UPanelWidget> MemberList;

private:
	void BuildDefaultLayout();

	UFUNCTION()
	void HandleJoinButtonClicked();
	void HandlePromoteClicked(AWDPlayerState* Member);
	void HandleKickClicked(AWDPlayerState* Member);

	UPROPERTY(Transient)
	TArray<TObjectPtr<UWDSquadMemberWidget>> MemberWidgets;

	int32 SquadId = INDEX_NONE;
};

/**
 * The squad menu, opened with the squad key on AWDHUD's menu layer. Lists the teams to move to and the local team's
 * squads and their members, and sends team change, join, leave, create, lock, promote and kick requests to the
 * server, which decides.
 *
 * Nothing here ticks. The lists follow the squads, the players and the local team through their events while the
 * menu is open, and request results through the controller.
 *
 * Takes the cursor and stops game input while open. The squad key and CloseKeys close it (UWDMenuWidget).
 *
 * Without a designer layout the widget builds a default one in code. A Blueprint subclass can supply its own
 * layout instead and bind any of the BindWidgetOptional widgets by name; teams go into TeamList and squads into EntryList.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDSquadMenuWidget : public UWDMenuWidget
{
	GENERATED_BODY()

public:
	UWDSquadMenuWidget(const FObjectInitializer& ObjectInitializer);

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeOnActivated() override;
	virtual void NativeOnDeactivated() override;
	virtual UWidget* NativeGetDesiredFocusTarget() const override;
	virtual const UInputAction* GetToggleAction(const UWDPlayerInputConfig& Config) const override;

	/** The server answered a request from this player, for Blueprint layouts. */
	UFUNCTION(BlueprintImplementableEvent, Category = "Squad")
	void OnSquadResult(EWDSquadResult Result);

	/** Created for each squad. */
	UPROPERTY(EditDefaultsOnly, Category = "Squad")
	TSubclassOf<UWDSquadEntryWidget> EntryClass;

	/** Created for each team. */
	UPROPERTY(EditDefaultsOnly, Category = "Squad")
	TSubclassOf<UWDTeamButtonWidget> TeamButtonClass;

	/** Holds a button per team. */
	UPROPERTY(BlueprintReadOnly, Category = "Squad", meta = (BindWidgetOptional))
	TObjectPtr<UPanelWidget> TeamList;

	/** Names the local team. */
	UPROPERTY(BlueprintReadOnly, Category = "Squad", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> TeamText;

	/** Holds an entry per squad of the local team. */
	UPROPERTY(BlueprintReadOnly, Category = "Squad", meta = (BindWidgetOptional))
	TObjectPtr<UPanelWidget> EntryList;

	UPROPERTY(BlueprintReadOnly, Category = "Squad", meta = (BindWidgetOptional))
	TObjectPtr<UButton> CreateButton;

	UPROPERTY(BlueprintReadOnly, Category = "Squad", meta = (BindWidgetOptional))
	TObjectPtr<UButton> LeaveButton;

	/** Only the leader can use it. */
	UPROPERTY(BlueprintReadOnly, Category = "Squad", meta = (BindWidgetOptional))
	TObjectPtr<UButton> LockButton;

	/** Says LOCK or UNLOCK. */
	UPROPERTY(BlueprintReadOnly, Category = "Squad", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> LockText;

	/** Why the last request failed. */
	UPROPERTY(BlueprintReadOnly, Category = "Squad", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> MessageText;

private:
	void BuildDefaultLayout();

	void Bind();
	void Unbind();

	void HandleSquadsChanged(UWDSquadComponent* InSquads);
	void HandlePlayersChanged(AWDGameState* InGameState);
	UFUNCTION()
	void HandleTeamChanged(AWDPlayerState* InPlayerState, FGenericTeamId NewTeamId);
	void HandleSquadResult(EWDSquadResult Result);
	void HandleTeamChangeResult(EWDTeamChangeResult Result, int32 Team);
	void HandleTeamClicked(int32 Team);

	void HandleJoinClicked(int32 SquadId);
	void HandlePromoteClicked(AWDPlayerState* Member);
	void HandleKickClicked(AWDPlayerState* Member);
	UFUNCTION()
	void HandleCreateClicked();
	UFUNCTION()
	void HandleLeaveClicked();
	UFUNCTION()
	void HandleLockClicked();

	/** Matches the entries to the local team's squads and updates the buttons. */
	void Refresh();
	/** A button per team, with its players and whether the local player may move there. */
	void RefreshTeams();
	void ShowMessage(const FText& Message, const FLinearColor& Color);

	static FText DescribeResult(EWDSquadResult Result);

	TWeakObjectPtr<AWDGameState> GameState;
	TWeakObjectPtr<UWDSquadComponent> Squads;
	TWeakObjectPtr<AWDPlayerState> PlayerState;
	TWeakObjectPtr<AWDPlayerController> Controller;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UWDSquadEntryWidget>> Entries;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UWDTeamButtonWidget>> TeamButtons;

	bool bBound = false;
};

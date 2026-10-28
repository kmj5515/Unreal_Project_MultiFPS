// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UI/WDMenuWidget.h"
#include "WDAgentSelectWidget.generated.h"

class AWDGameState;
class UButton;
class UImage;
class UPanelWidget;
class UTextBlock;
class UWDAgentDefinition;

/**
 * An agent's card on the agent select screen: portrait, name and role on a button. UWDAgentSelectWidget makes one per
 * agent and listens to OnClicked and OnHovered.
 *
 * Without a designer layout the widget builds a default one in code. A Blueprint subclass can supply its own
 * layout instead and bind any of the BindWidgetOptional widgets by name.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDAgentCardWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void SetAgent(const UWDAgentDefinition& Agent);
	/** The local player's pick stands out; agents the team leaves no room for are greyed and cannot be clicked. */
	void SetState(bool bChosen, bool bAvailable);

	FSimpleDelegate OnClicked;
	FSimpleDelegate OnHovered;
	FSimpleDelegate OnUnhovered;

protected:
	virtual void NativeOnInitialized() override;

	UPROPERTY(BlueprintReadOnly, Category = "Agent", meta = (BindWidgetOptional))
	TObjectPtr<UButton> Button;

	UPROPERTY(BlueprintReadOnly, Category = "Agent", meta = (BindWidgetOptional))
	TObjectPtr<UImage> Portrait;

	UPROPERTY(BlueprintReadOnly, Category = "Agent", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> NameText;

	UPROPERTY(BlueprintReadOnly, Category = "Agent", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> RoleText;

private:
	void BuildDefaultLayout();

	UFUNCTION()
	void HandleClicked();
	UFUNCTION()
	void HandleHovered();
	UFUNCTION()
	void HandleUnhovered();
};

/**
 * The agent select screen, before the first round (AWDGameState::IsAgentSelectPhase): a card per agent, the time
 * left, the hovered or chosen agent's role, description and abilities, and the teammates' picks. Clicking a card
 * picks that agent (AWDPlayerController::ServerChooseAgent) while the team leaves room for it; the pick can change
 * until the time runs out, when the game mode picks for everyone without one.
 *
 * AWDHUD opens it when the phase starts; it closes itself when the phase ends and has no close keys.
 *
 * Without a designer layout the widget builds a default one in code. A Blueprint subclass can supply its own
 * layout instead and bind any of the BindWidgetOptional widgets by name; cards go into CardList, teammates into
 * TeamList.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDAgentSelectWidget : public UWDMenuWidget
{
	GENERATED_BODY()

public:
	UWDAgentSelectWidget(const FObjectInitializer& ObjectInitializer);

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeOnActivated() override;
	virtual void NativeOnDeactivated() override;

	/** Created for every agent. */
	UPROPERTY(EditDefaultsOnly, Category = "Agent")
	TSubclassOf<UWDAgentCardWidget> CardClass;

	UPROPERTY(BlueprintReadOnly, Category = "Agent", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> TimeText;

	UPROPERTY(BlueprintReadOnly, Category = "Agent", meta = (BindWidgetOptional))
	TObjectPtr<UPanelWidget> CardList;

	UPROPERTY(BlueprintReadOnly, Category = "Agent", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> AgentNameText;

	UPROPERTY(BlueprintReadOnly, Category = "Agent", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> DescriptionText;

	/** A line per ability: key, name, and the points for the ultimate. */
	UPROPERTY(BlueprintReadOnly, Category = "Agent", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> AbilitiesText;

	/** Gets a line per teammate with their pick. */
	UPROPERTY(BlueprintReadOnly, Category = "Agent", meta = (BindWidgetOptional))
	TObjectPtr<UPanelWidget> TeamList;

private:
	struct FAgentCard
	{
		TWeakObjectPtr<UWDAgentCardWidget> Widget;
		TWeakObjectPtr<const UWDAgentDefinition> Agent;
	};

	void BuildDefaultLayout();

	void HandleAgentsChanged(AWDGameState* InGameState);
	void HandlePhaseChanged(AWDGameState* InGameState);

	/** A card per agent when the roster differs from the one shown. */
	void RebuildCards();
	/** The cards' states, the details and the teammates' picks. */
	void Refresh();
	void UpdateTime();
	/** Agent's details, or the local player's pick's for null. */
	void ShowDetails(const UWDAgentDefinition* Agent);

	void Choose(const UWDAgentDefinition* Agent);
	const UWDAgentDefinition* GetChosenAgent() const;

	TWeakObjectPtr<AWDGameState> GameState;
	TArray<FAgentCard> Cards;
	TWeakObjectPtr<const UWDAgentDefinition> HoveredAgent;
	FTimerHandle TimeTimer;
	bool bBound = false;
};

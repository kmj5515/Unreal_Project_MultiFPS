// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/WDAgentSelectWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateColorBrush.h"
#include "Character/WDAgentDefinition.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Game/WDGameState.h"
#include "Player/WDPlayerController.h"
#include "Player/WDPlayerState.h"
#include "TimerManager.h"
#include "UI/WDHUDElements.h"
#include "UI/WDUIStyle.h"

#define LOCTEXT_NAMESPACE "WDAgentSelect"

namespace WDAgentSelectStyle
{
	using namespace WDUIStyle;

	constexpr float PanelWidth = 1000.f;
	constexpr float CardWidth = 200.f;
	constexpr float PortraitSize = 150.f;
	constexpr float DetailsWidth = 640.f;
	// Agents the team leaves no room for
	const FLinearColor Unavailable(0.3f, 0.3f, 0.3f, 1.f);
	const FLinearColor Chosen(1.f, 0.85f, 0.4f, 1.f);

	/** Stands in for a missing portrait. */
	FLinearColor GetRoleColor(EWDAgentRole Role)
	{
		switch (Role)
		{
		case EWDAgentRole::Entry: return FLinearColor(0.85f, 0.4f, 0.15f);
		case EWDAgentRole::Recon: return FLinearColor(0.25f, 0.65f, 0.35f);
		case EWDAgentRole::Strategist: return FLinearColor(0.5f, 0.35f, 0.8f);
		case EWDAgentRole::Guardian: return FLinearColor(0.25f, 0.5f, 0.85f);
		default: return FLinearColor::Gray;
		}
	}
}

// ---- Card

void UWDAgentCardWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	// A Blueprint subclass with its own layout already has a root
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildDefaultLayout();
	}
	if (Button)
	{
		Button->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleClicked);
		Button->OnHovered.AddUniqueDynamic(this, &ThisClass::HandleHovered);
		Button->OnUnhovered.AddUniqueDynamic(this, &ThisClass::HandleUnhovered);
	}
}

void UWDAgentCardWidget::BuildDefaultLayout()
{
	using namespace WDAgentSelectStyle;

	Button = MakeButton(*WidgetTree, FText::GetEmpty());
	WidgetTree->RootWidget = Button;

	UVerticalBox* Content = WidgetTree->ConstructWidget<UVerticalBox>();
	USizeBox* PortraitBox = WidgetTree->ConstructWidget<USizeBox>();
	PortraitBox->SetWidthOverride(PortraitSize);
	PortraitBox->SetHeightOverride(PortraitSize);
	Portrait = WidgetTree->ConstructWidget<UImage>();
	PortraitBox->SetContent(Portrait);
	if (UVerticalBoxSlot* PortraitSlot = Content->AddChildToVerticalBox(PortraitBox))
	{
		PortraitSlot->SetHorizontalAlignment(HAlign_Center);
		PortraitSlot->SetPadding(FMargin(0.f, RowPadding));
	}

	NameText = MakeText(*WidgetTree, 16, Text);
	NameText->SetJustification(ETextJustify::Center);
	Content->AddChildToVerticalBox(NameText);
	RoleText = MakeText(*WidgetTree, 12, DimText);
	RoleText->SetJustification(ETextJustify::Center);
	if (UVerticalBoxSlot* RoleSlot = Content->AddChildToVerticalBox(RoleText))
	{
		RoleSlot->SetPadding(FMargin(0.f, 0.f, 0.f, RowPadding));
	}
	Button->SetContent(Content);
}

void UWDAgentCardWidget::SetAgent(const UWDAgentDefinition& Agent)
{
	if (Portrait)
	{
		if (Agent.Portrait.IsNull())
		{
			Portrait->SetBrush(FSlateColorBrush(FLinearColor::White));
			Portrait->SetColorAndOpacity(WDAgentSelectStyle::GetRoleColor(Agent.Role));
		}
		else
		{
			Portrait->SetBrushFromSoftTexture(Agent.Portrait);
			Portrait->SetColorAndOpacity(FLinearColor::White);
		}
	}
	if (NameText)
	{
		NameText->SetText(Agent.DisplayName);
	}
	if (RoleText)
	{
		RoleText->SetText(UWDAgentDefinition::GetRoleName(Agent.Role));
	}
}

void UWDAgentCardWidget::SetState(bool bChosen, bool bAvailable)
{
	if (Button)
	{
		Button->SetIsEnabled(bAvailable || bChosen);
		Button->SetBackgroundColor(bChosen ? WDAgentSelectStyle::Chosen : bAvailable ? FLinearColor::White : WDAgentSelectStyle::Unavailable);
	}
}

void UWDAgentCardWidget::HandleClicked()
{
	OnClicked.ExecuteIfBound();
}

void UWDAgentCardWidget::HandleHovered()
{
	OnHovered.ExecuteIfBound();
}

void UWDAgentCardWidget::HandleUnhovered()
{
	OnUnhovered.ExecuteIfBound();
}

// ---- Screen

UWDAgentSelectWidget::UWDAgentSelectWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	CardClass = UWDAgentCardWidget::StaticClass();
	// Stays up for the whole phase
	CloseKeys.Reset();
}

void UWDAgentSelectWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	// A Blueprint subclass with its own layout already has a root
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildDefaultLayout();
	}
}

void UWDAgentSelectWidget::BuildDefaultLayout()
{
	using namespace WDAgentSelectStyle;

	// Hides the empty game behind and catches clicks beside the panel
	UBorder* Root = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Root"));
	Root->SetBrushColor(FLinearColor(0.f, 0.f, 0.f, 0.8f));
	Root->SetHorizontalAlignment(HAlign_Center);
	Root->SetVerticalAlignment(VAlign_Center);
	WidgetTree->RootWidget = Root;

	UBorder* Background = WidgetTree->ConstructWidget<UBorder>();
	Background->SetBrushColor(Panel);
	Background->SetPadding(FMargin(PanelPadding));
	Root->SetContent(Background);

	USizeBox* Width = WidgetTree->ConstructWidget<USizeBox>();
	Width->SetWidthOverride(PanelWidth);
	Background->SetContent(Width);

	UVerticalBox* Rows = WidgetTree->ConstructWidget<UVerticalBox>();
	Width->SetContent(Rows);

	// Title and time left
	UHorizontalBox* Header = WidgetTree->ConstructWidget<UHorizontalBox>();
	UTextBlock* Title = MakeText(*WidgetTree, 22, Text);
	Title->SetText(LOCTEXT("Title", "CHOOSE YOUR AGENT"));
	if (UHorizontalBoxSlot* TitleSlot = Header->AddChildToHorizontalBox(Title))
	{
		TitleSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		TitleSlot->SetVerticalAlignment(VAlign_Center);
	}
	TimeText = MakeText(*WidgetTree, 22, Warning);
	if (UHorizontalBoxSlot* TimeSlot = Header->AddChildToHorizontalBox(TimeText))
	{
		TimeSlot->SetVerticalAlignment(VAlign_Center);
	}
	Rows->AddChildToVerticalBox(Header);

	UTextBlock* Hint = MakeText(*WidgetTree, 12, DimText);
	Hint->SetText(LOCTEXT("Hint", "Teammates cannot play the same agent while another is free. Whoever has not chosen when the time runs out gets one."));
	Hint->SetAutoWrapText(true);
	Rows->AddChildToVerticalBox(Hint);

	UHorizontalBox* CardRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("CardList"));
	if (UVerticalBoxSlot* CardRowSlot = Rows->AddChildToVerticalBox(CardRow))
	{
		CardRowSlot->SetPadding(FMargin(0.f, PanelPadding));
		CardRowSlot->SetHorizontalAlignment(HAlign_Center);
	}
	CardList = CardRow;

	// The agent's details on the left, the team's picks on the right
	UHorizontalBox* Lower = WidgetTree->ConstructWidget<UHorizontalBox>();
	Rows->AddChildToVerticalBox(Lower);

	USizeBox* DetailsWidthBox = WidgetTree->ConstructWidget<USizeBox>();
	DetailsWidthBox->SetWidthOverride(DetailsWidth);
	UVerticalBox* Details = WidgetTree->ConstructWidget<UVerticalBox>();
	DetailsWidthBox->SetContent(Details);
	Lower->AddChildToHorizontalBox(DetailsWidthBox);

	AgentNameText = MakeText(*WidgetTree, 20, Text);
	Details->AddChildToVerticalBox(AgentNameText);
	DescriptionText = MakeText(*WidgetTree, 13, DimText);
	DescriptionText->SetAutoWrapText(true);
	if (UVerticalBoxSlot* DescriptionSlot = Details->AddChildToVerticalBox(DescriptionText))
	{
		DescriptionSlot->SetPadding(FMargin(0.f, RowSpacing));
	}
	AbilitiesText = MakeText(*WidgetTree, 13, Text);
	Details->AddChildToVerticalBox(AbilitiesText);

	UVerticalBox* Team = WidgetTree->ConstructWidget<UVerticalBox>();
	if (UHorizontalBoxSlot* TeamSlot = Lower->AddChildToHorizontalBox(Team))
	{
		TeamSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		TeamSlot->SetPadding(FMargin(PanelPadding, 0.f, 0.f, 0.f));
	}
	UTextBlock* TeamTitle = MakeText(*WidgetTree, 13, DimText);
	TeamTitle->SetText(LOCTEXT("TeamTitle", "YOUR TEAM"));
	Team->AddChildToVerticalBox(TeamTitle);
	UVerticalBox* Teammates = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("TeamList"));
	Team->AddChildToVerticalBox(Teammates);
	TeamList = Teammates;
}

void UWDAgentSelectWidget::NativeOnActivated()
{
	// Set up before activating, which moves focus to NativeGetDesiredFocusTarget
	if (!bBound)
	{
		bBound = true;
		const UWorld* World = GetWorld();
		GameState = World ? World->GetGameState<AWDGameState>() : nullptr;
		if (AWDGameState* WDGameState = GameState.Get())
		{
			WDGameState->OnAgentsChanged.AddUObject(this, &ThisClass::HandleAgentsChanged);
			WDGameState->OnPlayersChanged.AddUObject(this, &ThisClass::HandleAgentsChanged);
			WDGameState->OnPhaseChanged.AddUObject(this, &ThisClass::HandlePhaseChanged);
		}
		if (World)
		{
			World->GetTimerManager().SetTimer(TimeTimer, this, &ThisClass::UpdateTime, 0.25f, true);
		}
	}
	RebuildCards();
	Refresh();
	UpdateTime();

	Super::NativeOnActivated();
}

void UWDAgentSelectWidget::NativeOnDeactivated()
{
	if (bBound)
	{
		bBound = false;
		if (AWDGameState* WDGameState = GameState.Get())
		{
			WDGameState->OnAgentsChanged.RemoveAll(this);
			WDGameState->OnPlayersChanged.RemoveAll(this);
			WDGameState->OnPhaseChanged.RemoveAll(this);
		}
		if (const UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(TimeTimer);
		}
	}
	Super::NativeOnDeactivated();
}

void UWDAgentSelectWidget::HandleAgentsChanged(AWDGameState* InGameState)
{
	RebuildCards();
	Refresh();
}

void UWDAgentSelectWidget::HandlePhaseChanged(AWDGameState* InGameState)
{
	// The first round is starting: out of the way
	if (!InGameState || !InGameState->IsAgentSelectPhase())
	{
		DeactivateWidget();
		return;
	}
	UpdateTime();
}

void UWDAgentSelectWidget::RebuildCards()
{
	const AWDGameState* WDGameState = GameState.Get();
	const TConstArrayView<TObjectPtr<const UWDAgentDefinition>> Agents = WDGameState ? WDGameState->GetAgents() : TConstArrayView<TObjectPtr<const UWDAgentDefinition>>();
	bool bSame = Agents.Num() == Cards.Num();
	for (int32 Index = 0; bSame && Index < Agents.Num(); ++Index)
	{
		bSame = Cards[Index].Agent.Get() == Agents[Index];
	}
	if (bSame || !CardList)
	{
		return;
	}

	Cards.Reset();
	CardList->ClearChildren();
	for (const UWDAgentDefinition* Agent : Agents)
	{
		UWDAgentCardWidget* Card = Agent ? CreateWidget<UWDAgentCardWidget>(this, CardClass ? CardClass.Get() : UWDAgentCardWidget::StaticClass()) : nullptr;
		if (!Card)
		{
			continue;
		}
		Card->SetAgent(*Agent);
		const TWeakObjectPtr<const UWDAgentDefinition> WeakAgent = Agent;
		Card->OnClicked.BindWeakLambda(this, [this, WeakAgent]() { Choose(WeakAgent.Get()); });
		Card->OnHovered.BindWeakLambda(this, [this, WeakAgent]() { HoveredAgent = WeakAgent; ShowDetails(WeakAgent.Get()); });
		Card->OnUnhovered.BindWeakLambda(this, [this, WeakAgent]()
		{
			if (HoveredAgent == WeakAgent)
			{
				HoveredAgent.Reset();
				ShowDetails(nullptr);
			}
		});

		USizeBox* Box = WidgetTree->ConstructWidget<USizeBox>();
		Box->SetWidthOverride(WDAgentSelectStyle::CardWidth);
		Box->SetContent(Card);
		if (UHorizontalBoxSlot* BoxSlot = Cast<UHorizontalBoxSlot>(CardList->AddChild(Box)))
		{
			BoxSlot->SetPadding(FMargin(WDAgentSelectStyle::RowSpacing, 0.f));
		}
		Cards.Add({ Card, Agent });
	}
}

void UWDAgentSelectWidget::Refresh()
{
	using namespace WDAgentSelectStyle;

	const AWDGameState* WDGameState = GameState.Get();
	const AWDPlayerState* LocalState = GetOwningPlayerState<AWDPlayerState>();
	const UWDAgentDefinition* ChosenAgent = GetChosenAgent();
	for (const FAgentCard& Card : Cards)
	{
		if (UWDAgentCardWidget* Widget = Card.Widget.Get())
		{
			const UWDAgentDefinition* Agent = Card.Agent.Get();
			Widget->SetState(Agent && Agent == ChosenAgent, WDGameState && WDGameState->CanChooseAgent(LocalState, Agent));
		}
	}
	ShowDetails(HoveredAgent.Get());

	if (!TeamList || !WDGameState || !LocalState)
	{
		return;
	}
	TeamList->ClearChildren();
	for (const APlayerState* Other : WDGameState->PlayerArray)
	{
		const AWDPlayerState* Teammate = Cast<AWDPlayerState>(Other);
		if (!Teammate || Teammate->GetTeamIndex() != LocalState->GetTeamIndex())
		{
			continue;
		}
		const UWDAgentDefinition* Agent = Teammate->GetAgent();
		UTextBlock* Line = MakeText(*WidgetTree, 13, Teammate == LocalState ? OwnMark : Text);
		Line->SetText(FText::Format(LOCTEXT("TeammateLine", "{0}  -  {1}"), FText::AsCultureInvariant(Teammate->GetPlayerName()),
			Agent ? Agent->DisplayName : LOCTEXT("Choosing", "choosing...")));
		if (UVerticalBoxSlot* LineSlot = Cast<UVerticalBoxSlot>(TeamList->AddChild(Line)))
		{
			LineSlot->SetPadding(FMargin(0.f, 2.f));
		}
	}
}

void UWDAgentSelectWidget::UpdateTime()
{
	const AWDGameState* WDGameState = GameState.Get();
	if (TimeText && WDGameState)
	{
		TimeText->SetText(FText::AsNumber(FMath::CeilToInt(FMath::Max(WDGameState->GetPhaseTimeRemaining(), 0.f))));
	}
}

void UWDAgentSelectWidget::ShowDetails(const UWDAgentDefinition* Agent)
{
	if (!Agent)
	{
		Agent = GetChosenAgent();
	}
	if (AgentNameText)
	{
		AgentNameText->SetText(Agent ? FText::Format(LOCTEXT("AgentTitle", "{0}  ({1})"), Agent->DisplayName, UWDAgentDefinition::GetRoleName(Agent->Role))
			: LOCTEXT("PickPrompt", "Pick an agent"));
	}
	if (DescriptionText)
	{
		DescriptionText->SetText(Agent ? Agent->Description : FText::GetEmpty());
	}
	if (!AbilitiesText)
	{
		return;
	}
	TArray<FText> Lines;
	const AWDPlayerController* Controller = GetOwningPlayer<AWDPlayerController>();
	for (int32 Index = 0; Agent && Index < Agent->Abilities.Num(); ++Index)
	{
		const FWDAgentAbility& Ability = Agent->Abilities[Index];
		const AWDWeapon* Weapon = Ability.WeaponClass ? GetDefault<AWDWeapon>(Ability.WeaponClass) : nullptr;
		if (!Weapon)
		{
			continue;
		}
		const FText Key = WDHUD::GetSlotKeyName(Controller, Weapon->Slot);
		Lines.Add(Ability.UltimateCost > 0
			? FText::Format(LOCTEXT("UltimateLine", "{0}   {1}   (ultimate, {2} points)"), Key, Weapon->DisplayName, FText::AsNumber(Ability.UltimateCost))
			: FText::Format(LOCTEXT("AbilityLine", "{0}   {1}"), Key, Weapon->DisplayName));
	}
	AbilitiesText->SetText(FText::Join(FText::AsCultureInvariant(TEXT("\n")), Lines));
}

void UWDAgentSelectWidget::Choose(const UWDAgentDefinition* Agent)
{
	AWDPlayerController* Controller = GetOwningPlayer<AWDPlayerController>();
	const AWDGameState* WDGameState = GameState.Get();
	if (Controller && WDGameState && WDGameState->CanChooseAgent(GetOwningPlayerState<AWDPlayerState>(), Agent))
	{
		Controller->ServerChooseAgent(Agent);
	}
}

const UWDAgentDefinition* UWDAgentSelectWidget::GetChosenAgent() const
{
	const AWDPlayerState* LocalState = GetOwningPlayerState<AWDPlayerState>();
	return LocalState ? LocalState->GetAgent() : nullptr;
}

#undef LOCTEXT_NAMESPACE

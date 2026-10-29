// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/WDLobbyWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/World.h"
#include "Game/WDGameState.h"
#include "Game/WDLobbyGameMode.h"
#include "Game/WDLobbyGameState.h"
#include "Game/WDMapSettings.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"
#include "Player/WDLobbyPlayerController.h"
#include "Player/WDLobbyPlayerState.h"
#include "UI/WDLayoutHUD.h"
#include "UI/WDSettingsWidget.h"
#include "UI/WDUIStyle.h"

#define LOCTEXT_NAMESPACE "WDLobby"

namespace WDLobbyStyle
{
	using namespace WDUIStyle;

	constexpr float PanelWidth = 640.f;
	constexpr float ListHeight = 420.f;
	/** Seconds between countdown updates. */
	constexpr float CountdownInterval = 0.25f;
	constexpr float ButtonGap = 4.f;
	constexpr float ButtonHeight = 36.f;
}

UWDLobbyWidget::UWDLobbyWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	ChoiceClass = UWDSettingChoiceWidget::StaticClass();
	SettingsClass = UWDSettingsWidget::StaticClass();
	// The root of the lobby map; leaving is a button
	CloseKeys.Reset();
}

void UWDLobbyWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildDefaultLayout();
	}
	if (MapRow && ChoiceClass)
	{
		TArray<FText> MapNames;
		for (const FWDMatchMap& MatchMap : GetDefault<UWDMapSettings>()->MatchMaps)
		{
			MapNames.Add(MatchMap.DisplayName.IsEmpty() ? FText::AsCultureInvariant(MatchMap.Map.GetAssetName()) : MatchMap.DisplayName);
		}
		MapChoice = CreateWidget<UWDSettingChoiceWidget>(this, ChoiceClass);
		if (MapChoice)
		{
			MapChoice->Setup(LOCTEXT("Map", "Map"), MapNames, 0);
			MapChoice->OnChanged.BindUObject(this, &ThisClass::HandleMapChanged);
			MapRow->AddChild(MapChoice);
		}
	}
	if (StartButton)
	{
		StartButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleStartClicked);
	}
	if (SettingsButton)
	{
		SettingsButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleSettingsClicked);
	}
	if (LeaveButton)
	{
		LeaveButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleLeaveClicked);
	}
}

void UWDLobbyWidget::BuildDefaultLayout()
{
	using namespace WDLobbyStyle;

	UBorder* Root = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Root"));
	Root->SetBrushColor(Backdrop);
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

	UTextBlock* Title = MakeText(*WidgetTree, 20, Text);
	Title->SetText(LOCTEXT("Title", "LOBBY"));
	Rows->AddChildToVerticalBox(Title);

	UVerticalBox* Map = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("MapRow"));
	if (UVerticalBoxSlot* MapSlot = Rows->AddChildToVerticalBox(Map))
	{
		MapSlot->SetPadding(FMargin(0.f, PanelPadding * 0.5f));
	}
	MapRow = Map;

	USizeBox* ListHeightBox = WidgetTree->ConstructWidget<USizeBox>();
	ListHeightBox->SetHeightOverride(ListHeight);
	Rows->AddChildToVerticalBox(ListHeightBox);
	UScrollBox* Scroll = WidgetTree->ConstructWidget<UScrollBox>();
	ListHeightBox->SetContent(Scroll);
	UVerticalBox* List = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("PlayerList"));
	Scroll->AddChild(List);
	PlayerList = List;

	StatusText = MakeText(*WidgetTree, 12, DimText);
	if (UVerticalBoxSlot* StatusSlot = Rows->AddChildToVerticalBox(StatusText))
	{
		StatusSlot->SetPadding(FMargin(0.f, RowSpacing));
	}

	UHorizontalBox* Footer = WidgetTree->ConstructWidget<UHorizontalBox>();
	StartButton = MakeButton(*WidgetTree, LOCTEXT("Start", "START MATCH"), 13);
	SettingsButton = MakeButton(*WidgetTree, LOCTEXT("Settings", "SETTINGS"), 13);
	LeaveButton = MakeButton(*WidgetTree, LOCTEXT("Leave", "LEAVE"), 13);
	for (UButton* FooterButton : { StartButton.Get(), SettingsButton.Get(), LeaveButton.Get() })
	{
		USizeBox* Height = WidgetTree->ConstructWidget<USizeBox>();
		Height->SetHeightOverride(ButtonHeight);
		Height->SetContent(FooterButton);
		if (UHorizontalBoxSlot* ButtonSlot = Footer->AddChildToHorizontalBox(Height))
		{
			ButtonSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			ButtonSlot->SetPadding(FMargin(ButtonGap, 0.f));
		}
	}
	Rows->AddChildToVerticalBox(Footer);
}

void UWDLobbyWidget::NativeOnActivated()
{
	UWorld* World = GetWorld();
	if (World && !GameStateSetHandle.IsValid())
	{
		GameStateSetHandle = World->GameStateSetEvent.AddUObject(this, &ThisClass::WatchGameState);
	}
	WatchGameState(World ? World->GetGameState() : nullptr);

	Super::NativeOnActivated();
}

void UWDLobbyWidget::NativeOnDeactivated()
{
	if (UWorld* World = GetWorld())
	{
		World->GameStateSetEvent.Remove(GameStateSetHandle);
	}
	GameStateSetHandle.Reset();
	WatchGameState(nullptr);
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(CountdownTimer);
	}

	Super::NativeOnDeactivated();
}

UWidget* UWDLobbyWidget::NativeGetDesiredFocusTarget() const
{
	if (StartButton && StartButton->IsVisible())
	{
		return StartButton;
	}
	return LeaveButton ? LeaveButton.Get() : Super::NativeGetDesiredFocusTarget();
}

void UWDLobbyWidget::WatchGameState(AGameStateBase* NewGameState)
{
	AWDLobbyGameState* NewLobbyState = Cast<AWDLobbyGameState>(NewGameState);
	if (LobbyState.Get() != NewLobbyState)
	{
		if (AWDLobbyGameState* OldLobbyState = LobbyState.Get())
		{
			OldLobbyState->OnLobbyChanged.RemoveAll(this);
		}
		LobbyState = NewLobbyState;
		if (NewLobbyState)
		{
			NewLobbyState->OnLobbyChanged.AddUObject(this, &ThisClass::Refresh);
		}
	}
	Refresh();
}

void UWDLobbyWidget::Refresh()
{
	using namespace WDLobbyStyle;

	const AWDLobbyGameState* Lobby = LobbyState.Get();
	const APlayerState* Me = GetOwningPlayerState();
	const bool bLeader = Lobby && Me && Lobby->GetLeader() == Me;
	const bool bStarting = Lobby && Lobby->IsStarting();
	const AWDLobbyPlayerState* MyLobbyState = Cast<AWDLobbyPlayerState>(Me);

	if (MapChoice)
	{
		MapChoice->SetSelected(Lobby ? Lobby->GetSelectedMap() : 0);
		MapChoice->SetIsEnabled(bLeader && !bStarting);
	}

	// Each team, then a text per player on it, rebuilt as players come and go
	const int32 MyTeam = MyLobbyState ? MyLobbyState->GetTeam() : INDEX_NONE;
	if (PlayerList)
	{
		PlayerList->ClearChildren();
	}
	for (int32 Team = 0; PlayerList && Team < AWDLobbyGameMode::NumTeams; ++Team)
	{
		TArray<const AWDLobbyPlayerState*> Members;
		for (const APlayerState* PlayerState : Lobby ? Lobby->PlayerArray : TArray<TObjectPtr<APlayerState>>())
		{
			const AWDLobbyPlayerState* LobbyPlayer = Cast<AWDLobbyPlayerState>(PlayerState);
			if (LobbyPlayer && !LobbyPlayer->IsOnlyASpectator() && LobbyPlayer->GetTeam() == Team)
			{
				Members.Add(LobbyPlayer);
			}
		}

		const int32 Bots = AWDLobbyGameMode::MaxTeamSize - Members.Num();
		UTextBlock* TeamText = MakeText(*WidgetTree, 15, GetTeamColor(Team, MyTeam));
		TeamText->SetText(Members.IsEmpty()
			? FText::Format(LOCTEXT("TeamHeaderAllBots", "{0}   {1} bots"), AWDGameState::GetTeamName(Team), FText::AsNumber(Bots))
			: Bots > 0
			? FText::Format(LOCTEXT("TeamHeaderBots", "{0}  {1}/{2}   +{3} bots"), AWDGameState::GetTeamName(Team), FText::AsNumber(Members.Num()),
				FText::AsNumber(AWDLobbyGameMode::MaxTeamSize), FText::AsNumber(Bots))
			: FText::Format(LOCTEXT("TeamHeader", "{0}  {1}/{2}"), AWDGameState::GetTeamName(Team), FText::AsNumber(Members.Num()),
				FText::AsNumber(AWDLobbyGameMode::MaxTeamSize)));
		if (UVerticalBoxSlot* TeamSlot = Cast<UVerticalBoxSlot>(PlayerList->AddChild(TeamText)))
		{
			TeamSlot->SetPadding(FMargin(0.f, Team > 0 ? RowSpacing * 2.f : 0.f, 0.f, RowSpacing * 0.5f));
		}

		for (const AWDLobbyPlayerState* LobbyPlayer : Members)
		{
			UTextBlock* NameText = MakeText(*WidgetTree, 14, LobbyPlayer == Me ? Money : Text);
			NameText->SetText(LobbyPlayer == Lobby->GetLeader()
				? FText::Format(LOCTEXT("LeaderName", "{0}  (leader)"), FText::AsCultureInvariant(LobbyPlayer->GetPlayerName()))
				: FText::AsCultureInvariant(LobbyPlayer->GetPlayerName()));
			if (UVerticalBoxSlot* RowSlot = Cast<UVerticalBoxSlot>(PlayerList->AddChild(NameText)))
			{
				RowSlot->SetPadding(FMargin(0.f, RowSpacing * 0.5f));
			}
		}
	}

	// Only the leader starts. The default layout wraps each button in a size box, which goes too
	if (StartButton)
	{
		const bool bShown = bLeader;
		StartButton->SetVisibility(bShown ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
		if (USizeBox* Holder = Cast<USizeBox>(StartButton->GetParent()))
		{
			Holder->SetVisibility(bShown ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
		}
		StartButton->SetIsEnabled(bLeader && !bStarting);
	}

	RefreshStatus();
	if (UWorld* World = GetWorld())
	{
		FTimerManager& TimerManager = World->GetTimerManager();
		const bool bCountingDown = Lobby && Lobby->IsCountingDown() && !bStarting;
		if (bCountingDown && !TimerManager.IsTimerActive(CountdownTimer))
		{
			TimerManager.SetTimer(CountdownTimer, this, &ThisClass::RefreshStatus, CountdownInterval, true);
		}
		else if (!bCountingDown)
		{
			TimerManager.ClearTimer(CountdownTimer);
		}
	}
}

void UWDLobbyWidget::RefreshStatus()
{
	if (!StatusText)
	{
		return;
	}
	const AWDLobbyGameState* Lobby = LobbyState.Get();
	const bool bLeader = Lobby && GetOwningPlayerState() && Lobby->GetLeader() == GetOwningPlayerState();
	FText Status;
	if (!Lobby)
	{
		Status = LOCTEXT("Connecting", "Joining the lobby...");
	}
	else if (Lobby->IsStarting())
	{
		Status = LOCTEXT("Starting", "Starting the match...");
	}
	else if (Lobby->IsCountingDown())
	{
		const int32 Seconds = FMath::CeilToInt(FMath::Max(Lobby->GetCountdownEndTime() - Lobby->GetServerWorldTimeSeconds(), 0.0));
		Status = FText::Format(LOCTEXT("Countdown", "The team is full. The match starts in {0}..."), FText::AsNumber(Seconds));
	}
	else
	{
		Status = bLeader ? LOCTEXT("CanStart", "Start the match when you like; bots take the empty places. It starts by itself when the team is full.")
			: LOCTEXT("WaitingTeam", "The match starts when the team is full, or when the leader starts it.");
	}
	StatusText->SetText(Status);
}

void UWDLobbyWidget::HandleMapChanged(int32 Index)
{
	if (AWDLobbyPlayerController* Controller = GetOwningPlayer<AWDLobbyPlayerController>())
	{
		Controller->ServerSelectMap(Index);
	}
}

void UWDLobbyWidget::HandleStartClicked()
{
	if (AWDLobbyPlayerController* Controller = GetOwningPlayer<AWDLobbyPlayerController>())
	{
		Controller->ServerStartMatch();
	}
}

void UWDLobbyWidget::HandleSettingsClicked()
{
	const APlayerController* Controller = GetOwningPlayer();
	if (AWDLayoutHUD* HUD = Controller ? Controller->GetHUD<AWDLayoutHUD>() : nullptr)
	{
		HUD->PushMenu(SettingsClass);
	}
}

void UWDLobbyWidget::HandleLeaveClicked()
{
	// A host leaving closes the lobby for everyone, who go back to their main menu
	const FString MainMenu = UWDMapSettings::GetMapName(GetDefault<UWDMapSettings>()->MainMenuMap);
	if (!MainMenu.IsEmpty())
	{
		UGameplayStatics::OpenLevel(this, FName(*MainMenu));
	}
}

#undef LOCTEXT_NAMESPACE

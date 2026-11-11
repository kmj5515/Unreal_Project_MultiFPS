// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/WDLobbyWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Character/WDAgentDefinition.h"
#include "Character/WDAgentSettings.h"
#include "Components/ScaleBox.h"
#include "Components/ScaleBoxSlot.h"
#include "UI/WDAgentSelectWidget.h"
#include "Components/Border.h"
#include "Components/BorderSlot.h"
#include "Components/Button.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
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

	constexpr float PanelWidth = 900.f;
	constexpr float ScreenMargin = 48.f;
	/** 카운트다운 갱신 간격(초). */
	constexpr float CountdownInterval = 0.25f;
	constexpr float ButtonGap = 4.f;
	constexpr float ButtonHeight = 40.f;
	constexpr float SeatHeight = 40.f;
	constexpr float TeamGap = 24.f;
	constexpr float TeamButtonWidth = 64.f;
	constexpr float TeamButtonHeight = 28.f;
	constexpr float AgentRowHeight = 150.f;
	constexpr float AgentCardGap = 8.f;
	inline const FLinearColor EmptySeat(1.f, 1.f, 1.f, 0.03f);
	inline const FLinearColor BotSeat(1.f, 1.f, 1.f, 0.06f);
	inline const FLinearColor OwnSeat(0.55f, 0.9f, 0.45f, 0.18f);
	inline const FLinearColor PlayerSeat(1.f, 1.f, 1.f, 0.12f);
	inline const FLinearColor FaintText(1.f, 1.f, 1.f, 0.3f);

	void ShowButton(UButton* Target, bool bShown, bool bEnabled)
	{
		if (Target)
		{
			// 기본 레이아웃은 버튼마다 SizeBox로 감싸는데 그것도 숨긴다
			UWidget* Shown = Target;
			if (USizeBox* Holder = Cast<USizeBox>(Target->GetParent()))
			{
				Shown = Holder;
			}
			Shown->SetVisibility(bShown ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
			Target->SetVisibility(bShown ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
			Target->SetIsEnabled(bEnabled);
		}
	}
}

UWDLobbyWidget::UWDLobbyWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	ChoiceClass = UWDSettingChoiceWidget::StaticClass();
	SettingsClass = UWDSettingsWidget::StaticClass();
	AgentCardClass = UWDAgentCardWidget::StaticClass();
	// 로비 맵의 루트. 나가기는 버튼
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
		TArray<FText> SkillNames;
		for (int32 Index = 0; Index < WDBotSkill::Num; ++Index)
		{
			SkillNames.Add(WDBotSkill::GetDisplayName(static_cast<EWDBotSkill>(Index)));
		}
		BotSkillChoice = CreateWidget<UWDSettingChoiceWidget>(this, ChoiceClass);
		if (BotSkillChoice)
		{
			BotSkillChoice->Setup(LOCTEXT("BotSkill", "Bot Difficulty"), SkillNames, static_cast<int32>(EWDBotSkill::Normal));
			BotSkillChoice->OnChanged.BindUObject(this, &ThisClass::HandleBotSkillChanged);
			MapRow->AddChild(BotSkillChoice);
		}
	}
	if (AgentRow && AgentCardClass)
	{
		for (const UWDAgentDefinition* Agent : GetDefault<UWDAgentSettings>()->LoadAgents())
		{
			UWDAgentCardWidget* Card = CreateWidget<UWDAgentCardWidget>(this, AgentCardClass);
			if (!Card)
			{
				continue;
			}
			Card->SetAgent(*Agent);
			Card->OnClicked.BindUObject(this, &ThisClass::RequestAgent, AgentCards.Num());
			if (UHorizontalBoxSlot* CardSlot = Cast<UHorizontalBoxSlot>(AgentRow->AddChild(Card)))
			{
				CardSlot->SetPadding(FMargin(0.f, 0.f, WDLobbyStyle::AgentCardGap, 0.f));
			}
			AgentCards.Add(Card);
			CardAgents.Add(Agent);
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

	// 가운데 · 오른쪽은 무대(AWDMenuStage)의 우리 팀이 보이게 비우고 패널은 왼쪽에
	UVerticalBox* Rows = MakeMenuPanel(*WidgetTree, PanelWidth, FLinearColor::Transparent);
	// 테두리의 정렬 · 여백은 내용을 넣을 때 슬롯에 복사되므로 이미 들어간 패널은 슬롯에서 바꾼다
	const UBorder* Root = Cast<UBorder>(WidgetTree->RootWidget);
	if (UBorderSlot* PanelSlot = Root ? Cast<UBorderSlot>(Root->GetContentSlot()) : nullptr)
	{
		PanelSlot->SetHorizontalAlignment(HAlign_Left);
		PanelSlot->SetPadding(FMargin(ScreenMargin));
	}

	TitleText = MakeText(*WidgetTree, 24, Text);
	Rows->AddChildToVerticalBox(TitleText);
	ModeText = MakeText(*WidgetTree, 12, DimText);
	ModeText->SetAutoWrapText(true);
	Rows->AddChildToVerticalBox(ModeText);

	UVerticalBox* Map = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("MapRow"));
	if (UVerticalBoxSlot* MapSlot = Rows->AddChildToVerticalBox(Map))
	{
		MapSlot->SetPadding(FMargin(0.f, PanelPadding * 0.5f));
	}
	MapRow = Map;

	// 요원 카드는 요원 선택 화면 것을 줄여 쓴다(1080p 기준 카드 높이를 AgentRowHeight에 맞춤)
	UTextBlock* AgentLabel = MakeText(*WidgetTree, 12, DimText);
	AgentLabel->SetText(LOCTEXT("AgentLabel", "AGENT"));
	Rows->AddChildToVerticalBox(AgentLabel);
	USizeBox* AgentHeight = WidgetTree->ConstructWidget<USizeBox>();
	AgentHeight->SetHeightOverride(AgentRowHeight);
	UScaleBox* AgentScale = WidgetTree->ConstructWidget<UScaleBox>();
	AgentScale->SetStretch(EStretch::ScaleToFit);
	UHorizontalBox* Cards = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("AgentRow"));
	if (UScaleBoxSlot* CardsSlot = Cast<UScaleBoxSlot>(AgentScale->SetContent(Cards)))
	{
		CardsSlot->SetHorizontalAlignment(HAlign_Left);
	}
	AgentHeight->SetContent(AgentScale);
	if (UVerticalBoxSlot* AgentSlot = Rows->AddChildToVerticalBox(AgentHeight))
	{
		AgentSlot->SetPadding(FMargin(0.f, RowSpacing, 0.f, PanelPadding * 0.5f));
	}
	AgentRow = Cards;

	// 두 팀을 나란히
	UHorizontalBox* TeamRow = WidgetTree->ConstructWidget<UHorizontalBox>();
	Teams.SetNum(AWDLobbyGameMode::NumTeams);
	for (int32 Team = 0; Team < AWDLobbyGameMode::NumTeams; ++Team)
	{
		if (UHorizontalBoxSlot* TeamSlot = TeamRow->AddChildToHorizontalBox(BuildTeamColumn(Team)))
		{
			TeamSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			TeamSlot->SetPadding(FMargin(Team > 0 ? TeamGap * 0.5f : 0.f, 0.f, Team + 1 < AWDLobbyGameMode::NumTeams ? TeamGap * 0.5f : 0.f, 0.f));
		}
	}
	Rows->AddChildToVerticalBox(TeamRow);

	StatusText = MakeText(*WidgetTree, 13, DimText);
	StatusText->SetAutoWrapText(true);
	if (UVerticalBoxSlot* StatusSlot = Rows->AddChildToVerticalBox(StatusText))
	{
		StatusSlot->SetPadding(FMargin(0.f, PanelPadding * 0.75f, 0.f, RowSpacing));
	}

	UHorizontalBox* Footer = WidgetTree->ConstructWidget<UHorizontalBox>();
	StartButton = MakeButton(*WidgetTree, LOCTEXT("Start", "START MATCH"), 14);
	SettingsButton = MakeButton(*WidgetTree, LOCTEXT("Settings", "SETTINGS"), 13);
	LeaveButton = MakeButton(*WidgetTree, LOCTEXT("Leave", "LEAVE"), 13);
	for (UButton* FooterButton : { StartButton.Get(), SettingsButton.Get(), LeaveButton.Get() })
	{
		USizeBox* Height = WidgetTree->ConstructWidget<USizeBox>();
		Height->SetHeightOverride(ButtonHeight);
		Height->SetContent(FooterButton);
		if (UHorizontalBoxSlot* ButtonSlot = Footer->AddChildToHorizontalBox(Height))
		{
			// 시작이 가장 넓다
			FSlateChildSize Size(ESlateSizeRule::Fill);
			Size.Value = FooterButton == StartButton ? 2.f : 1.f;
			ButtonSlot->SetSize(Size);
			ButtonSlot->SetPadding(FMargin(ButtonGap, 0.f));
		}
	}
	Rows->AddChildToVerticalBox(Footer);
}

UWidget* UWDLobbyWidget::BuildTeamColumn(int32 Team)
{
	using namespace WDLobbyStyle;

	FTeamColumn& Column = Teams[Team];
	UVerticalBox* ColumnBox = WidgetTree->ConstructWidget<UVerticalBox>();

	// 제목, 오른쪽에 이 팀으로 · 봇 빼기 · 봇 넣기
	UHorizontalBox* Header = WidgetTree->ConstructWidget<UHorizontalBox>();
	Column.Title = MakeText(*WidgetTree, 16, Text);
	if (UHorizontalBoxSlot* TitleSlot = Header->AddChildToHorizontalBox(Column.Title))
	{
		TitleSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		TitleSlot->SetVerticalAlignment(VAlign_Center);
	}
	Column.JoinButton = MakeButton(*WidgetTree, LOCTEXT("JoinTeam", "JOIN"), 11);
	Column.RemoveBotButton = MakeButton(*WidgetTree, LOCTEXT("RemoveBot", "- BOT"), 11);
	Column.AddBotButton = MakeButton(*WidgetTree, LOCTEXT("AddBot", "+ BOT"), 11);
	for (UButton* TeamButton : { Column.JoinButton.Get(), Column.RemoveBotButton.Get(), Column.AddBotButton.Get() })
	{
		USizeBox* Size = WidgetTree->ConstructWidget<USizeBox>();
		Size->SetWidthOverride(TeamButtonWidth);
		Size->SetHeightOverride(TeamButtonHeight);
		Size->SetContent(TeamButton);
		if (UHorizontalBoxSlot* ButtonSlot = Header->AddChildToHorizontalBox(Size))
		{
			ButtonSlot->SetVerticalAlignment(VAlign_Center);
			ButtonSlot->SetPadding(FMargin(ButtonGap, 0.f, 0.f, 0.f));
		}
	}
	if (UVerticalBoxSlot* HeaderSlot = ColumnBox->AddChildToVerticalBox(Header))
	{
		HeaderSlot->SetPadding(FMargin(0.f, 0.f, 0.f, RowSpacing));
	}

	UVerticalBox* Seats = WidgetTree->ConstructWidget<UVerticalBox>();
	ColumnBox->AddChildToVerticalBox(Seats);
	Column.Seats = Seats;

	// 동적 델리게이트는 인자가 없어 팀마다 따로 묶는다
	if (Team == 0)
	{
		Column.JoinButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleJoinTeam0);
		Column.AddBotButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleAddBot0);
		Column.RemoveBotButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleRemoveBot0);
	}
	else
	{
		Column.JoinButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleJoinTeam1);
		Column.AddBotButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleAddBot1);
		Column.RemoveBotButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleRemoveBot1);
	}
	return ColumnBox;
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
	const bool bLeader = Lobby && GetOwningPlayerState() && Lobby->GetLeader() == GetOwningPlayerState();
	const bool bStarting = Lobby && Lobby->IsStarting();
	const EWDMatchMode Mode = Lobby ? Lobby->GetMode() : EWDMatchMode::Bots;

	if (TitleText)
	{
		TitleText->SetText(WDMatchMode::GetDisplayName(Mode));
	}
	if (ModeText)
	{
		ModeText->SetText(WDMatchMode::GetDescription(Mode));
	}
	if (MapChoice)
	{
		MapChoice->SetSelected(Lobby ? Lobby->GetSelectedMap() : 0);
		MapChoice->SetIsEnabled(bLeader && !bStarting);
	}
	if (BotSkillChoice)
	{
		BotSkillChoice->SetSelected(static_cast<int32>(Lobby ? Lobby->GetBotSkill() : EWDBotSkill::Normal));
		BotSkillChoice->SetIsEnabled(bLeader && !bStarting);
	}
	for (int32 Team = 0; Team < Teams.Num(); ++Team)
	{
		RefreshTeam(Team);
	}

	ShowButton(StartButton, bLeader, bLeader && !bStarting && AreTeamsReady());
	RefreshAgents();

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

void UWDLobbyWidget::RefreshTeam(int32 Team)
{
	using namespace WDLobbyStyle;

	const FTeamColumn& Column = Teams[Team];
	const AWDLobbyGameState* Lobby = LobbyState.Get();
	const APlayerState* Me = GetOwningPlayerState();
	const AWDLobbyPlayerState* MyLobbyState = Cast<AWDLobbyPlayerState>(Me);
	const int32 MyTeam = MyLobbyState ? MyLobbyState->GetTeam() : INDEX_NONE;
	const bool bLeader = Lobby && Me && Lobby->GetLeader() == Me;
	const bool bNormal = Lobby && Lobby->GetMode() == EWDMatchMode::Normal;
	const bool bCanEdit = Lobby && !Lobby->IsStarting();

	TArray<const AWDLobbyPlayerState*> Members;
	for (const APlayerState* PlayerState : Lobby ? Lobby->PlayerArray : TArray<TObjectPtr<APlayerState>>())
	{
		const AWDLobbyPlayerState* LobbyPlayer = Cast<AWDLobbyPlayerState>(PlayerState);
		if (LobbyPlayer && !LobbyPlayer->IsOnlyASpectator() && LobbyPlayer->GetTeam() == Team)
		{
			Members.Add(LobbyPlayer);
		}
	}
	const int32 Bots = Lobby ? Lobby->GetTeamBots(Team) : 0;
	const int32 Free = FMath::Max(AWDLobbyGameMode::MaxTeamSize - Members.Num() - Bots, 0);

	if (Column.Title)
	{
		Column.Title->SetText(FText::Format(LOCTEXT("TeamTitle", "{0}  {1}/{2}"), AWDGameState::GetTeamName(Team),
			FText::AsNumber(Members.Num() + Bots), FText::AsNumber(AWDLobbyGameMode::MaxTeamSize)));
		Column.Title->SetColorAndOpacity(FSlateColor(GetTeamColor(Team, MyTeam)));
	}

	// 플레이어, 봇, 빈자리 순. 플레이어가 들고 나는 대로 다시 만든다
	if (UPanelWidget* Seats = Column.Seats)
	{
		Seats->ClearChildren();
		for (const AWDLobbyPlayerState* LobbyPlayer : Members)
		{
			FText Name = FText::AsCultureInvariant(LobbyPlayer->GetPlayerName());
			if (LobbyPlayer == Lobby->GetLeader())
			{
				Name = FText::Format(LOCTEXT("LeaderName", "{0}  (leader)"), Name);
			}
			if (const UWDAgentDefinition* Agent = LobbyPlayer->GetAgent())
			{
				Name = FText::Format(LOCTEXT("SeatAgent", "{0}  ·  {1}"), Name, Agent->DisplayName);
			}
			AddSeat(*Seats, Name,
				LobbyPlayer == Me ? Money : Text, LobbyPlayer == Me ? OwnSeat : PlayerSeat);
		}
		for (int32 Index = 0; Index < Bots; ++Index)
		{
			AddSeat(*Seats, LOCTEXT("BotSeat", "Bot"), DimText, BotSeat);
		}
		for (int32 Index = 0; Index < Free; ++Index)
		{
			AddSeat(*Seats, LOCTEXT("EmptySeat", "Empty"), FaintText, EmptySeat);
		}
	}

	ShowButton(Column.JoinButton, bNormal && MyTeam != Team, bCanEdit && Free > 0);
	ShowButton(Column.AddBotButton, bNormal && bLeader, bCanEdit && Free > 0);
	ShowButton(Column.RemoveBotButton, bNormal && bLeader, bCanEdit && Bots > 0);
}

void UWDLobbyWidget::AddSeat(UPanelWidget& Seats, const FText& Label, const FLinearColor& LabelColor, const FLinearColor& Background)
{
	using namespace WDLobbyStyle;

	UBorder* Seat = MakePanel(*WidgetTree, Background, RowPadding);
	Seat->SetVerticalAlignment(VAlign_Center);
	UTextBlock* LabelText = MakeText(*WidgetTree, 14, LabelColor);
	LabelText->SetText(Label);
	Seat->SetContent(LabelText);

	USizeBox* Height = WidgetTree->ConstructWidget<USizeBox>();
	Height->SetHeightOverride(SeatHeight);
	Height->SetContent(Seat);
	if (UVerticalBoxSlot* SeatSlot = Cast<UVerticalBoxSlot>(Seats.AddChild(Height)))
	{
		SeatSlot->SetPadding(FMargin(0.f, 2.f));
	}
}

bool UWDLobbyWidget::AreTeamsReady() const
{
	const AWDLobbyGameState* Lobby = LobbyState.Get();
	if (!Lobby)
	{
		return false;
	}
	for (int32 Team = 0; Team < AWDLobbyGameMode::NumTeams; ++Team)
	{
		bool bHasMember = Lobby->GetTeamBots(Team) > 0;
		for (const APlayerState* PlayerState : Lobby->PlayerArray)
		{
			const AWDLobbyPlayerState* LobbyPlayer = Cast<AWDLobbyPlayerState>(PlayerState);
			bHasMember |= LobbyPlayer && !LobbyPlayer->IsOnlyASpectator() && LobbyPlayer->GetTeam() == Team;
		}
		if (!bHasMember)
		{
			return false;
		}
	}
	return true;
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
		Status = FText::Format(LOCTEXT("Countdown", "The lobby is full. The match starts in {0}..."), FText::AsNumber(Seconds));
	}
	else if (!bLeader)
	{
		Status = LOCTEXT("WaitingLeader", "The match starts when the lobby is full, or when the leader starts it.");
	}
	else if (!AreTeamsReady())
	{
		Status = LOCTEXT("TeamEmpty", "Each team needs at least one player or bot. Add a bot to start.");
	}
	else
	{
		Status = Lobby->GetMode() == EWDMatchMode::Normal
			? LOCTEXT("CanStartNormal", "Wait for players, or add bots to the empty places and start when you like.")
			: LOCTEXT("CanStartBots", "Start the match when you like; bots take the empty places. It starts by itself when the team is full.");
	}
	StatusText->SetText(Status);
}

void UWDLobbyWidget::RequestBots(int32 Team, int32 Delta)
{
	if (AWDLobbyPlayerController* Controller = GetOwningPlayer<AWDLobbyPlayerController>())
	{
		Controller->ServerChangeBots(Team, Delta);
	}
}

void UWDLobbyWidget::RequestTeam(int32 Team)
{
	if (AWDLobbyPlayerController* Controller = GetOwningPlayer<AWDLobbyPlayerController>())
	{
		Controller->ServerChangeTeam(Team);
	}
}

void UWDLobbyWidget::RequestAgent(int32 Index)
{
	AWDLobbyPlayerController* Controller = GetOwningPlayer<AWDLobbyPlayerController>();
	if (Controller && CardAgents.IsValidIndex(Index))
	{
		Controller->ServerChooseAgent(CardAgents[Index]);
	}
}

void UWDLobbyWidget::RefreshAgents()
{
	const AWDLobbyGameState* Lobby = LobbyState.Get();
	const AWDLobbyPlayerState* Me = Cast<AWDLobbyPlayerState>(GetOwningPlayerState());
	// 관전자 · 팀이 아직 없는 사람은 고를 수 없다
	const bool bCanChoose = Lobby && !Lobby->IsStarting() && Me && !Me->IsOnlyASpectator() && Me->GetTeam() != INDEX_NONE;
	for (int32 Index = 0; Index < AgentCards.Num(); ++Index)
	{
		const UWDAgentDefinition* Agent = CardAgents[Index];
		const bool bChosen = Me && Me->GetAgent() == Agent;
		AgentCards[Index]->SetState(bChosen, bCanChoose && (bChosen || Lobby->CanChooseAgent(Me, Agent)));
	}
}

void UWDLobbyWidget::HandleMapChanged(int32 Index)
{
	if (AWDLobbyPlayerController* Controller = GetOwningPlayer<AWDLobbyPlayerController>())
	{
		Controller->ServerSelectMap(Index);
	}
}

void UWDLobbyWidget::HandleBotSkillChanged(int32 Index)
{
	if (AWDLobbyPlayerController* Controller = GetOwningPlayer<AWDLobbyPlayerController>())
	{
		Controller->ServerSelectBotSkill(Index);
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
	// 호스트가 나가면 모두의 로비가 닫히고 각자 메인 메뉴로 돌아간다
	const FString MainMenu = UWDMapSettings::GetMapName(GetDefault<UWDMapSettings>()->MainMenuMap);
	if (!MainMenu.IsEmpty())
	{
		UGameplayStatics::OpenLevel(this, FName(*MainMenu));
	}
}

#undef LOCTEXT_NAMESPACE

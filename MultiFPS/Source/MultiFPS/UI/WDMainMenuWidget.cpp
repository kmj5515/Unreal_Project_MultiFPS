// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/WDMainMenuWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateColorBrush.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/EditableTextBox.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/Spacer.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Game/WDGameInstance.h"
#include "Game/WDLobbyGameMode.h"
#include "Game/WDMapSettings.h"
#include "Game/WDPractice.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Online/WDSessionSubsystem.h"
#include "Settings/WDGameUserSettings.h"
#include "TimerManager.h"
#include "UI/WDLayoutHUD.h"
#include "UI/WDProfileWidget.h"
#include "UI/WDSettingsWidget.h"
#include "UI/WDUIStyle.h"

#define LOCTEXT_NAMESPACE "WDMainMenu"

namespace WDMainMenuStyle
{
	using namespace WDUIStyle;

	// 뒤의 무대(AWDMenuStage)가 비치게 옅게. 카드는 그 위에서도 글이 읽히게 어둡게
	inline const FLinearColor HomeBackdrop(0.01f, 0.015f, 0.03f, 0.15f);
	inline const FLinearColor Card(0.02f, 0.025f, 0.04f, 0.75f);
	inline const FLinearColor CardHovered(0.06f, 0.07f, 0.1f, 0.85f);
	inline const FLinearColor CardSelected(0.2f, 0.45f, 0.25f, 0.9f);
	inline const FLinearColor CardSelectedHovered(0.3f, 0.6f, 0.35f, 1.f);
	inline const FLinearColor QueueColor(1.f, 0.8f, 0.2f);

	constexpr float TopBarHeight = 64.f;
	constexpr float TopButtonWidth = 120.f;
	constexpr float TopButtonHeight = 36.f;
	constexpr float BodyPadding = 48.f;
	constexpr float CardWidth = 300.f;
	constexpr float CardHeight = 160.f;
	constexpr float CardGap = 16.f;
	constexpr float PlayWidth = 380.f;
	constexpr float PlayHeight = 72.f;
	constexpr float SideWidth = 380.f;
	constexpr float ButtonHeight = 36.f;
	constexpr float JoinButtonWidth = 90.f;
	constexpr float ButtonGap = 4.f;
	/** 매칭 시간 표시 갱신 간격(초). */
	constexpr float QueueClockInterval = 0.5f;

	void SetCardStyle(UButton* CardButton, bool bSelected)
	{
		if (CardButton)
		{
			FButtonStyle Style = CardButton->GetStyle();
			Style.SetNormal(FSlateColorBrush(bSelected ? CardSelected : Card));
			Style.SetHovered(FSlateColorBrush(bSelected ? CardSelectedHovered : CardHovered));
			Style.SetPressed(FSlateColorBrush(CardSelected));
			CardButton->SetStyle(Style);
		}
	}

	void AddFixed(UWidgetTree& Tree, UHorizontalBox& Box, UWidget* Content, float Width, float Height, const FMargin& Padding)
	{
		USizeBox* Size = Tree.ConstructWidget<USizeBox>();
		Size->SetWidthOverride(Width);
		Size->SetHeightOverride(Height);
		Size->SetContent(Content);
		if (UHorizontalBoxSlot* BoxSlot = Box.AddChildToHorizontalBox(Size))
		{
			BoxSlot->SetVerticalAlignment(VAlign_Center);
			BoxSlot->SetPadding(Padding);
		}
	}
}

UWDMainMenuWidget::UWDMainMenuWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SettingsClass = UWDSettingsWidget::StaticClass();
	ChoiceClass = UWDSettingChoiceWidget::StaticClass();
	// 메뉴 맵의 루트. 뒤에 돌아갈 곳이 없다
	CloseKeys.Reset();
}

void UWDMainMenuWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildDefaultLayout();
	}
	if (NormalModeButton)
	{
		NormalModeButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleNormalModeClicked);
	}
	if (BotsModeButton)
	{
		BotsModeButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleBotsModeClicked);
	}
	if (PlayButton)
	{
		PlayButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandlePlayClicked);
	}
	if (JoinButton)
	{
		JoinButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleJoinClicked);
	}
	if (AddressBox)
	{
		AddressBox->OnTextCommitted.AddUniqueDynamic(this, &ThisClass::HandleAddressCommitted);
	}
	if (GameRow && ChoiceClass)
	{
		GameChoice = CreateWidget<UWDSettingChoiceWidget>(this, ChoiceClass);
		if (GameChoice)
		{
			GameChoice->Setup(FText::GetEmpty(), {}, 0);
			if (UHorizontalBoxSlot* ChoiceSlot = Cast<UHorizontalBoxSlot>(GameRow->InsertChildAt(0, GameChoice)))
			{
				ChoiceSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
				ChoiceSlot->SetVerticalAlignment(VAlign_Center);
				ChoiceSlot->SetPadding(FMargin(0.f, 0.f, WDMainMenuStyle::ButtonGap, 0.f));
			}
		}
	}
	HandleGamesFound(true);
	if (FindButton)
	{
		FindButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleFindClicked);
	}
	if (JoinGameButton)
	{
		JoinGameButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleJoinGameClicked);
	}
	if (UWDSessionSubsystem* Sessions = UWDSessionSubsystem::Get(this))
	{
		Sessions->OnGamesFound.AddUObject(this, &ThisClass::HandleGamesFound);
		Sessions->OnJoinGameFailed.AddUObject(this, &ThisClass::HandleJoinGameFailed);
	}
	if (PracticeButton)
	{
		PracticeButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandlePracticeClicked);
	}
	if (SettingsButton)
	{
		SettingsButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleSettingsClicked);
	}
	if (QuitButton)
	{
		QuitButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleQuitClicked);
	}
	SelectMode(SelectedMode);
	RefreshQueue();
}

void UWDMainMenuWidget::BuildDefaultLayout()
{
	using namespace WDMainMenuStyle;

	UBorder* Root = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Root"));
	Root->SetBrushColor(HomeBackdrop);
	Root->SetPadding(FMargin(0.f));
	WidgetTree->RootWidget = Root;

	UVerticalBox* Page = WidgetTree->ConstructWidget<UVerticalBox>();
	Root->SetContent(Page);

	// 위쪽 막대: 로고, 오른쪽에 설정 · 종료
	UBorder* TopBar = MakePanel(*WidgetTree, Panel, 0.f);
	TopBar->SetPadding(FMargin(BodyPadding * 0.75f, 0.f));
	TopBar->SetVerticalAlignment(VAlign_Center);
	USizeBox* TopHeight = WidgetTree->ConstructWidget<USizeBox>();
	TopHeight->SetHeightOverride(TopBarHeight);
	TopHeight->SetContent(TopBar);
	Page->AddChildToVerticalBox(TopHeight);

	UHorizontalBox* TopRow = WidgetTree->ConstructWidget<UHorizontalBox>();
	TopBar->SetContent(TopRow);
	UTextBlock* Logo = MakeText(*WidgetTree, 26, Text);
	Logo->SetText(FText::AsCultureInvariant(TEXT("MULTIFPS")));
	if (UHorizontalBoxSlot* LogoSlot = TopRow->AddChildToHorizontalBox(Logo))
	{
		LogoSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		LogoSlot->SetVerticalAlignment(VAlign_Center);
	}
	PracticeButton = MakeQuietButton(*WidgetTree, LOCTEXT("Practice", "PRACTICE"), 13);
	AddFixed(*WidgetTree, *TopRow, PracticeButton, TopButtonWidth, TopButtonHeight, FMargin(ButtonGap, 0.f));
	SettingsButton = MakeQuietButton(*WidgetTree, LOCTEXT("Settings", "SETTINGS"), 13);
	AddFixed(*WidgetTree, *TopRow, SettingsButton, TopButtonWidth, TopButtonHeight, FMargin(ButtonGap, 0.f));
	QuitButton = MakeQuietButton(*WidgetTree, LOCTEXT("Quit", "QUIT"), 13);
	AddFixed(*WidgetTree, *TopRow, QuitButton, TopButtonWidth, TopButtonHeight, FMargin(ButtonGap, 0.f));

	// 본문: 왼쪽 모드 · 시작, 오른쪽 프로필 · 직접 참가
	UHorizontalBox* Body = WidgetTree->ConstructWidget<UHorizontalBox>();
	if (UVerticalBoxSlot* BodySlot = Page->AddChildToVerticalBox(Body))
	{
		BodySlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		BodySlot->SetPadding(FMargin(BodyPadding));
	}

	UVerticalBox* PlayColumn = WidgetTree->ConstructWidget<UVerticalBox>();
	if (UHorizontalBoxSlot* PlaySlot = Body->AddChildToHorizontalBox(PlayColumn))
	{
		PlaySlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	}

	UTextBlock* ModeHeader = MakeText(*WidgetTree, 14, DimText);
	ModeHeader->SetText(LOCTEXT("ModeHeader", "GAME MODE"));
	if (UVerticalBoxSlot* HeaderSlot = PlayColumn->AddChildToVerticalBox(ModeHeader))
	{
		HeaderSlot->SetPadding(FMargin(0.f, 0.f, 0.f, RowSpacing * 2.f));
	}
	UHorizontalBox* Cards = WidgetTree->ConstructWidget<UHorizontalBox>();
	NormalModeButton = MakeModeCard(EWDMatchMode::Normal);
	AddFixed(*WidgetTree, *Cards, NormalModeButton, CardWidth, CardHeight, FMargin(0.f, 0.f, CardGap, 0.f));
	BotsModeButton = MakeModeCard(EWDMatchMode::Bots);
	AddFixed(*WidgetTree, *Cards, BotsModeButton, CardWidth, CardHeight, FMargin(0.f));
	PlayColumn->AddChildToVerticalBox(Cards);

	// 시작 버튼은 아래쪽에
	USpacer* Gap = WidgetTree->ConstructWidget<USpacer>();
	if (UVerticalBoxSlot* GapSlot = PlayColumn->AddChildToVerticalBox(Gap))
	{
		GapSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	}
	QueueText = MakeText(*WidgetTree, 18, QueueColor);
	if (UVerticalBoxSlot* QueueSlot = PlayColumn->AddChildToVerticalBox(QueueText))
	{
		QueueSlot->SetPadding(FMargin(0.f, 0.f, 0.f, RowSpacing * 2.f));
	}
	PlayButton = MakeButton(*WidgetTree, LOCTEXT("Play", "START"), 26);
	PlayLabel = Cast<UTextBlock>(PlayButton->GetContent());
	USizeBox* PlaySize = WidgetTree->ConstructWidget<USizeBox>();
	PlaySize->SetWidthOverride(PlayWidth);
	PlaySize->SetHeightOverride(PlayHeight);
	PlaySize->SetContent(PlayButton);
	if (UVerticalBoxSlot* PlayButtonSlot = PlayColumn->AddChildToVerticalBox(PlaySize))
	{
		PlayButtonSlot->SetHorizontalAlignment(HAlign_Left);
	}
	MessageText = MakeText(*WidgetTree, 12, Text);
	MessageText->SetAutoWrapText(true);
	if (UVerticalBoxSlot* MessageSlot = PlayColumn->AddChildToVerticalBox(MessageText))
	{
		MessageSlot->SetPadding(FMargin(0.f, RowSpacing * 2.f, 0.f, 0.f));
	}

	UVerticalBox* Side = WidgetTree->ConstructWidget<UVerticalBox>();
	USizeBox* SideSize = WidgetTree->ConstructWidget<USizeBox>();
	SideSize->SetWidthOverride(SideWidth);
	SideSize->SetContent(Side);
	if (UHorizontalBoxSlot* SideSlot = Body->AddChildToHorizontalBox(SideSize))
	{
		SideSlot->SetPadding(FMargin(BodyPadding, 0.f, 0.f, 0.f));
	}

	ProfilePanel = WidgetTree->ConstructWidget<UWDProfileWidget>(UWDProfileWidget::StaticClass(), TEXT("ProfilePanel"));
	Side->AddChildToVerticalBox(ProfilePanel);

	// 직접 참가: 주소, 또는 로컬 네트워크에서 찾은 게임
	UBorder* JoinPanel = MakePanel(*WidgetTree, Panel, PanelPadding);
	if (UVerticalBoxSlot* JoinPanelSlot = Side->AddChildToVerticalBox(JoinPanel))
	{
		JoinPanelSlot->SetPadding(FMargin(0.f, PanelPadding, 0.f, 0.f));
	}
	UVerticalBox* JoinRows = WidgetTree->ConstructWidget<UVerticalBox>();
	JoinPanel->SetContent(JoinRows);
	UTextBlock* JoinHeader = MakeText(*WidgetTree, 13, DimText);
	JoinHeader->SetText(LOCTEXT("JoinHeader", "JOIN DIRECTLY"));
	JoinRows->AddChildToVerticalBox(JoinHeader);

	UHorizontalBox* AddressRow = WidgetTree->ConstructWidget<UHorizontalBox>();
	AddressBox = MakeTextBox(*WidgetTree, 13);
	AddressBox->SetHintText(LOCTEXT("AddressHint", "Address, e.g. 192.168.0.10"));
	if (UHorizontalBoxSlot* AddressSlot = AddressRow->AddChildToHorizontalBox(AddressBox))
	{
		AddressSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		AddressSlot->SetVerticalAlignment(VAlign_Center);
		AddressSlot->SetPadding(FMargin(0.f, 0.f, ButtonGap, 0.f));
	}
	JoinButton = MakeButton(*WidgetTree, LOCTEXT("Join", "JOIN"), 13);
	AddColumn(*WidgetTree, AddressRow, JoinButton, JoinButtonWidth);
	AddButtonRow(*WidgetTree, *JoinRows, AddressRow, ButtonHeight);

	FindButton = MakeButton(*WidgetTree, LOCTEXT("Find", "FIND GAMES"), 13);
	AddButtonRow(*WidgetTree, *JoinRows, FindButton, ButtonHeight);
	UHorizontalBox* FoundRow = WidgetTree->ConstructWidget<UHorizontalBox>();
	GameRow = FoundRow;
	JoinGameButton = MakeButton(*WidgetTree, LOCTEXT("JoinGame", "JOIN"), 13);
	AddColumn(*WidgetTree, FoundRow, JoinGameButton, JoinButtonWidth);
	AddButtonRow(*WidgetTree, *JoinRows, FoundRow, ButtonHeight);
}

UButton* UWDMainMenuWidget::MakeModeCard(EWDMatchMode Mode)
{
	using namespace WDMainMenuStyle;

	UButton* CardButton = MakeButton(*WidgetTree, FText::GetEmpty(), 12);
	UVerticalBox* Lines = WidgetTree->ConstructWidget<UVerticalBox>();
	UTextBlock* Name = MakeText(*WidgetTree, 22, Text);
	Name->SetText(WDMatchMode::GetDisplayName(Mode));
	Lines->AddChildToVerticalBox(Name);
	UTextBlock* Description = MakeText(*WidgetTree, 12, DimText);
	Description->SetText(WDMatchMode::GetDescription(Mode));
	Description->SetAutoWrapText(true);
	if (UVerticalBoxSlot* DescriptionSlot = Lines->AddChildToVerticalBox(Description))
	{
		DescriptionSlot->SetPadding(FMargin(0.f, RowSpacing, 0.f, 0.f));
	}
	if (UButtonSlot* LinesSlot = Cast<UButtonSlot>(CardButton->SetContent(Lines)))
	{
		LinesSlot->SetHorizontalAlignment(HAlign_Fill);
		LinesSlot->SetVerticalAlignment(VAlign_Top);
	}
	FButtonStyle Style = CardButton->GetStyle();
	Style.SetNormalPadding(FMargin(PanelPadding));
	Style.SetPressedPadding(FMargin(PanelPadding));
	CardButton->SetStyle(Style);
	return CardButton;
}

void UWDMainMenuWidget::NativeOnActivated()
{
	if (AddressBox && AddressBox->GetText().IsEmpty())
	{
		if (const UWDGameUserSettings* Settings = UWDGameUserSettings::Get())
		{
			AddressBox->SetText(FText::AsCultureInvariant(Settings->GetLastJoinAddress()));
		}
	}

	// 방금 나온 게임의 세션에서 나왔다
	if (UWDSessionSubsystem* Sessions = UWDSessionSubsystem::Get(this))
	{
		Sessions->LeaveGame();
	}

	// 접속 실패나 끊김 후 여기로 돌아왔다
	UWDGameInstance* GameInstance = Cast<UWDGameInstance>(GetGameInstance());
	const FText Error = GameInstance ? GameInstance->TakeLastError() : FText::GetEmpty();
	ShowMessage(Error, WDUIStyle::Bad);

	Super::NativeOnActivated();
}

void UWDMainMenuWidget::NativeOnDeactivated()
{
	CancelQueue();
	Super::NativeOnDeactivated();
}

void UWDMainMenuWidget::NativeDestruct()
{
	if (UWDSessionSubsystem* Sessions = UWDSessionSubsystem::Get(this))
	{
		Sessions->OnGamesFound.RemoveAll(this);
		Sessions->OnJoinGameFailed.RemoveAll(this);
	}
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearAllTimersForObject(this);
	}
	Super::NativeDestruct();
}

UWidget* UWDMainMenuWidget::NativeGetDesiredFocusTarget() const
{
	return PlayButton ? PlayButton.Get() : Super::NativeGetDesiredFocusTarget();
}

void UWDMainMenuWidget::ShowMessage(const FText& Message, const FLinearColor& Color)
{
	if (MessageText)
	{
		MessageText->SetText(Message);
		MessageText->SetColorAndOpacity(FSlateColor(Color));
	}
}

void UWDMainMenuWidget::SelectMode(EWDMatchMode Mode)
{
	SelectedMode = Mode;
	WDMainMenuStyle::SetCardStyle(NormalModeButton, Mode == EWDMatchMode::Normal);
	WDMainMenuStyle::SetCardStyle(BotsModeButton, Mode == EWDMatchMode::Bots);
}

void UWDMainMenuWidget::RefreshQueue()
{
	const bool bIdle = QueueState == EQueueState::Idle;
	if (QueueText)
	{
		const int32 Seconds = FMath::FloorToInt(FPlatformTime::Seconds() - QueueStartTime);
		FNumberFormattingOptions TwoDigits;
		TwoDigits.MinimumIntegralDigits = 2;
		QueueText->SetText(QueueState == EQueueState::Leaving ? LOCTEXT("MatchFound", "MATCH FOUND")
			: FText::Format(LOCTEXT("Queueing", "Finding a {0}   {1}:{2}"), WDMatchMode::GetDisplayName(SelectedMode),
				FText::AsNumber(Seconds / 60), FText::AsNumber(Seconds % 60, &TwoDigits)));
		QueueText->SetVisibility(bIdle ? ESlateVisibility::Hidden : ESlateVisibility::HitTestInvisible);
	}
	if (PlayLabel)
	{
		PlayLabel->SetText(bIdle ? LOCTEXT("Play", "START") : LOCTEXT("CancelQueue", "CANCEL"));
	}
	if (PlayButton)
	{
		PlayButton->SetIsEnabled(QueueState != EQueueState::Leaving);
	}
	for (UWidget* IdleOnly : { static_cast<UWidget*>(NormalModeButton.Get()), static_cast<UWidget*>(BotsModeButton.Get()),
		static_cast<UWidget*>(JoinButton.Get()), static_cast<UWidget*>(JoinGameButton.Get()), static_cast<UWidget*>(AddressBox.Get()) })
	{
		if (IdleOnly)
		{
			IdleOnly->SetIsEnabled(bIdle);
		}
	}
}

void UWDMainMenuWidget::HandlePlayClicked()
{
	if (QueueState == EQueueState::Idle)
	{
		StartQueue();
	}
	else if (QueueState == EQueueState::Searching)
	{
		CancelQueue();
	}
}

void UWDMainMenuWidget::StartQueue()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	QueueState = EQueueState::Searching;
	QueueStartTime = FPlatformTime::Seconds();
	bMinQueueTimePassed = false;
	bQueueSearchDone = true;
	ShowMessage(FText::GetEmpty(), WDUIStyle::Text);

	// 일반전은 같은 모드의 로비를 찾는다. 이미 검색 중이면 그 결과를 쓴다
	if (SelectedMode == EWDMatchMode::Normal)
	{
		if (UWDSessionSubsystem* Sessions = UWDSessionSubsystem::Get(this))
		{
			bQueueSearchDone = false;
			Sessions->FindGames();
		}
	}

	FTimerManager& TimerManager = World->GetTimerManager();
	TimerManager.SetTimer(QueueClockTimer, this, &ThisClass::RefreshQueue, WDMainMenuStyle::QueueClockInterval, true);
	TimerManager.SetTimer(MinQueueTimer, FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		bMinQueueTimePassed = true;
		TryFinishQueue();
	}), FMath::Max(MinQueueTime, KINDA_SMALL_NUMBER), false);
	RefreshQueue();
}

void UWDMainMenuWidget::CancelQueue()
{
	if (QueueState == EQueueState::Leaving)
	{
		return;
	}
	QueueState = EQueueState::Idle;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(QueueClockTimer);
		World->GetTimerManager().ClearTimer(MinQueueTimer);
	}
	RefreshQueue();
}

void UWDMainMenuWidget::TryFinishQueue()
{
	if (QueueState != EQueueState::Searching || !bMinQueueTimePassed || !bQueueSearchDone)
	{
		return;
	}
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(QueueClockTimer);
	}

	// 자리가 남은 같은 모드의 로비가 있으면 들어가고, 없으면 내가 로비를 연다
	if (SelectedMode == EWDMatchMode::Normal)
	{
		UWDSessionSubsystem* Sessions = UWDSessionSubsystem::Get(this);
		const TArray<FWDFoundGame> Games = Sessions ? Sessions->GetFoundGames() : TArray<FWDFoundGame>();
		for (int32 Index = 0; Index < Games.Num(); ++Index)
		{
			if (Games[Index].Mode == EWDMatchMode::Normal && !Games[Index].IsFull() && Sessions->JoinGame(Index))
			{
				QueueState = EQueueState::Leaving;
				ShowMessage(FText::Format(LOCTEXT("JoiningLobby", "Joining {0}'s lobby..."), FText::AsCultureInvariant(Games[Index].HostName)), WDUIStyle::Text);
				RefreshQueue();
				return;
			}
		}
	}
	HostLobby(SelectedMode);
}

void UWDMainMenuWidget::HostLobby(EWDMatchMode Mode)
{
	const FString Lobby = UWDMapSettings::GetMapName(GetDefault<UWDMapSettings>()->LobbyMap);
	if (Lobby.IsEmpty())
	{
		CancelQueue();
		ShowMessage(LOCTEXT("NoLobby", "No lobby map is set up."), WDUIStyle::Bad);
		return;
	}
	QueueState = EQueueState::Leaving;
	RefreshQueue();
	ShowMessage(Mode == EWDMatchMode::Normal ? LOCTEXT("HostingNormal", "No open lobby found. Opening a new lobby for other players...")
		: LOCTEXT("HostingBots", "Starting the lobby..."), WDUIStyle::Text);
	UGameplayStatics::OpenLevel(this, FName(*Lobby), true, FString::Printf(TEXT("listen?MaxPlayers=%d?%s=%s"),
		AWDLobbyGameMode::GetCapacity(Mode), WDMatchMode::Option, WDMatchMode::ToOptionValue(Mode)));
}

void UWDMainMenuWidget::HandleNormalModeClicked()
{
	SelectMode(EWDMatchMode::Normal);
}

void UWDMainMenuWidget::HandleBotsModeClicked()
{
	SelectMode(EWDMatchMode::Bots);
}

void UWDMainMenuWidget::HandleJoinClicked()
{
	const FString Address = AddressBox ? AddressBox->GetText().ToString().TrimStartAndEnd() : FString();
	if (Address.IsEmpty())
	{
		ShowMessage(LOCTEXT("NoAddress", "Enter the address of the game to join."), WDUIStyle::Bad);
		return;
	}
	if (UWDGameUserSettings* Settings = UWDGameUserSettings::Get())
	{
		Settings->SetLastJoinAddress(Address);
		Settings->SaveSettings();
	}
	if (APlayerController* Controller = GetOwningPlayer())
	{
		ShowMessage(FText::Format(LOCTEXT("Joining", "Connecting to {0}..."), FText::AsCultureInvariant(Address)), WDUIStyle::Text);
		Controller->ClientTravel(Address, TRAVEL_Absolute);
	}
}

void UWDMainMenuWidget::HandleAddressCommitted(const FText& InText, ETextCommit::Type CommitMethod)
{
	if (CommitMethod == ETextCommit::OnEnter && QueueState == EQueueState::Idle)
	{
		HandleJoinClicked();
	}
}

void UWDMainMenuWidget::HandleFindClicked()
{
	if (UWDSessionSubsystem* Sessions = UWDSessionSubsystem::Get(this))
	{
		bSearchStarted = true;
		ShowMessage(LOCTEXT("Searching", "Looking for games on the local network..."), WDUIStyle::Text);
		if (FindButton)
		{
			FindButton->SetIsEnabled(false);
		}
		Sessions->FindGames();
	}
}

void UWDMainMenuWidget::HandleGamesFound(bool bSucceeded)
{
	const UWDSessionSubsystem* Sessions = UWDSessionSubsystem::Get(this);
	const TArray<FWDFoundGame> Games = Sessions ? Sessions->GetFoundGames() : TArray<FWDFoundGame>();
	if (FindButton)
	{
		FindButton->SetIsEnabled(!Sessions || !Sessions->IsSearching());
	}

	TArray<FText> Names;
	for (const FWDFoundGame& Game : Games)
	{
		Names.Add(FText::Format(LOCTEXT("FoundGame", "{0}  {1}  {2}/{3}"), FText::AsCultureInvariant(Game.HostName), WDMatchMode::GetDisplayName(Game.Mode),
			FText::AsNumber(Game.Players), FText::AsNumber(Game.MaxPlayers)));
	}
	if (GameChoice)
	{
		GameChoice->Setup(FText::GetEmpty(), Names, 0);
	}
	if (GameRow)
	{
		// 기본 레이아웃은 행을 SizeBox에 담는데 그것도 제거한다
		UWidget* Shown = GameRow;
		if (USizeBox* Holder = Cast<USizeBox>(GameRow->GetParent()))
		{
			Shown = Holder;
		}
		Shown->SetVisibility(Games.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
	}

	// 매칭이 시작한 검색의 결과
	if (QueueState == EQueueState::Searching && !bQueueSearchDone && Sessions && !Sessions->IsSearching())
	{
		bQueueSearchDone = true;
		TryFinishQueue();
	}

	// 플레이어가 시작한 검색의 결과
	if (bSearchStarted && Sessions && !Sessions->IsSearching())
	{
		bSearchStarted = false;
		if (!bSucceeded)
		{
			ShowMessage(LOCTEXT("SearchFailed", "Could not look for games."), WDUIStyle::Bad);
		}
		else if (Games.IsEmpty())
		{
			ShowMessage(LOCTEXT("NoGames", "No games found on the local network."), WDUIStyle::Text);
		}
		else
		{
			ShowMessage(FText::Format(LOCTEXT("GamesFound", "{0} {0}|plural(one=game,other=games) found."), FText::AsNumber(Games.Num())), WDUIStyle::Text);
		}
	}
}

void UWDMainMenuWidget::HandleJoinGameClicked()
{
	UWDSessionSubsystem* Sessions = UWDSessionSubsystem::Get(this);
	const int32 Index = GameChoice ? GameChoice->GetSelected() : 0;
	if (Sessions && Sessions->GetFoundGames().IsValidIndex(Index) && Sessions->JoinGame(Index))
	{
		ShowMessage(FText::Format(LOCTEXT("JoiningGame", "Joining {0}..."), FText::AsCultureInvariant(Sessions->GetFoundGames()[Index].HostName)), WDUIStyle::Text);
	}
	else
	{
		HandleJoinGameFailed();
	}
}

void UWDMainMenuWidget::HandleJoinGameFailed()
{
	// 매칭이 찾은 로비에 못 들어가면 내 로비를 연다
	if (QueueState == EQueueState::Leaving && SelectedMode == EWDMatchMode::Normal)
	{
		HostLobby(EWDMatchMode::Normal);
		return;
	}
	ShowMessage(LOCTEXT("JoinGameFailed", "Could not join that game. Look for games again."), WDUIStyle::Bad);
}

void UWDMainMenuWidget::HandlePracticeClicked()
{
	const FString Practice = UWDMapSettings::GetMapName(GetDefault<UWDMapSettings>()->PracticeMap);
	if (Practice.IsEmpty())
	{
		ShowMessage(LOCTEXT("NoPracticeMap", "No practice range map is set up."), WDUIStyle::Bad);
		return;
	}
	CancelQueue();
	QueueState = EQueueState::Leaving;
	RefreshQueue();
	UGameplayStatics::OpenLevel(this, FName(*Practice), true, WDPractice::Option);
}

void UWDMainMenuWidget::HandleSettingsClicked()
{
	const APlayerController* Controller = GetOwningPlayer();
	if (AWDLayoutHUD* HUD = Controller ? Controller->GetHUD<AWDLayoutHUD>() : nullptr)
	{
		HUD->PushMenu(SettingsClass);
	}
}

void UWDMainMenuWidget::HandleQuitClicked()
{
	UKismetSystemLibrary::QuitGame(this, GetOwningPlayer(), EQuitPreference::Quit, false);
}

#undef LOCTEXT_NAMESPACE

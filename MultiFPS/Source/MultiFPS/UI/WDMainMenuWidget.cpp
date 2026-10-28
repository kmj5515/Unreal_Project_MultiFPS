// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/WDMainMenuWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/EditableTextBox.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/GameInstance.h"
#include "Game/WDGameInstance.h"
#include "Game/WDMapSettings.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Online/WDSessionSubsystem.h"
#include "Settings/WDGameUserSettings.h"
#include "UI/WDLayoutHUD.h"
#include "UI/WDProfileWidget.h"
#include "UI/WDSettingsWidget.h"
#include "UI/WDUIStyle.h"

#define LOCTEXT_NAMESPACE "WDMainMenu"

namespace WDMainMenuStyle
{
	using namespace WDUIStyle;

	constexpr float PanelWidth = 440.f;
	constexpr float ButtonHeight = 40.f;
	constexpr float JoinButtonWidth = 100.f;
	constexpr float ButtonGap = 4.f;
}

UWDMainMenuWidget::UWDMainMenuWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SettingsClass = UWDSettingsWidget::StaticClass();
	ChoiceClass = UWDSettingChoiceWidget::StaticClass();
	// The root of the menu map; there is nothing behind it to go back to
	CloseKeys.Reset();
}

void UWDMainMenuWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildDefaultLayout();
	}
	if (HostButton)
	{
		HostButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleHostClicked);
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
	if (SettingsButton)
	{
		SettingsButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleSettingsClicked);
	}
	if (QuitButton)
	{
		QuitButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleQuitClicked);
	}
}

void UWDMainMenuWidget::BuildDefaultLayout()
{
	using namespace WDMainMenuStyle;

	UBorder* Root = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Root"));
	Root->SetBrushColor(Backdrop);
	Root->SetHorizontalAlignment(HAlign_Center);
	Root->SetVerticalAlignment(VAlign_Center);
	WidgetTree->RootWidget = Root;

	// The menu, and the profile to its right
	UHorizontalBox* Columns = WidgetTree->ConstructWidget<UHorizontalBox>();
	Root->SetContent(Columns);

	UBorder* Background = WidgetTree->ConstructWidget<UBorder>();
	Background->SetBrushColor(Panel);
	Background->SetPadding(FMargin(PanelPadding));
	if (UHorizontalBoxSlot* MenuSlot = Columns->AddChildToHorizontalBox(Background))
	{
		MenuSlot->SetVerticalAlignment(VAlign_Top);
	}

	ProfilePanel = WidgetTree->ConstructWidget<UWDProfileWidget>(UWDProfileWidget::StaticClass(), TEXT("ProfilePanel"));
	if (UHorizontalBoxSlot* ProfileSlot = Columns->AddChildToHorizontalBox(ProfilePanel))
	{
		ProfileSlot->SetPadding(FMargin(PanelPadding, 0.f, 0.f, 0.f));
		ProfileSlot->SetVerticalAlignment(VAlign_Top);
	}

	USizeBox* Width = WidgetTree->ConstructWidget<USizeBox>();
	Width->SetWidthOverride(PanelWidth);
	Background->SetContent(Width);

	UVerticalBox* Rows = WidgetTree->ConstructWidget<UVerticalBox>();
	Width->SetContent(Rows);

	UTextBlock* Title = MakeText(*WidgetTree, 28, Text);
	Title->SetText(FText::AsCultureInvariant(TEXT("MULTIFPS")));
	if (UVerticalBoxSlot* TitleSlot = Rows->AddChildToVerticalBox(Title))
	{
		TitleSlot->SetPadding(FMargin(0.f, 0.f, 0.f, PanelPadding * 0.5f));
	}

	auto AddButtonRow = [this, Rows](UWidget* Content)
	{
		USizeBox* Height = WidgetTree->ConstructWidget<USizeBox>();
		Height->SetHeightOverride(ButtonHeight);
		Height->SetContent(Content);
		if (UVerticalBoxSlot* RowSlot = Rows->AddChildToVerticalBox(Height))
		{
			RowSlot->SetPadding(FMargin(0.f, RowSpacing * 0.5f));
		}
	};

	HostButton = MakeButton(*WidgetTree, LOCTEXT("Host", "HOST GAME"), 14);
	AddButtonRow(HostButton);

	// Address and join side by side
	UHorizontalBox* JoinRow = WidgetTree->ConstructWidget<UHorizontalBox>();
	AddressBox = MakeTextBox(*WidgetTree, 14);
	AddressBox->SetHintText(LOCTEXT("AddressHint", "Address, e.g. 192.168.0.10"));
	if (UHorizontalBoxSlot* AddressSlot = JoinRow->AddChildToHorizontalBox(AddressBox))
	{
		AddressSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		AddressSlot->SetVerticalAlignment(VAlign_Center);
		AddressSlot->SetPadding(FMargin(0.f, 0.f, ButtonGap, 0.f));
	}
	JoinButton = MakeButton(*WidgetTree, LOCTEXT("Join", "JOIN"), 14);
	AddColumn(*WidgetTree, JoinRow, JoinButton, JoinButtonWidth);
	AddButtonRow(JoinRow);

	// Games on the local network: search, then pick one and join it
	FindButton = MakeButton(*WidgetTree, LOCTEXT("Find", "FIND GAMES"), 14);
	AddButtonRow(FindButton);
	UHorizontalBox* FoundRow = WidgetTree->ConstructWidget<UHorizontalBox>();
	GameRow = FoundRow;
	JoinGameButton = MakeButton(*WidgetTree, LOCTEXT("JoinGame", "JOIN"), 14);
	AddColumn(*WidgetTree, FoundRow, JoinGameButton, JoinButtonWidth);
	AddButtonRow(FoundRow);

	SettingsButton = MakeButton(*WidgetTree, LOCTEXT("Settings", "SETTINGS"), 14);
	AddButtonRow(SettingsButton);
	QuitButton = MakeButton(*WidgetTree, LOCTEXT("Quit", "QUIT GAME"), 14);
	AddButtonRow(QuitButton);

	MessageText = MakeText(*WidgetTree, 12, Text);
	MessageText->SetAutoWrapText(true);
	if (UVerticalBoxSlot* MessageSlot = Rows->AddChildToVerticalBox(MessageText))
	{
		MessageSlot->SetPadding(FMargin(0.f, RowSpacing, 0.f, 0.f));
	}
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

	// Out of the session of the game just left
	if (UWDSessionSubsystem* Sessions = UWDSessionSubsystem::Get(this))
	{
		Sessions->LeaveGame();
	}

	// Back here after a failed or lost connection
	UWDGameInstance* GameInstance = Cast<UWDGameInstance>(GetGameInstance());
	const FText Error = GameInstance ? GameInstance->TakeLastError() : FText::GetEmpty();
	ShowMessage(Error, WDUIStyle::Bad);

	Super::NativeOnActivated();
}

void UWDMainMenuWidget::NativeDestruct()
{
	if (UWDSessionSubsystem* Sessions = UWDSessionSubsystem::Get(this))
	{
		Sessions->OnGamesFound.RemoveAll(this);
		Sessions->OnJoinGameFailed.RemoveAll(this);
	}
	Super::NativeDestruct();
}

UWidget* UWDMainMenuWidget::NativeGetDesiredFocusTarget() const
{
	return HostButton ? HostButton.Get() : Super::NativeGetDesiredFocusTarget();
}

void UWDMainMenuWidget::ShowMessage(const FText& Message, const FLinearColor& Color)
{
	if (MessageText)
	{
		MessageText->SetText(Message);
		MessageText->SetColorAndOpacity(FSlateColor(Color));
	}
}

void UWDMainMenuWidget::HandleHostClicked()
{
	const UWDMapSettings* MapSettings = GetDefault<UWDMapSettings>();
	const FString Lobby = UWDMapSettings::GetMapName(MapSettings->LobbyMap);
	if (Lobby.IsEmpty())
	{
		ShowMessage(LOCTEXT("NoLobby", "No lobby map is set up."), WDUIStyle::Bad);
		return;
	}
	ShowMessage(LOCTEXT("Hosting", "Starting the lobby..."), WDUIStyle::Text);
	UGameplayStatics::OpenLevel(this, FName(*Lobby), true, FString::Printf(TEXT("listen?MaxPlayers=%d"), MapSettings->MaxPlayers));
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
	if (CommitMethod == ETextCommit::OnEnter)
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
		Names.Add(FText::Format(LOCTEXT("FoundGame", "{0}  {1}/{2}"), FText::AsCultureInvariant(Game.HostName),
			FText::AsNumber(Game.Players), FText::AsNumber(Game.MaxPlayers)));
	}
	if (GameChoice)
	{
		GameChoice->Setup(FText::GetEmpty(), Names, 0);
	}
	if (GameRow)
	{
		// The default layout holds the row in a size box, which goes too
		UWidget* Shown = GameRow;
		if (USizeBox* Holder = Cast<USizeBox>(GameRow->GetParent()))
		{
			Shown = Holder;
		}
		Shown->SetVisibility(Games.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
	}

	// How the search the player started went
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
	ShowMessage(LOCTEXT("JoinGameFailed", "Could not join that game. Look for games again."), WDUIStyle::Bad);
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

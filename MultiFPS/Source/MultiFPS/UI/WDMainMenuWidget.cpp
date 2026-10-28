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
#include "Settings/WDGameUserSettings.h"
#include "UI/WDLayoutHUD.h"
#include "UI/WDProfileWidget.h"
#include "UI/WDSettingsWidget.h"
#include "UI/WDUIStyle.h"

#define LOCTEXT_NAMESPACE "WDMainMenu"

namespace WDMainMenuStyle
{
	using namespace WDUIStyle;

	constexpr float PanelWidth = 380.f;
	constexpr float ButtonHeight = 40.f;
	constexpr float JoinButtonWidth = 100.f;
	constexpr float ButtonGap = 4.f;
}

UWDMainMenuWidget::UWDMainMenuWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SettingsClass = UWDSettingsWidget::StaticClass();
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

	// Back here after a failed or lost connection
	UWDGameInstance* GameInstance = Cast<UWDGameInstance>(GetGameInstance());
	const FText Error = GameInstance ? GameInstance->TakeLastError() : FText::GetEmpty();
	ShowMessage(Error, WDUIStyle::Bad);

	Super::NativeOnActivated();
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

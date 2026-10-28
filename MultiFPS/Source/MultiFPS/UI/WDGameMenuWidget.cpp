// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/WDGameMenuWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "GameFramework/PlayerController.h"
#include "Game/WDMapSettings.h"
#include "Input/WDInputConfig.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Player/WDPlayerController.h"
#include "UI/WDLayoutHUD.h"
#include "UI/WDSettingsWidget.h"
#include "UI/WDUIStyle.h"

#define LOCTEXT_NAMESPACE "WDGameMenu"

namespace WDGameMenuStyle
{
	using namespace WDUIStyle;

	constexpr float PanelWidth = 320.f;
	constexpr float ButtonHeight = 40.f;
}

UWDGameMenuWidget::UWDGameMenuWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SettingsClass = UWDSettingsWidget::StaticClass();
}

void UWDGameMenuWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildDefaultLayout();
	}
	if (ResumeButton)
	{
		ResumeButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleResumeClicked);
	}
	if (SettingsButton)
	{
		SettingsButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleSettingsClicked);
	}
	if (LeaveButton)
	{
		LeaveButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleLeaveClicked);
	}
	if (SurrenderButton)
	{
		SurrenderButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleSurrenderClicked);
	}
	if (QuitButton)
	{
		QuitButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleQuitClicked);
	}
}

void UWDGameMenuWidget::BuildDefaultLayout()
{
	using namespace WDGameMenuStyle;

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
	Title->SetText(LOCTEXT("Title", "MENU"));
	Rows->AddChildToVerticalBox(Title);
	CloseHintText = MakeText(*WidgetTree, 11, DimText);
	if (UVerticalBoxSlot* HintSlot = Rows->AddChildToVerticalBox(CloseHintText))
	{
		HintSlot->SetPadding(FMargin(0.f, 0.f, 0.f, PanelPadding * 0.5f));
	}

	ResumeButton = MakeButton(*WidgetTree, LOCTEXT("Resume", "RESUME"), 14);
	SettingsButton = MakeButton(*WidgetTree, LOCTEXT("Settings", "SETTINGS"), 14);
	SurrenderButton = MakeButton(*WidgetTree, LOCTEXT("Surrender", "VOTE TO SURRENDER"), 14);
	LeaveButton = MakeButton(*WidgetTree, LOCTEXT("Leave", "LEAVE MATCH"), 14);
	QuitButton = MakeButton(*WidgetTree, LOCTEXT("Quit", "QUIT GAME"), 14);
	for (UButton* MenuButton : { ResumeButton.Get(), SettingsButton.Get(), SurrenderButton.Get(), LeaveButton.Get(), QuitButton.Get() })
	{
		USizeBox* Height = WidgetTree->ConstructWidget<USizeBox>();
		Height->SetHeightOverride(ButtonHeight);
		Height->SetContent(MenuButton);
		if (UVerticalBoxSlot* ButtonSlot = Rows->AddChildToVerticalBox(Height))
		{
			ButtonSlot->SetPadding(FMargin(0.f, RowSpacing * 0.5f));
		}
	}
}

UWidget* UWDGameMenuWidget::NativeGetDesiredFocusTarget() const
{
	return ResumeButton ? ResumeButton.Get() : Super::NativeGetDesiredFocusTarget();
}

const UInputAction* UWDGameMenuWidget::GetToggleAction(const UWDPlayerInputConfig& Config) const
{
	return Config.MenuAction;
}

void UWDGameMenuWidget::HandleResumeClicked()
{
	DeactivateWidget();
}

void UWDGameMenuWidget::HandleSettingsClicked()
{
	const APlayerController* Controller = GetOwningPlayer();
	if (AWDLayoutHUD* HUD = Controller ? Controller->GetHUD<AWDLayoutHUD>() : nullptr)
	{
		HUD->ToggleMenu(SettingsClass);
	}
}

void UWDGameMenuWidget::HandleSurrenderClicked()
{
	if (AWDPlayerController* Controller = GetOwningPlayer<AWDPlayerController>())
	{
		Controller->ServerVoteSurrender();
	}
	DeactivateWidget();
}

void UWDGameMenuWidget::HandleLeaveClicked()
{
	// A host leaving ends the match for everyone
	const FString MainMenu = UWDMapSettings::GetMapName(GetDefault<UWDMapSettings>()->MainMenuMap);
	if (!MainMenu.IsEmpty())
	{
		UGameplayStatics::OpenLevel(this, FName(*MainMenu));
	}
}

void UWDGameMenuWidget::HandleQuitClicked()
{
	UKismetSystemLibrary::QuitGame(this, GetOwningPlayer(), EQuitPreference::Quit, false);
}

#undef LOCTEXT_NAMESPACE

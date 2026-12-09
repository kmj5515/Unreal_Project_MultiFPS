// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/WDGameMenuWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "GameFramework/PlayerController.h"
#include "Game/WDMapSettings.h"
#include "Input/WDInputConfig.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Game/WDGameState.h"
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
	if (StandingTargetButton)
	{
		StandingTargetButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleStandingTargetClicked);
	}
	if (MovingTargetButton)
	{
		MovingTargetButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleMovingTargetClicked);
	}
	if (FightingBotButton)
	{
		FightingBotButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleFightingBotClicked);
	}
	if (RemoveBotsButton)
	{
		RemoveBotsButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleRemoveBotsClicked);
	}
	if (GiveBombButton)
	{
		GiveBombButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleGiveBombClicked);
	}
}

void UWDGameMenuWidget::NativeOnActivated()
{
	Super::NativeOnActivated();

	const AWDGameState* WDGameState = GetWorld() ? GetWorld()->GetGameState<AWDGameState>() : nullptr;
	const bool bPractice = WDGameState && WDGameState->IsPractice();
	if (PracticePanel)
	{
		PracticePanel->SetVisibility(bPractice ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}
	if (SurrenderButton)
	{
		SurrenderButton->SetVisibility(bPractice ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
	}
}

void UWDGameMenuWidget::BuildDefaultLayout()
{
	using namespace WDGameMenuStyle;

	UVerticalBox* Rows = MakeMenuPanel(*WidgetTree, PanelWidth);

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
	for (UButton* MenuButton : { ResumeButton.Get(), SettingsButton.Get(), SurrenderButton.Get() })
	{
		AddButtonRow(*WidgetTree, *Rows, MenuButton, ButtonHeight);
	}

	// 연습장 버튼: 설정과 나가기 사이. 보일지는 NativeOnActivated가 정한다
	UVerticalBox* PracticeRows = WidgetTree->ConstructWidget<UVerticalBox>();
	PracticePanel = PracticeRows;
	UTextBlock* PracticeTitle = MakeText(*WidgetTree, 12, DimText);
	PracticeTitle->SetText(LOCTEXT("PracticeTitle", "PRACTICE RANGE"));
	if (UVerticalBoxSlot* PracticeTitleSlot = PracticeRows->AddChildToVerticalBox(PracticeTitle))
	{
		PracticeTitleSlot->SetPadding(FMargin(0.f, PanelPadding * 0.5f, 0.f, PanelPadding * 0.25f));
	}
	StandingTargetButton = MakeButton(*WidgetTree, LOCTEXT("StandingTarget", "ADD STANDING TARGET"), 13);
	MovingTargetButton = MakeButton(*WidgetTree, LOCTEXT("MovingTarget", "ADD MOVING TARGET"), 13);
	FightingBotButton = MakeButton(*WidgetTree, LOCTEXT("FightingBot", "ADD ENEMY BOT"), 13);
	RemoveBotsButton = MakeButton(*WidgetTree, LOCTEXT("RemoveBots", "REMOVE ALL BOTS"), 13);
	GiveBombButton = MakeButton(*WidgetTree, LOCTEXT("GiveBomb", "GET THE BOMB"), 13);
	for (UButton* PracticeButton : { StandingTargetButton.Get(), MovingTargetButton.Get(), FightingBotButton.Get(), RemoveBotsButton.Get(), GiveBombButton.Get() })
	{
		AddButtonRow(*WidgetTree, *PracticeRows, PracticeButton, ButtonHeight);
	}
	if (UVerticalBoxSlot* PracticeSlot = Rows->AddChildToVerticalBox(PracticeRows))
	{
		PracticeSlot->SetPadding(FMargin(0.f, 0.f, 0.f, PanelPadding * 0.5f));
	}

	for (UButton* MenuButton : { LeaveButton.Get(), QuitButton.Get() })
	{
		AddButtonRow(*WidgetTree, *Rows, MenuButton, ButtonHeight);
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
	// 호스트가 나가면 모두의 매치가 끝난다
	const FString MainMenu = UWDMapSettings::GetMapName(GetDefault<UWDMapSettings>()->MainMenuMap);
	if (!MainMenu.IsEmpty())
	{
		UGameplayStatics::OpenLevel(this, FName(*MainMenu));
	}
}

void UWDGameMenuWidget::SendPracticeCommand(EWDPracticeCommand Command)
{
	if (AWDPlayerController* Controller = GetOwningPlayer<AWDPlayerController>())
	{
		Controller->ServerPracticeCommand(Command);
	}
}

void UWDGameMenuWidget::HandleQuitClicked()
{
	UKismetSystemLibrary::QuitGame(this, GetOwningPlayer(), EQuitPreference::Quit, false);
}

#undef LOCTEXT_NAMESPACE

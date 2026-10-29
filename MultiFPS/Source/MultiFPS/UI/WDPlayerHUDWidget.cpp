// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/WDPlayerHUDWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Character/WDCharacter.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Engine/World.h"
#include "Game/WDGameState.h"
#include "GameFramework/GameMode.h"
#include "Player/WDPlayerController.h"
#include "Player/WDPlayerState.h"
#include "UI/WDHUDPlayerElements.h"
#include "UI/WDHUDFeedElements.h"
#include "UI/WDHUDMatchElements.h"
#include "UI/WDHUDMapElements.h"

UWDPlayerHUDWidget::UWDPlayerHUDWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	ElementClasses =
	{
		UWDWorldMarkersWidget::StaticClass(),
		UWDMinimapWidget::StaticClass(),
		UWDCompassWidget::StaticClass(),
		UWDDamageIndicatorWidget::StaticClass(),
		UWDVitalsWidget::StaticClass(),
		UWDWeaponInfoWidget::StaticClass(),
		UWDAbilitiesWidget::StaticClass(),
		UWDSpectateWidget::StaticClass(),
		UWDCrosshairWidget::StaticClass(),
		UWDKillfeedWidget::StaticClass(),
		UWDChatLogWidget::StaticClass(),
		UWDMatchStatusWidget::StaticClass(),
		UWDMatchBannerWidget::StaticClass(),
		UWDBombWidget::StaticClass(),
		UWDNoticeWidget::StaticClass(),
		UWDScoreboardWidget::StaticClass(),
		UWDDebugStatsWidget::StaticClass(),
	};
}

void UWDPlayerHUDWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	UCanvasPanel* Root = Cast<UCanvasPanel>(WidgetTree->RootWidget);
	if (!Root)
	{
		Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("Root"));
		WidgetTree->RootWidget = Root;
	}

	for (const TSubclassOf<UWDHUDElementWidget>& ElementClass : ElementClasses)
	{
		UWDHUDElementWidget* Element = ElementClass ? CreateWidget<UWDHUDElementWidget>(this, ElementClass) : nullptr;
		if (!Element)
		{
			continue;
		}
		// Each element lays itself out over the whole screen
		if (UCanvasPanelSlot* ElementSlot = Root->AddChildToCanvas(Element))
		{
			ElementSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
			ElementSlot->SetOffsets(FMargin(0.f));
		}
		Elements.Add(Element);
	}
	SetVisibility(ESlateVisibility::SelfHitTestInvisible);
}

void UWDPlayerHUDWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (AWDPlayerController* Controller = GetOwningPlayer<AWDPlayerController>())
	{
		Controller->OnPossessedPawnChanged.AddUniqueDynamic(this, &ThisClass::HandlePossessedPawnChanged);
		Controller->OnScoreboardRequested.AddUObject(this, &ThisClass::HandleScoreboardRequested);
	}

	UWorld* World = GetWorld();
	if (AGameStateBase* GameState = World->GetGameState())
	{
		BindGameState(GameState);
	}
	else
	{
		GameStateSetHandle = World->GameStateSetEvent.AddUObject(this, &ThisClass::BindGameState);
	}
	RefreshContext();
}

void UWDPlayerHUDWidget::NativeDestruct()
{
	if (AWDPlayerController* Controller = GetOwningPlayer<AWDPlayerController>())
	{
		Controller->OnPossessedPawnChanged.RemoveDynamic(this, &ThisClass::HandlePossessedPawnChanged);
		Controller->OnScoreboardRequested.RemoveAll(this);
	}
	if (UWorld* World = GetWorld())
	{
		World->GameStateSetEvent.Remove(GameStateSetHandle);
	}
	UnbindGameState();

	for (UWDHUDElementWidget* Element : Elements)
	{
		Element->SetCharacter(nullptr);
		Element->SetPlayerState(nullptr);
		Element->SetGameState(nullptr);
	}

	Super::NativeDestruct();
}

void UWDPlayerHUDWidget::BindGameState(AGameStateBase* NewGameState)
{
	GetWorld()->GameStateSetEvent.Remove(GameStateSetHandle);

	AWDGameState* WDGameState = Cast<AWDGameState>(NewGameState);
	if (!WDGameState || BoundGameState.Get() == WDGameState)
	{
		return;
	}
	UnbindGameState();
	BoundGameState = WDGameState;
	// The local PlayerState may reach the controller after the HUD exists; it announces itself with the local team
	WDGameState->OnLocalTeamChanged.AddUObject(this, &ThisClass::HandleLocalTeamChanged);
	WDGameState->OnPhaseChanged.AddUObject(this, &ThisClass::HandlePhaseChanged);
	RefreshContext();
}

void UWDPlayerHUDWidget::UnbindGameState()
{
	if (AWDGameState* WDGameState = BoundGameState.Get())
	{
		WDGameState->OnLocalTeamChanged.RemoveAll(this);
		WDGameState->OnPhaseChanged.RemoveAll(this);
	}
	BoundGameState.Reset();
}

void UWDPlayerHUDWidget::RefreshContext()
{
	const APlayerController* Controller = GetOwningPlayer();
	AWDGameState* WDGameState = BoundGameState.Get();
	AWDPlayerState* WDPlayerState = Controller ? Controller->GetPlayerState<AWDPlayerState>() : nullptr;
	AWDCharacter* Character = Controller ? Cast<AWDCharacter>(Controller->GetPawn()) : nullptr;

	for (UWDHUDElementWidget* Element : Elements)
	{
		Element->SetGameState(WDGameState);
		Element->SetPlayerState(WDPlayerState);
		Element->SetCharacter(Character);
	}
	RefreshScoreboard();
}

void UWDPlayerHUDWidget::RefreshScoreboard()
{
	const AWDGameState* WDGameState = BoundGameState.Get();
	const bool bMatchOver = WDGameState && WDGameState->GetMatchState() == MatchState::WaitingPostMatch;
	const bool bShown = WDGameState && (bScoreboardRequested || bMatchOver);
	for (UWDHUDElementWidget* Element : Elements)
	{
		Element->SetScoreboardShown(bShown);
	}
}

void UWDPlayerHUDWidget::HandlePossessedPawnChanged(APawn* OldPawn, APawn* NewPawn)
{
	RefreshContext();
}

void UWDPlayerHUDWidget::HandleScoreboardRequested(bool bVisible)
{
	bScoreboardRequested = bVisible;
	RefreshScoreboard();
}

void UWDPlayerHUDWidget::HandleLocalTeamChanged(AWDGameState* GameState)
{
	RefreshContext();
	for (UWDHUDElementWidget* Element : Elements)
	{
		Element->NotifyLocalTeamChanged();
	}
}

void UWDPlayerHUDWidget::HandlePhaseChanged(AWDGameState* GameState)
{
	RefreshScoreboard();
}

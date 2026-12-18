// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/WDPlayerHUDWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Character/WDCharacter.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Engine/World.h"
#include "Game/WDGameState.h"
#include "Game/WDMenuStage.h"
#include "GameFramework/GameMode.h"
#include "Player/WDPlayerController.h"
#include "Player/WDPlayerState.h"
#include "UI/WDHUDAgentElements.h"
#include "UI/WDHUDPlayerElements.h"
#include "UI/WDHUDFeedElements.h"
#include "UI/WDHUDMatchElements.h"
#include "UI/WDHUDMapElements.h"

UWDPlayerHUDWidget::UWDPlayerHUDWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	ElementClasses =
	{
		// 스코프가 화면을 덮으므로 다른 요소는 그 위에 그린다
		UWDScopeWidget::StaticClass(),
		UWDNearsightWidget::StaticClass(),
		UWDHealScreenWidget::StaticClass(),
		UWDSurgeScreenWidget::StaticClass(),
		UWDWorldMarkersWidget::StaticClass(),
		UWDMinimapWidget::StaticClass(),
		// 세상 · 표시 · 미니맵은 가리고 체력 · 무기 · 피해 방향은 그 위에 보인다
		UWDFlashScreenWidget::StaticClass(),
		UWDDamageIndicatorWidget::StaticClass(),
		UWDVitalsWidget::StaticClass(),
		UWDWeaponInfoWidget::StaticClass(),
		UWDAbilitiesWidget::StaticClass(),
		UWDSpectateWidget::StaticClass(),
		UWDCrosshairWidget::StaticClass(),
		UWDKillfeedWidget::StaticClass(),
		UWDChatLogWidget::StaticClass(),
		UWDVoiceSubtitleWidget::StaticClass(),
		UWDMatchStatusWidget::StaticClass(),
		UWDMatchBannerWidget::StaticClass(),
		UWDMvpCardWidget::StaticClass(),
		UWDBombWidget::StaticClass(),
		UWDNoticeWidget::StaticClass(),
		UWDScoreboardWidget::StaticClass(),
		UWDAbilityHelpWidget::StaticClass(),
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
		// 요소가 각자 화면 전체에 레이아웃을 잡는다
		UOverlay* Holder = WidgetTree->ConstructWidget<UOverlay>();
		if (UCanvasPanelSlot* HolderSlot = Root->AddChildToCanvas(Holder))
		{
			HolderSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
			HolderSlot->SetOffsets(FMargin(0.f));
		}
		if (UOverlaySlot* ElementSlot = Holder->AddChildToOverlay(Element))
		{
			ElementSlot->SetHorizontalAlignment(HAlign_Fill);
			ElementSlot->SetVerticalAlignment(VAlign_Fill);
		}
		Holder->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		Elements.Add(Element);
		ElementHolders.Add(Holder);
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
	// 로컬 PlayerState는 HUD보다 늦게 컨트롤러에 닿을 수 있으며, 로컬 팀과 함께 스스로 알린다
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
	// 결과 화면 무대가 있으면 무대를 가리지 않게 배너 · 채팅만 남기고 점수판은 누를 때만
	const bool bHasStage = AWDMenuStage::FindStage(GetWorld(), EWDMenuStageLineup::Victory) != nullptr;
	const bool bVictoryStage = bMatchOver && bHasStage;
	// 요원 선택 화면은 바탕이 반투명이라 뒤 HUD가 비친다(무대가 없으면 불투명이라 상관없음)
	const bool bSelectStage = WDGameState && WDGameState->IsAgentSelectPhase() && bHasStage;
	const bool bShown = WDGameState && (bScoreboardRequested || (bMatchOver && !bVictoryStage));
	for (int32 Index = 0; Index < Elements.Num(); ++Index)
	{
		UWDHUDElementWidget* Element = Elements[Index];
		Element->SetScoreboardShown(bShown);
		const bool bKeep = bSelectStage ? Element->IsA<UWDChatLogWidget>()
			: (!bVictoryStage || Element->IsA<UWDMatchBannerWidget>() || Element->IsA<UWDMvpCardWidget>() || Element->IsA<UWDScoreboardWidget>()
				|| Element->IsA<UWDChatLogWidget>() || Element->IsA<UWDDebugStatsWidget>() || Element->IsA<UWDScopeWidget>())
			&& !(bMenuCovering && Element->HidesUnderMenu());
		// 투명도로 가리면 직접 그리는 요소(미니맵 등)는 투명도를 안 곱해 그대로 보이므로 감싼 상자를 접는다
		ElementHolders[Index]->SetVisibility(bKeep ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
	}
}

void UWDPlayerHUDWidget::SetMenuCovering(bool bCovering)
{
	if (bMenuCovering != bCovering)
	{
		bMenuCovering = bCovering;
		RefreshScoreboard();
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

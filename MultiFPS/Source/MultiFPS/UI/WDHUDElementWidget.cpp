// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/WDHUDElementWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Character/WDCharacter.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"
#include "Engine/World.h"
#include "Game/WDGameState.h"
#include "Player/WDPlayerController.h"
#include "Player/WDPlayerState.h"
#include "UI/WDUIStyle.h"

void UWDHUDElementWidget::SetGameState(AWDGameState* NewGameState)
{
	AWDGameState* OldGameState = CurrentGameState.Get();
	if (OldGameState != NewGameState)
	{
		CurrentGameState = NewGameState;
		OnGameStateChanged(OldGameState, NewGameState);
	}
}

void UWDHUDElementWidget::SetPlayerState(AWDPlayerState* NewPlayerState)
{
	AWDPlayerState* OldPlayerState = CurrentPlayerState.Get();
	if (OldPlayerState != NewPlayerState)
	{
		CurrentPlayerState = NewPlayerState;
		OnPlayerStateChanged(OldPlayerState, NewPlayerState);
	}
}

void UWDHUDElementWidget::SetCharacter(AWDCharacter* NewCharacter)
{
	AWDCharacter* OldCharacter = CurrentCharacter.Get();
	if (OldCharacter != NewCharacter)
	{
		CurrentCharacter = NewCharacter;
		OnCharacterChanged(OldCharacter, NewCharacter);
	}
}

void UWDHUDElementWidget::SetScoreboardShown(bool bShown)
{
	if (bScoreboardShown != bShown)
	{
		bScoreboardShown = bShown;
		OnScoreboardShownChanged();
	}
}

void UWDHUDElementWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	// 블루프린트 서브클래스가 자체 레이아웃을 쓰면 이미 루트가 있다
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("Root"));
		WidgetTree->RootWidget = Root;
		BuildDefaultLayout(*Root);
	}
	SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	ForceVolatile(PaintsEveryFrame());
}

void UWDHUDElementWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (AWDPlayerController* Controller = GetOwningPlayer<AWDPlayerController>())
	{
		BoundController = Controller;
		BindController(*Controller);
	}
}

void UWDHUDElementWidget::NativeDestruct()
{
	ClearContext();
	if (AWDPlayerController* Controller = BoundController.Get())
	{
		UnbindController(*Controller);
	}
	BoundController.Reset();

	Super::NativeDestruct();
}

void UWDHUDElementWidget::ClearContext()
{
	SetCharacter(nullptr);
	SetPlayerState(nullptr);
	SetGameState(nullptr);
}

AWDPlayerController* UWDHUDElementWidget::GetWDController() const
{
	return GetOwningPlayer<AWDPlayerController>();
}

int32 UWDHUDElementWidget::GetLocalTeam() const
{
	const AWDPlayerState* WDPlayerState = CurrentPlayerState.Get();
	return WDPlayerState ? WDPlayerState->GetTeamIndex() : INDEX_NONE;
}

double UWDHUDElementWidget::GetWorldTime() const
{
	const UWorld* World = GetWorld();
	return World ? World->GetTimeSeconds() : 0.0;
}

void UWDHUDElementWidget::StopTimer(FTimerHandle& Handle)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(Handle);
	}
	Handle.Invalidate();
}

UTextBlock* UWDHUDElementWidget::MakeText(int32 FontSize, const FLinearColor& Color)
{
	UTextBlock* TextBlock = WDUIStyle::MakeText(*WidgetTree, FontSize, Color);
	// HUD 글은 바탕 없이 3D 장면 위에 놓이는 것이 많다: 밝은 모래 · 하늘 위에서도 읽히게 그림자
	TextBlock->SetShadowOffset(FVector2D(1.f, 1.f));
	TextBlock->SetShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.8f));
	return TextBlock;
}

UProgressBar* UWDHUDElementWidget::MakeBar(const FLinearColor& Color)
{
	return WDUIStyle::MakeBar(*WidgetTree, Color);
}

UCanvasPanelSlot* UWDHUDElementWidget::AddToCanvas(UCanvasPanel& Root, UWidget* Content, const FVector2D& Anchor, const FVector2D& Alignment, const FVector2D& Offset)
{
	UCanvasPanelSlot* ContentSlot = Root.AddChildToCanvas(Content);
	if (ContentSlot)
	{
		ContentSlot->SetAnchors(FAnchors(Anchor.X, Anchor.Y));
		ContentSlot->SetAlignment(Alignment);
		ContentSlot->SetPosition(Offset);
		ContentSlot->SetAutoSize(true);
	}
	return ContentSlot;
}

void UWDHUDElementWidget::SetTextIfChanged(UTextBlock* TextBlock, const FText& NewText)
{
	if (TextBlock && !TextBlock->GetText().EqualTo(NewText))
	{
		TextBlock->SetText(NewText);
	}
}

void UWDHUDElementWidget::SetVisible(UWidget* Widget, bool bVisible)
{
	if (Widget)
	{
		const ESlateVisibility Visibility = bVisible ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed;
		if (Widget->GetVisibility() != Visibility)
		{
			Widget->SetVisibility(Visibility);
		}
	}
}

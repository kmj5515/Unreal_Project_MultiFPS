// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/WDStageNameplate.h"
#include "Blueprint/WidgetTree.h"
#include "Components/TextBlock.h"
#include "UI/WDUIStyle.h"

void UWDStageNameplate::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	if (WidgetTree && !WidgetTree->RootWidget)
	{
		NameText = WDUIStyle::MakeText(*WidgetTree, 15, WDUIStyle::Text);
		NameText->SetJustification(ETextJustify::Center);
		// 밤 무대 · 밝은 맵 어디서든 읽히게
		NameText->SetShadowOffset(FVector2D(1.f, 1.f));
		NameText->SetShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.85f));
		WidgetTree->RootWidget = NameText;
	}
}

void UWDStageNameplate::SetPlayerName(const FText& PlayerName, bool bHighlight)
{
	if (NameText)
	{
		NameText->SetText(PlayerName);
		NameText->SetColorAndOpacity(FSlateColor(bHighlight ? WDUIStyle::OwnMark : WDUIStyle::Text));
	}
	SetVisibility(PlayerName.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
}

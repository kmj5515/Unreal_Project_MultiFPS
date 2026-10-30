// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/WDGameLayout.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Input/UIActionBindingHandle.h"
#include "Widgets/CommonActivatableWidgetContainer.h"

UWDGameLayout::UWDGameLayout(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	// 화면에 올라오면 AWDHUD가 활성화한다
	bAutoActivate = false;
}

void UWDGameLayout::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	// 블루프린트 서브클래스가 자체 레이아웃을 쓰면 이미 루트가 있다
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildDefaultLayout();
	}
}

void UWDGameLayout::BuildDefaultLayout()
{
	UOverlay* Root = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("Root"));
	WidgetTree->RootWidget = Root;

	// 레이어마다 화면을 덮고, 나중에 추가한 레이어가 위에 그려진다
	auto AddLayer = [this, Root](const TCHAR* Name)
	{
		UCommonActivatableWidgetStack* Stack = WidgetTree->ConstructWidget<UCommonActivatableWidgetStack>(UCommonActivatableWidgetStack::StaticClass(), Name);
		if (UOverlaySlot* LayerSlot = Root->AddChildToOverlay(Stack))
		{
			LayerSlot->SetHorizontalAlignment(HAlign_Fill);
			LayerSlot->SetVerticalAlignment(VAlign_Fill);
		}
		return Stack;
	};
	GameLayer = AddLayer(TEXT("GameLayer"));
	MenuLayer = AddLayer(TEXT("MenuLayer"));
}

UCommonActivatableWidgetStack* UWDGameLayout::GetLayer(EWDUILayer Layer) const
{
	switch (Layer)
	{
	case EWDUILayer::Game:
		return GameLayer;
	case EWDUILayer::Menu:
		return MenuLayer;
	}
	return nullptr;
}

UCommonActivatableWidget* UWDGameLayout::PushWidgetInternal(EWDUILayer Layer, TSubclassOf<UCommonActivatableWidget> WidgetClass)
{
	UCommonActivatableWidgetStack* Stack = GetLayer(Layer);
	return Stack && WidgetClass ? Stack->AddWidget(WidgetClass) : nullptr;
}

UCommonActivatableWidget* UWDGameLayout::FindWidget(TSubclassOf<UCommonActivatableWidget> WidgetClass) const
{
	if (!WidgetClass)
	{
		return nullptr;
	}
	for (const UCommonActivatableWidgetStack* Stack : { GameLayer.Get(), MenuLayer.Get() })
	{
		if (!Stack)
		{
			continue;
		}
		for (UCommonActivatableWidget* Widget : Stack->GetWidgetList())
		{
			// 닫힌 화면은 스택이 전환을 마칠 때까지 목록에 남는다
			if (Widget && Widget->IsActivated() && Widget->IsA(WidgetClass))
			{
				return Widget;
			}
		}
	}
	return nullptr;
}

TOptional<FUIInputConfig> UWDGameLayout::GetDesiredInputConfig() const
{
	// 마우스 시점: 첫 클릭부터 캡처하고 커서는 숨겨 뷰포트에 고정한다. DefaultInput.ini와 같다
	return FUIInputConfig(ECommonInputMode::Game, EMouseCaptureMode::CapturePermanently_IncludingInitialMouseDown, EMouseLockMode::LockOnCapture);
}

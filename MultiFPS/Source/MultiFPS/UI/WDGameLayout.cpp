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
	// AWDHUD activates it once it is on screen
	bAutoActivate = false;
}

void UWDGameLayout::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	// A Blueprint subclass with its own layout already has a root
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildDefaultLayout();
	}
}

void UWDGameLayout::BuildDefaultLayout()
{
	UOverlay* Root = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("Root"));
	WidgetTree->RootWidget = Root;

	// Each layer covers the screen; layers added later draw on top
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
			// A closed screen stays in the list until its stack has transitioned away from it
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
	// Mouse look: captured from the first click, cursor hidden and locked to the viewport, as in DefaultInput.ini
	return FUIInputConfig(ECommonInputMode::Game, EMouseCaptureMode::CapturePermanently_IncludingInitialMouseDown, EMouseLockMode::LockOnCapture);
}

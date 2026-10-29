// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/WDHUDCommon.h"
#include "AbilitySystem/WDAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Camera/PlayerCameraManager.h"
#include "Character/WDAgentDefinition.h"
#include "Character/WDCharacter.h"
#include "Character/WDFirstPersonAnimComponent.h"
#include "Comms/WDChatComponent.h"
#include "Comms/WDPingComponent.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/CapsuleComponent.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/ProgressBar.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Fonts/FontMeasure.h"
#include "Game/WDBomb.h"
#include "Game/WDBombSite.h"
#include "Framework/Application/SlateApplication.h"
#include "Game/WDGameState.h"
#include "GameFramework/GameMode.h"
#include "GameplayEffectTypes.h"
#include "Input/WDInputConfig.h"
#include "Input/WDInputHelpers.h"
#include "InputAction.h"
#include "Player/WDPlayerController.h"
#include "Player/WDPlayerState.h"
#include "Rendering/DrawElements.h"
#include "RenderTimer.h"
#include "DynamicRHI.h"
#include "Settings/WDGameUserSettings.h"
#include "Styling/CoreStyle.h"
#include "UI/WDUIStyle.h"
#include "Weapon/WDEquipmentComponent.h"
#include "Weapon/WDWeapon.h"

namespace WDHUD
{
	/** A box sized to Content, Width wide when Width > 0 and Height high when Height > 0. */
	USizeBox* MakeSizeBox(UWidgetTree& Tree, UWidget* Content, float Width, float Height)
	{
		USizeBox* Box = Tree.ConstructWidget<USizeBox>();
		if (Width > 0.f)
		{
			Box->SetWidthOverride(Width);
		}
		if (Height > 0.f)
		{
			Box->SetHeightOverride(Height);
		}
		Box->SetContent(Content);
		return Box;
	}

	FText GetSlotKeyName(const AWDPlayerController* Controller, EWDWeaponSlot Slot)
	{
		static const TCHAR* const DefaultKeys[] = { TEXT("1"), TEXT("2"), TEXT("3"), TEXT("4"), TEXT("C"), TEXT("Q"), TEXT("E"), TEXT("X") };
		static_assert(UE_ARRAY_COUNT(DefaultKeys) == static_cast<int32>(EWDWeaponSlot::MAX), "A default key for every slot");

		const int32 Index = static_cast<int32>(Slot);
		const UWDPlayerInputConfig* Config = Controller ? Controller->GetInputConfig() : nullptr;
		const UInputAction* Action = Config && Config->SlotActions.IsValidIndex(Index) ? Config->SlotActions[Index].Get() : nullptr;
		return WDInput::GetMappedKeyName(Controller, Action, FText::AsCultureInvariant(DefaultKeys[Index]));
	}
}

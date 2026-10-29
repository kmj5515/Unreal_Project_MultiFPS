// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class AWDPlayerController;
class USizeBox;
class UWidget;
class UWidgetTree;
enum class EWDWeaponSlot : uint8;

namespace WDHUD
{
	// Refreshes for fades and pruning; finer than the eye notices in a fade
	constexpr float FadeInterval = 0.1f;

	/** The key of Slot as the player has it bound; the default layout's key otherwise. */
	FText GetSlotKeyName(const AWDPlayerController* Controller, EWDWeaponSlot Slot);

	/** A box sized to Content, Width wide when Width > 0 and Height high when Height > 0. */
	USizeBox* MakeSizeBox(UWidgetTree& Tree, UWidget* Content, float Width, float Height);
}

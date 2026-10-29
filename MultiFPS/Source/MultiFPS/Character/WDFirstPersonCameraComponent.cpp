// Copyright Epic Games, Inc. All Rights Reserved.

#include "Character/WDFirstPersonCameraComponent.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"

void UWDFirstPersonCameraComponent::GetCameraView(float DeltaTime, FMinimalViewInfo& DesiredView)
{
	Super::GetCameraView(DeltaTime, DesiredView);

	// Super resets the component to the control rotation only for a local player; anywhere else the shake would build up
	const APawn* OwningPawn = Cast<APawn>(GetOwner());
	const AController* OwningController = OwningPawn ? OwningPawn->GetController() : nullptr;
	if (ViewShake.IsNearlyZero() || !bUsePawnControlRotation || !OwningController || !OwningController->IsLocalPlayerController())
	{
		return;
	}

	// Turn the component itself so attached components follow
	DesiredView.Rotation += ViewShake;
	SetWorldRotation(DesiredView.Rotation);
}

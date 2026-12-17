// Copyright Epic Games, Inc. All Rights Reserved.

#include "Character/WDFirstPersonCameraComponent.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"

void UWDFirstPersonCameraComponent::GetCameraView(float DeltaTime, FMinimalViewInfo& DesiredView)
{
	Super::GetCameraView(DeltaTime, DesiredView);

	// Super는 로컬 플레이어에서만 컴포넌트를 컨트롤 회전으로 초기화하므로, 그 외에서는 흔들림이 누적된다
	const APawn* OwningPawn = Cast<APawn>(GetOwner());
	const AController* OwningController = OwningPawn ? OwningPawn->GetController() : nullptr;
	const FRotator Offset = ViewShake + ViewTilt;
	if (Offset.IsNearlyZero() || !bUsePawnControlRotation || !OwningController || !OwningController->IsLocalPlayerController())
	{
		return;
	}

	// 붙은 컴포넌트가 따라오도록 컴포넌트 자체를 돌린다
	DesiredView.Rotation += Offset;
	SetWorldRotation(DesiredView.Rotation);
}

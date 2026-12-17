// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/WDPlayerCameraManager.h"
#include "Engine/World.h"
#include "Character/WDCharacter.h"
#include "Game/WDMenuStage.h"
#include "GameFramework/Character.h"
#include "Player/WDPlayerController.h"
#include "Settings/WDGameUserSettings.h"

void AWDPlayerCameraManager::UpdateViewTarget(FTViewTarget& OutVT, float DeltaTime)
{
	const AWDPlayerController* Controller = Cast<AWDPlayerController>(GetOwningPlayerController());
	// 결과 화면 무대는 자기 카메라 그대로(시야 설정도 안 탐). 블렌드 중 떠나는 쪽은 관전 시점이라 거기서 넘어간다
	const bool bStage = Cast<AWDMenuStage>(OutVT.Target) != nullptr;
	// 이 화면에만 있는 뷰 타깃(무대 · MVP 카메라 · 하이라이트 모형)은 복제 안 한다. 죽어서 관전 중에 매치가 끝나도 관전 시점이 덮지 않게
	const bool bLocalScene = OutVT.Target && !OutVT.Target->GetIsReplicated();
	const APawn* Watched = Controller && !bLocalScene ? Controller->GetSpectatedPawn() : nullptr;
	if (Watched)
	{
		UpdateSpectateView(Watched, OutVT, DeltaTime);
	}
	else
	{
		Super::UpdateViewTarget(OutVT, DeltaTime);
		BlendDeathView(OutVT, DeltaTime);
	}

	const UWDGameUserSettings* Settings = UWDGameUserSettings::Get();
	if (Settings && !bStage)
	{
		OutVT.POV.FOV = Settings->ScaleFieldOfView(OutVT.POV.FOV);
	}
}

void AWDPlayerCameraManager::BlendDeathView(FTViewTarget& OutVT, float DeltaTime)
{
	const AWDCharacter* ViewCharacter = Cast<AWDCharacter>(OutVT.Target);
	if (!ViewCharacter || !ViewCharacter->IsDead())
	{
		LastAliveView = OutVT.POV;
		bHasAliveView = ViewCharacter != nullptr;
		DeathBlendElapsed = 0.f;
		return;
	}
	if (!bHasAliveView || DeathBlendElapsed >= DeathBlendTime)
	{
		return;
	}

	DeathBlendElapsed += DeltaTime;
	const float Alpha = FMath::InterpEaseInOut(0.f, 1.f, FMath::Min(DeathBlendElapsed / DeathBlendTime, 1.f), 2.f);
	OutVT.POV.Location = FMath::Lerp(LastAliveView.Location, OutVT.POV.Location, Alpha);
	OutVT.POV.Rotation = FQuat::Slerp(LastAliveView.Rotation.Quaternion(), OutVT.POV.Rotation.Quaternion(), Alpha).Rotator();
	OutVT.POV.FOV = FMath::Lerp(LastAliveView.FOV, OutVT.POV.FOV, Alpha);
}

void AWDPlayerCameraManager::UpdateSpectateView(const APawn* Watched, FTViewTarget& OutVT, float DeltaTime)
{
	const AWDPlayerController* Controller = CastChecked<AWDPlayerController>(GetOwningPlayerController());

	// 내 시점 회전이 아니라 팀원의 조준을 따른다. 내 것은 죽을 때 틀어진 채 남아 팀원 발밑에서 하늘을 올려다봤다
	FRotator Aim = Watched->GetBaseAimRotation();
	Aim.Pitch = FMath::Clamp(FRotator::NormalizeAxis(Aim.Pitch), -SpectateMaxPitch, SpectateMaxPitch);
	Aim.Roll = 0.f;
	const bool bNewTarget = LastWatched.Get() != Watched;
	LastWatched = Watched;
	SpectateRotation = bNewTarget ? Aim : FMath::RInterpTo(SpectateRotation, Aim, DeltaTime, SpectateTurnSpeed);

	const FRotator Rotation = SpectateRotation;
	const FVector Pivot = Watched->GetActorLocation() + FVector(0.f, 0.f, Watched->BaseEyeHeight)
		+ FRotationMatrix(Rotation).GetUnitAxis(EAxis::Y) * SpectateShoulderOffset;

	// 팀원과 시점 사이에 뭔가 있으면 그 앞까지 당긴다
	FVector Location = Pivot - Rotation.Vector() * SpectateArmLength;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(WDSpectateCamera), false, Watched);
	Params.AddIgnoredActor(Controller->GetPawn());
	FHitResult Hit;
	if (GetWorld()->SweepSingleByChannel(Hit, Pivot, Location, FQuat::Identity, ECC_Camera, FCollisionShape::MakeSphere(SpectateProbeRadius), Params))
	{
		Location = Hit.Location;
	}

	OutVT.POV.Location = Location;
	OutVT.POV.Rotation = Rotation;
	OutVT.POV.FOV = DefaultFOV;
}

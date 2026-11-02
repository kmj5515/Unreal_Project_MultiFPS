// Copyright Epic Games, Inc. All Rights Reserved.

#include "Character/WDFirstPersonAnimComponent.h"
#include "AbilitySystem/WDGameplayTags.h"
#include "AbilitySystemComponent.h"
#include "Camera/CameraComponent.h"
#include "Character/WDCharacter.h"
#include "Character/WDCharacterMovementComponent.h"
#include "Character/WDFirstPersonCameraComponent.h"
#include "GameFramework/Controller.h"
#include "MultiFPS.h"
#include "Weapon/WDEquipmentComponent.h"
#include "Weapon/WDWeapon.h"

namespace WDFirstPersonAnim
{
	// 스프링은 이 값 이하의 단위로 진행해, 긴 프레임에도 발산하지 않게 한다
	constexpr float MaxSpringStep = 1.f / 120.f;
	// 긴 끊김은 따라잡지 않고 모션이 그대로 이어진다
	constexpr float MaxDeltaTime = 0.1f;

	FRotator ToRotator(const FVector& PitchYawRoll)
	{
		return FRotator(PitchYawRoll.X, PitchYawRoll.Y, PitchYawRoll.Z);
	}
}

void FWDSpringVector::Update(float DeltaTime, float Stiffness, float Damping)
{
	const int32 Steps = FMath::Max(1, FMath::CeilToInt(DeltaTime / WDFirstPersonAnim::MaxSpringStep));
	const float Step = DeltaTime / Steps;
	for (int32 Index = 0; Index < Steps; ++Index)
	{
		Velocity += (-Stiffness * Value - Damping * Velocity) * Step;
		Value += Velocity * Step;
	}
}

UWDFirstPersonAnimComponent::UWDFirstPersonAnimComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	// 이동 뒤에 해서 속도와 착지가 이번 프레임 값이 되게 한다
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
	SetIsReplicatedByDefault(false);
}

void UWDFirstPersonAnimComponent::BeginPlay()
{
	Super::BeginPlay();

	Character = Cast<AWDCharacter>(GetOwner());
	if (const AWDCharacter* OwnerCharacter = Character.Get())
	{
		BaseFieldOfView = OwnerCharacter->GetFirstPersonCamera()->FieldOfView;
		LastControlRotation = OwnerCharacter->GetControlRotation();
	}
}

void UWDFirstPersonAnimComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	AWDCharacter* OwnerCharacter = Character.Get();
	if (!OwnerCharacter || !OwnerCharacter->IsLocallyControlled() || !OwnerCharacter->IsPlayerControlled() || OwnerCharacter->IsDead() || DeltaTime <= 0.f)
	{
		SetScoped(false);
		return;
	}

	DeltaTime = FMath::Min(DeltaTime, WDFirstPersonAnim::MaxDeltaTime);
	Time += DeltaTime;

	const AWDWeapon* Weapon = OwnerCharacter->GetEquipment()->GetCurrentWeapon();
	const UAbilitySystemComponent* AbilitySystem = OwnerCharacter->GetAbilitySystemComponent();
	const bool bReloading = AbilitySystem && AbilitySystem->HasMatchingGameplayTag(WDGameplayTags::State_Reloading);

	UpdateWeaponEvents(Weapon, bReloading, DeltaTime);
	UpdateAimRecoil(DeltaTime);
	UpdateViewShake(DeltaTime);

	const float AimBlend = UpdateAim(*OwnerCharacter, Weapon, bReloading, DeltaTime);
	const float MotionScale = FMath::Lerp(1.f, AimMotionScale, AimBlend);

	FVector Location = FVector::ZeroVector;
	FRotator Rotation = FRotator::ZeroRotator;
	AddBreathingAndBob(*OwnerCharacter, DeltaTime, MotionScale, Location, Rotation);
	AddLookSway(*OwnerCharacter, DeltaTime, MotionScale, Rotation);
	AddJump(*OwnerCharacter, DeltaTime, FMath::Lerp(1.f, 0.5f, AimBlend), Location, Rotation);

	// 포즈
	Location += ReloadOffset * ReloadWeight;
	Rotation += ReloadRotation * ReloadWeight;

	const float Lowered = 1.f - FMath::SmoothStep(0.f, 1.f, EquipAlpha);
	Location += LoweredOffset * Lowered;
	Rotation += LoweredRotation * Lowered;

	// 반동
	RecoilLocation.Update(DeltaTime, RecoilStiffness, RecoilDamping);
	RecoilRotation.Update(DeltaTime, RecoilStiffness, RecoilDamping);
	const float RecoilScale = FMath::Lerp(1.f, AimRecoilScale, AimBlend);
	Location += RecoilLocation.Value * RecoilScale;
	Rotation += WDFirstPersonAnim::ToRotator(RecoilRotation.Value) * RecoilScale;

	// 조준하면 무기 조준기가 시점 축에 놓이고, 회전은 조준기를 중심으로 돌아 제자리에 머문다
	const FVector Sight = Weapon ? Weapon->SightLocation : RotationPivot;
	const FVector AimOffset = FVector(AimSightDistance - Sight.X, -Sight.Y, -Sight.Z) * AimBlend;
	const FVector Pivot = FMath::Lerp(RotationPivot, FVector(AimSightDistance, 0.f, 0.f), AimBlend);
	const FQuat RigRotation = Rotation.Quaternion();
	const FVector RigLocation = RigRotation.RotateVector(AimOffset - Pivot) + Pivot + Location;

	OwnerCharacter->GetFirstPersonRig()->SetRelativeLocationAndRotation(RigLocation, RigRotation);

	const float AimFieldOfView = Weapon ? Weapon->GetAimFieldOfView(BaseFieldOfView) : BaseFieldOfView;
	OwnerCharacter->GetFirstPersonCamera()->SetFieldOfView(FMath::Lerp(BaseFieldOfView, AimFieldOfView, AimBlend));

	SetScoped(Weapon && Weapon->HasScope() && AimBlend >= ScopeInAlpha);
}

void UWDFirstPersonAnimComponent::SetComponentTickEnabled(bool bEnabled)
{
	Super::SetComponentTickEnabled(bEnabled);
	if (!bEnabled)
	{
		SetScoped(false);
	}
}

void UWDFirstPersonAnimComponent::SetScoped(bool bNewScoped)
{
	if (bScoped == bNewScoped)
	{
		return;
	}
	bScoped = bNewScoped;
	// 스코프 화면이 시야를 덮으므로 팔과 무기가 확대돼 보이지 않게 숨긴다
	if (AWDCharacter* OwnerCharacter = Character.Get())
	{
		OwnerCharacter->GetFirstPersonRig()->SetHiddenInGame(bScoped, true);
	}
	OnScopedChanged.Broadcast();
}

float UWDFirstPersonAnimComponent::UpdateAim(const AWDCharacter& OwnerCharacter, const AWDWeapon* Weapon, bool bReloading, float DeltaTime)
{
	// 조준기가 부드럽게 자리 잡도록 보간한다
	const bool bAiming = Weapon && OwnerCharacter.IsAiming() && !bReloading && EquipAlpha >= 1.f;
	const float AimRate = 1.f / FMath::Max(Weapon ? Weapon->AimTime : 0.2f, 0.01f);
	const float OldAimAlpha = AimAlpha;
	AimAlpha = FMath::FInterpConstantTo(AimAlpha, bAiming ? 1.f : 0.f, DeltaTime, AimRate);
	if (AimAlpha != OldAimAlpha && !bAimAlphaMoving)
	{
		bAimAlphaMoving = true;
		OnAimAlphaMoving.Broadcast();
	}
	else if (AimAlpha == OldAimAlpha)
	{
		bAimAlphaMoving = false;
	}
	return FMath::SmoothStep(0.f, 1.f, AimAlpha);
}

void UWDFirstPersonAnimComponent::AddBreathingAndBob(const AWDCharacter& OwnerCharacter, float DeltaTime, float Scale, FVector& Location, FRotator& Rotation)
{
	const float Breath = FMath::Sin(UE_TWO_PI * BreathFrequency * Time);
	Location.Z += Breath * BreathAmplitude * Scale;
	Rotation.Pitch += Breath * BreathAmplitude * 0.5f * Scale;

	// 걷기 흔들림: 8자 모양으로, 한 사이클에 좌우 한 번 · 상하 두 번
	const UWDCharacterMovementComponent* Movement = OwnerCharacter.GetWDMovement();
	const float SpeedRatio = Movement->MaxWalkSpeed > 0.f ? OwnerCharacter.GetVelocity().Size2D() / Movement->MaxWalkSpeed : 0.f;
	const float TargetBobWeight = Movement->IsMovingOnGround() ? FMath::Min(SpeedRatio, 2.f) : 0.f;
	BobWeight = FMath::FInterpTo(BobWeight, TargetBobWeight, DeltaTime, 10.f);
	BobPhase = FMath::Fmod(BobPhase + UE_TWO_PI * BobFrequency * FMath::Max(SpeedRatio, 0.5f) * DeltaTime, UE_TWO_PI);
	const float BobScale = BobWeight * Scale;
	Location.Y += FMath::Sin(BobPhase) * BobHorizontal * BobScale;
	Location.Z += FMath::Sin(2.f * BobPhase) * BobVertical * BobScale;
	Rotation.Roll += FMath::Sin(BobPhase) * 1.5f * BobScale;
	Rotation.Yaw += FMath::Cos(BobPhase) * 0.8f * BobScale;
}

void UWDFirstPersonAnimComponent::AddLookSway(const AWDCharacter& OwnerCharacter, float DeltaTime, float Scale, FRotator& Rotation)
{
	const FRotator ControlRotation = OwnerCharacter.GetControlRotation();
	const FRotator LookDelta = (ControlRotation - LastControlRotation).GetNormalized();
	LastControlRotation = ControlRotation;
	const FRotator TargetSway(
		FMath::Clamp(-LookDelta.Pitch / DeltaTime * LookSwayScale, -MaxLookSway, MaxLookSway),
		FMath::Clamp(-LookDelta.Yaw / DeltaTime * LookSwayScale, -MaxLookSway, MaxLookSway),
		FMath::Clamp(-LookDelta.Yaw / DeltaTime * LookSwayScale * 0.5f, -MaxLookSway, MaxLookSway));
	LookSway = FMath::RInterpTo(LookSway, TargetSway, DeltaTime, 10.f);
	Rotation += LookSway * Scale;
}

void UWDFirstPersonAnimComponent::AddJump(const AWDCharacter& OwnerCharacter, float DeltaTime, float Scale, FVector& Location, FRotator& Rotation)
{
	const UWDCharacterMovementComponent* Movement = OwnerCharacter.GetWDMovement();
	const float VerticalSpeed = OwnerCharacter.GetVelocity().Z;
	const bool bFalling = Movement->IsFalling();
	const float TargetAirborne = bFalling ? FMath::Clamp(-VerticalSpeed * AirborneOffsetScale, -3.f, 3.f) : 0.f;
	AirborneOffset = FMath::FInterpTo(AirborneOffset, TargetAirborne, DeltaTime, 8.f);
	if (bWasFalling && Movement->IsMovingOnGround())
	{
		LandingKick.Velocity.Z -= FMath::Clamp(-LastVerticalSpeed, 0.f, 1500.f) * LandingKickScale;
	}
	bWasFalling = bFalling;
	LastVerticalSpeed = VerticalSpeed;
	LandingKick.Update(DeltaTime, LandingStiffness, LandingDamping);
	Location.Z += (AirborneOffset + LandingKick.Value.Z) * Scale;
	Rotation.Pitch += LandingKick.Value.Z * Scale;
}

void UWDFirstPersonAnimComponent::AddViewShake(float Strength)
{
	ViewShakeStrength = FMath::Min(ViewShakeStrength + FMath::Max(Strength, 0.f), 1.f);
	UE_LOGF(LogMultiFPS, Verbose, "View shake %.2f, now %.2f", Strength, ViewShakeStrength);
}

void UWDFirstPersonAnimComponent::UpdateAimRecoil(float DeltaTime)
{
	AController* Controller = Character->GetController();
	if (!Controller)
	{
		return;
	}

	FRotator ControlRotation = Controller->GetControlRotation();
	const float ControlPitch = FRotator::NormalizeAxis(ControlRotation.Pitch);

	// 오르는 것을 거스르는 만큼 내려올 양에서 빼서, 시점이 플레이어가 둔 곳 아래로 내려가지 않게 한다
	const float PlayerPitchInput = FRotator::NormalizeAxis(ControlPitch - LastRecoilControlPitch);
	if (PlayerPitchInput < 0.f)
	{
		RaisedAimPitch = FMath::Max(RaisedAimPitch + PlayerPitchInput, 0.f);
	}

	// 발사마다의 킥을 몇 프레임에 나눠 준다
	const FVector2D Applied = PendingAimRecoil * FMath::Min(DeltaTime * AimRecoilApplySpeed, 1.f);
	PendingAimRecoil -= Applied;
	RaisedAimPitch += Applied.X;
	float PitchChange = Applied.X;

	const AWDWeapon* Weapon = LastWeapon.Get();
	const double Now = GetWorld()->GetTimeSeconds();
	const bool bFiring = Weapon && Weapon->GetLastFireTime() >= 0.0 && Now - Weapon->GetLastFireTime() < AimRecoilRecoveryDelay;
	if (!bFiring && PendingAimRecoil.IsNearlyZero() && RaisedAimPitch > 0.f)
	{
		const float Settled = RaisedAimPitch - FMath::FInterpTo(RaisedAimPitch, 0.f, DeltaTime, AimRecoilRecoverySpeed);
		RaisedAimPitch -= Settled;
		PitchChange -= Settled;
	}

	if (!FMath::IsNearlyZero(PitchChange) || !FMath::IsNearlyZero(Applied.Y))
	{
		ControlRotation.Pitch = FMath::Clamp(ControlPitch + PitchChange, -89.f, 89.f);
		ControlRotation.Yaw += Applied.Y;
		Controller->SetControlRotation(ControlRotation);
	}
	LastRecoilControlPitch = FRotator::NormalizeAxis(ControlRotation.Pitch);
}

void UWDFirstPersonAnimComponent::UpdateViewShake(float DeltaTime)
{
	ViewShakeStrength = FMath::Max(ViewShakeStrength - ViewShakeDecay * DeltaTime, 0.f);

	// 제곱해서 작은 흔들림은 작게, 큰 흔들림은 처음에 빨리 사라지게 한다. 퍼린 노이즈는 거의 +-0.5를 넘지 않아 두 배로 한다
	const float Amount = FMath::Square(ViewShakeStrength) * MaxViewShake * 2.f;
	const float Phase = Time * ViewShakeFrequency;
	UWDFirstPersonCameraComponent* Camera = Cast<UWDFirstPersonCameraComponent>(Character->GetFirstPersonCamera());
	if (!Camera)
	{
		return;
	}
	Camera->ViewShake = FRotator(
		FMath::PerlinNoise1D(Phase) * Amount,
		FMath::PerlinNoise1D(Phase + 37.f) * Amount,
		FMath::PerlinNoise1D(Phase + 71.f) * Amount * 0.5f);
}

void UWDFirstPersonAnimComponent::UpdateWeaponEvents(const AWDWeapon* Weapon, bool bReloading, float DeltaTime)
{
	// 새 무기는 시야 아래에서 올라온다
	if (Weapon != LastWeapon.Get())
	{
		LastWeapon = Weapon;
		EquipAlpha = Weapon ? 0.f : 1.f;
		LastFireTime = Weapon ? Weapon->GetLastFireTime() : -1.0;
		RecoilLocation.Reset();
		RecoilRotation.Reset();
		PendingAimRecoil = FVector2D::ZeroVector;
		bWasReloading = false;
	}
	EquipAlpha = FMath::Min(EquipAlpha + DeltaTime / EquipTime, 1.f);

	if (!Weapon)
	{
		ReloadWeight = FMath::FInterpTo(ReloadWeight, 0.f, DeltaTime, 12.f);
		return;
	}

	// 발사마다 스프링이 뒤, 위, 약간 무작위 옆으로 찬다
	if (Weapon->GetLastFireTime() != LastFireTime)
	{
		LastFireTime = Weapon->GetLastFireTime();
		RecoilLocation.Velocity += FVector(-Weapon->RecoilKickBack, FMath::FRandRange(-0.2f, 0.2f) * Weapon->RecoilKickBack, 0.f);
		RecoilRotation.Velocity += FVector(Weapon->RecoilPitch, FMath::FRandRange(-1.f, 1.f) * Weapon->RecoilYaw, FMath::FRandRange(-1.f, 1.f) * Weapon->RecoilYaw);

		// 조준 자체도 올리며, 조준 중이면 덜 올린다
		const float AimScale = FMath::Lerp(1.f, AimRecoilScale, FMath::SmoothStep(0.f, 1.f, AimAlpha));
		PendingAimRecoil += Weapon->GetSprayKick(Weapon->GetSprayShotIndex()) * AimScale;
	}

	// 재장전: 무기를 안쪽으로 기울이고, 탄창이 들어갈 때 덜컥하고, 끝에 다시 올린다
	if (bReloading && !bWasReloading)
	{
		ReloadElapsed = 0.f;
		bReloadInsertDone = false;
	}
	bWasReloading = bReloading;

	float TargetReloadWeight = 0.f;
	if (bReloading)
	{
		ReloadElapsed += DeltaTime;
		const float Progress = Weapon->GetLastReloadDuration() > 0.f ? ReloadElapsed / Weapon->GetLastReloadDuration() : 1.f;
		TargetReloadWeight = FMath::SmoothStep(0.f, 0.25f, Progress) * (1.f - FMath::SmoothStep(0.8f, 1.f, Progress));

		if (!bReloadInsertDone && Progress >= ReloadInsertTime)
		{
			bReloadInsertDone = true;
			RecoilLocation.Velocity.Z += 60.f;
			RecoilRotation.Velocity.X += 80.f;
		}
	}
	ReloadWeight = FMath::FInterpTo(ReloadWeight, TargetReloadWeight, DeltaTime, 12.f);
}

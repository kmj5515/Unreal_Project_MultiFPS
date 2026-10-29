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
	// Springs are stepped at no more than this, so a long frame cannot make them blow up
	constexpr float MaxSpringStep = 1.f / 120.f;
	// Long hitches are not caught up on; the motion just continues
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
	// After movement, so velocity and landing are this frame's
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

	// Poses
	Location += ReloadOffset * ReloadWeight;
	Rotation += ReloadRotation * ReloadWeight;

	const float Lowered = 1.f - FMath::SmoothStep(0.f, 1.f, EquipAlpha);
	Location += LoweredOffset * Lowered;
	Rotation += LoweredRotation * Lowered;

	// Recoil
	RecoilLocation.Update(DeltaTime, RecoilStiffness, RecoilDamping);
	RecoilRotation.Update(DeltaTime, RecoilStiffness, RecoilDamping);
	const float RecoilScale = FMath::Lerp(1.f, AimRecoilScale, AimBlend);
	Location += RecoilLocation.Value * RecoilScale;
	Rotation += WDFirstPersonAnim::ToRotator(RecoilRotation.Value) * RecoilScale;

	// Aim moves the weapon's sight onto the view axis; rotations then turn around the sight, so it stays put
	const FVector Sight = Weapon ? Weapon->SightLocation : RotationPivot;
	const FVector AimOffset = FVector(AimSightDistance - Sight.X, -Sight.Y, -Sight.Z) * AimBlend;
	const FVector Pivot = FMath::Lerp(RotationPivot, FVector(AimSightDistance, 0.f, 0.f), AimBlend);
	const FQuat RigRotation = Rotation.Quaternion();
	const FVector RigLocation = RigRotation.RotateVector(AimOffset - Pivot) + Pivot + Location;

	OwnerCharacter->GetFirstPersonRig()->SetRelativeLocationAndRotation(RigLocation, RigRotation);

	const float AimFieldOfView = Weapon ? Weapon->AimFOV : BaseFieldOfView;
	OwnerCharacter->GetFirstPersonCamera()->SetFieldOfView(FMath::Lerp(BaseFieldOfView, AimFieldOfView, AimBlend));
}

float UWDFirstPersonAnimComponent::UpdateAim(const AWDCharacter& OwnerCharacter, const AWDWeapon* Weapon, bool bReloading, float DeltaTime)
{
	// Eased so the sight settles into place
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

	// Walk bob: a figure eight, side to side once and up and down twice per cycle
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

	// Pulling down against the climb uses up that much of what would settle back, so the view never drops below where the player put it
	const float PlayerPitchInput = FRotator::NormalizeAxis(ControlPitch - LastRecoilControlPitch);
	if (PlayerPitchInput < 0.f)
	{
		RaisedAimPitch = FMath::Max(RaisedAimPitch + PlayerPitchInput, 0.f);
	}

	// Spread each shot's kick over a few frames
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

	// Squared, so small shakes stay small and big ones die away quickly at first. Perlin noise rarely leaves +-0.5, hence the doubling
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
	// A new weapon is raised from below the view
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

	// Each shot kicks the springs back, up and a little to a random side
	if (Weapon->GetLastFireTime() != LastFireTime)
	{
		LastFireTime = Weapon->GetLastFireTime();
		RecoilLocation.Velocity += FVector(-Weapon->RecoilKickBack, FMath::FRandRange(-0.2f, 0.2f) * Weapon->RecoilKickBack, 0.f);
		RecoilRotation.Velocity += FVector(Weapon->RecoilPitch, FMath::FRandRange(-1.f, 1.f) * Weapon->RecoilYaw, FMath::FRandRange(-1.f, 1.f) * Weapon->RecoilYaw);

		// And raise the aim itself, less when aimed
		const float AimScale = FMath::Lerp(1.f, AimRecoilScale, FMath::SmoothStep(0.f, 1.f, AimAlpha));
		PendingAimRecoil += Weapon->GetSprayKick(Weapon->GetSprayShotIndex()) * AimScale;
	}

	// Reload: tilt the weapon in, jolt when the magazine goes in, bring it back up at the end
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
		const float Progress = Weapon->ReloadTime > 0.f ? ReloadElapsed / Weapon->ReloadTime : 1.f;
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

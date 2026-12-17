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

	// 팔째 도는 리그는 어깨 근처를 중심으로 조금만 당겨 오고, 옆면을 보이는 기울임은 손목(손 회전)으로
	DefaultInspectMotion.Pivot = FVector(-5.f, 20.f, -28.f);
	DefaultInspectMotion
		.Add(0.f, FVector::ZeroVector, FRotator::ZeroRotator)
		.Add(0.45f, FVector(-2.f, -3.f, 3.f), FRotator(4.f, -18.f, 0.f), FRotator(0.f, 0.f, 45.f))
		.Add(1.5f, FVector(-2.f, -3.f, 3.f), FRotator(6.f, -20.f, 0.f), FRotator(0.f, 0.f, 50.f))
		.Add(2.f, FVector(-2.f, -2.f, 4.f), FRotator(10.f, -6.f, 0.f), FRotator(0.f, 0.f, -40.f))
		.Add(3.f, FVector(-2.f, -2.f, 4.f), FRotator(12.f, -5.f, 0.f), FRotator(0.f, 0.f, -45.f))
		.Add(3.5f, FVector::ZeroVector, FRotator::ZeroRotator);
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
	const bool bViewed = OwnerCharacter && (OwnerCharacter->IsPuppetFirstPerson() || (OwnerCharacter->IsLocallyControlled() && OwnerCharacter->IsPlayerControlled()));
	if (!bViewed || OwnerCharacter->IsDead() || DeltaTime <= 0.f)
	{
		SetScoped(false);
		if (BombActionWeight > 0.f)
		{
			BombActionWeight = 0.f;
			SetBombViewTilt(0.f);
		}
		return;
	}

	DeltaTime = FMath::Min(DeltaTime, WDFirstPersonAnim::MaxDeltaTime);
	Time += DeltaTime;

	const AWDWeapon* Weapon = OwnerCharacter->GetEquipment()->GetCurrentWeapon();
	const UAbilitySystemComponent* AbilitySystem = OwnerCharacter->GetAbilitySystemComponent();
	const bool bReloading = OwnerCharacter->IsPuppetReloading() || (AbilitySystem && AbilitySystem->HasMatchingGameplayTag(WDGameplayTags::State_Reloading));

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

	const float Lowered = bLoweredEquip ? 1.f - FMath::SmoothStep(0.f, 1.f, EquipAlpha) : 0.f;
	Location += LoweredOffset * Lowered;
	Rotation += LoweredRotation * Lowered;

	AddBombAction(*OwnerCharacter, DeltaTime, Location, Rotation);

	if (bInspecting && (bReloading || AimAlpha > 0.f))
	{
		PlayMotion(FWDFirstPersonMotion());
	}
	AddMotion(Weapon, DeltaTime, Location, Rotation);

	// 반동
	RecoilLocation.Update(DeltaTime, RecoilStiffness, RecoilDamping);
	RecoilRotation.Update(DeltaTime, RecoilStiffness, RecoilDamping);
	const float RecoilScale = FMath::Lerp(1.f, AimRecoilScale, AimBlend);
	Location += RecoilLocation.Value * RecoilScale;
	Rotation += WDFirstPersonAnim::ToRotator(RecoilRotation.Value) * RecoilScale;

	// 조준하면 무기 조준기가 시점 축에 놓이고, 회전은 조준기를 중심으로 돌아 제자리에 머문다
	const FVector Sight = Weapon ? Weapon->GetSightLocation() : RotationPivot;
	const float EyeDistance = Weapon ? Weapon->GetAimEyeDistance(AimSightDistance) : AimSightDistance;
	const FVector AimOffset = FVector(EyeDistance - Sight.X, -Sight.Y, -Sight.Z) * AimBlend;
	const FVector Pivot = FMath::Lerp(RotationPivot, FVector(EyeDistance, 0.f, 0.f), AimBlend);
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
	// 모형(하이라이트)은 이동을 꺼 둬 이동 모드가 없고 넣은 속도만 있으므로 땅에 있는 것으로 본다
	const bool bGrounded = Movement->IsMovingOnGround() || OwnerCharacter.IsPuppetFirstPerson();
	const float TargetBobWeight = bGrounded ? FMath::Min(SpeedRatio, 2.f) : 0.f;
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
	// 모형은 컨트롤러가 없어 재생이 넣은 몸 방향 · 원격 피치를 본다
	const FRotator ControlRotation = OwnerCharacter.IsPuppetFirstPerson() ? OwnerCharacter.GetBaseAimRotation() : OwnerCharacter.GetControlRotation();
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

void UWDFirstPersonAnimComponent::AddBombAction(const AWDCharacter& OwnerCharacter, float DeltaTime, FVector& Location, FRotator& Rotation)
{
	// 앉기로 시점이 내려간 데 더해 리그를 앞 아래로 내리고 숙인다: 설치는 든 폭탄을 바닥 쪽으로, 해체는 편 두 손을(무기는 숨음).
	// 손 자체의 번갈아 누르는 움직임은 팔 애님(UWDFirstPersonArmsAnimInstance)이 하고, 여기선 리그가 그 박자에 맞춰 조금 눌린다
	const EWDBombAction Action = OwnerCharacter.GetBombAction();
	// 해체가 끝나면 숨었던 무기가 그 자리에 갑자기 나타나지 않게 다시 꺼낸다(다음 틱 UpdateWeaponEvents가 꺼내는 동작)
	if (LastBombAction == EWDBombAction::Defuse && Action != EWDBombAction::Defuse)
	{
		LastWeapon.Reset();
	}
	LastBombAction = Action;
	BombActionWeight = FMath::FInterpTo(BombActionWeight, Action != EWDBombAction::None ? 1.f : 0.f, DeltaTime, 8.f);
	if (Action != EWDBombAction::None)
	{
		BombViewTarget = OwnerCharacter.GetBombActionTarget();
	}
	if (BombActionWeight <= KINDA_SMALL_NUMBER)
	{
		BombActionWeight = 0.f;
		SetBombViewTilt(0.f);
		return;
	}
	const float Weight = FMath::SmoothStep(0.f, 1.f, BombActionWeight);

	// 시점을 폭탄 자리로 숙인다(3인칭에서 상체를 숙여 바닥을 보는 것과 맞춤). 리그가 카메라에 붙어 있어 손과 폭탄도 같이 내려간다
	const FVector ToTarget = BombViewTarget - OwnerCharacter.GetFirstPersonCamera()->GetComponentLocation();
	const float TargetPitch = FMath::RadiansToDegrees(FMath::Atan2(ToTarget.Z, ToTarget.Size2D()));
	const float ControlPitch = FRotator::NormalizeAxis(OwnerCharacter.GetControlRotation().Pitch);
	SetBombViewTilt(FMath::Clamp(TargetPitch - ControlPitch, -BombViewMaxTilt, 0.f) * Weight);

	// 설치만 박자에 맞춰 눌린다. 해체는 오른손이 불규칙하게 짚어서(WDBombHandWork) 리그까지 같은 주기로 흔들면 기계처럼 보인다
	const float Tap = Action == EWDBombAction::Plant ? FMath::Max(0.f, FMath::Sin(UE_TWO_PI * BombActionTapRate * OwnerCharacter.GetBombActionElapsed())) : 0.f;
	Location += (BombActionOffset + FVector(0.f, 0.f, -BombActionTapDepth * Tap)) * Weight;
	Rotation += BombActionRotation * Weight;
}

void UWDFirstPersonAnimComponent::SetBombViewTilt(float Pitch)
{
	if (UWDFirstPersonCameraComponent* Camera = Cast<UWDFirstPersonCameraComponent>(Character.IsValid() ? Character->GetFirstPersonCamera() : nullptr))
	{
		Camera->ViewTilt = FRotator(Pitch, 0.f, 0.f);
	}
}

void UWDFirstPersonAnimComponent::PlayInspect()
{
	const AWDCharacter* OwnerCharacter = Character.Get();
	const AWDWeapon* Weapon = OwnerCharacter ? OwnerCharacter->GetEquipment()->GetCurrentWeapon() : nullptr;
	const UAbilitySystemComponent* AbilitySystem = OwnerCharacter ? OwnerCharacter->GetAbilitySystemComponent() : nullptr;
	const bool bBusy = !ActiveMotion.IsEmpty() || EquipAlpha < 1.f || AimAlpha > 0.f
		|| (AbilitySystem && AbilitySystem->HasMatchingGameplayTag(WDGameplayTags::State_Reloading));
	if (!Weapon || bBusy)
	{
		return;
	}
	PlayMotion(Weapon->InspectMotion.IsEmpty() ? DefaultInspectMotion : Weapon->InspectMotion, true);
}

void UWDFirstPersonAnimComponent::PlayMotion(const FWDFirstPersonMotion& Motion, bool bInspect)
{
	// 끊기는 자세(넘어오던 것 포함)에서 새 동작으로 넘어간다. 한 바퀴 넘게 돈 자세는 가까운 쪽으로 되돌린다
	MotionFade = EvaluateMotion().GetNormalized();
	MotionFadeAlpha = 1.f;

	ActiveMotion = Motion;
	MotionTime = 0.f;
	bInspecting = bInspect && !Motion.IsEmpty();
}

FWDMotionPose UWDFirstPersonAnimComponent::EvaluateMotion() const
{
	FWDMotionPose Pose = ActiveMotion.Evaluate(MotionTime);
	// 리그는 RotationPivot 중심으로 돌므로, 동작 자기 중심으로 돈 것처럼 위치를 옮겨 준다
	if (!ActiveMotion.Pivot.IsZero())
	{
		const FVector PivotToRigPivot = RotationPivot - ActiveMotion.Pivot;
		Pose.Offset += Pose.Rotation.RotateVector(PivotToRigPivot) - PivotToRigPivot;
	}
	Pose += MotionFade * FMath::SmoothStep(0.f, 1.f, MotionFadeAlpha);
	return Pose;
}

void UWDFirstPersonAnimComponent::ApplyHandRotation(const AWDWeapon* Weapon, const FRotator& HandRotation)
{
	// 기본 자리는 무기 클래스 기본값(블루프린트에서 정한 1인칭 메시 자리)
	const auto BaseTransform = [](const USkeletalMeshComponent& Mesh)
	{
		const AWDWeapon* Owner = Cast<AWDWeapon>(Mesh.GetOwner());
		return Owner ? Owner->GetClass()->GetDefaultObject<AWDWeapon>()->GetFirstPersonMesh()->GetRelativeTransform() : Mesh.GetRelativeTransform();
	};

	USkeletalMeshComponent* Mesh = Weapon ? Weapon->GetFirstPersonMesh() : nullptr;
	USkeletalMeshComponent* Rotated = HandRotatedMesh.Get();
	if (Rotated && Rotated != Mesh)
	{
		Rotated->SetRelativeTransform(BaseTransform(*Rotated));
		HandRotatedMesh.Reset();
	}
	// 돌릴 것도 되돌릴 것도 없으면 메시를 건드리지 않는다
	const bool bRotate = !HandRotation.IsNearlyZero(0.01f);
	if (!Mesh || (!bRotate && !HandRotatedMesh.IsValid()))
	{
		return;
	}

	const FTransform Base = BaseTransform(*Mesh);
	if (!bRotate)
	{
		Mesh->SetRelativeTransform(Base);
		HandRotatedMesh.Reset();
		return;
	}
	// 1인칭 그립 원점이 쥔 손 자리(리그 공간)
	const FVector Hand = (Weapon->GetFirstPersonGrip() * Base).GetLocation();
	Mesh->SetRelativeTransform(Base * FTransform(-Hand) * FTransform(HandRotation) * FTransform(Hand));
	HandRotatedMesh = Mesh;
}

void UWDFirstPersonAnimComponent::AddMotion(const AWDWeapon* Weapon, float DeltaTime, FVector& Location, FRotator& Rotation)
{
	MotionFadeAlpha = FMath::Max(MotionFadeAlpha - DeltaTime / MotionBlendTime, 0.f);
	if (!ActiveMotion.IsEmpty())
	{
		MotionTime += DeltaTime;
		if (MotionTime >= ActiveMotion.GetLength())
		{
			ActiveMotion.Keys.Reset();
			bInspecting = false;
		}
	}

	const FWDMotionPose Pose = EvaluateMotion();
	Location += Pose.Offset;
	Rotation += Pose.Rotation;
	ApplyHandRotation(Weapon, Pose.HandRotation);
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

double UWDFirstPersonAnimComponent::GetFireTime(const AWDWeapon& Weapon) const
{
	// 모형(하이라이트)은 쏘지 않고 발사 연출만 재생하므로 연출 시각으로 발사를 안다
	return Character.IsValid() && Character->IsPuppetFirstPerson() ? Weapon.GetLastFireEffectTime() : Weapon.GetLastFireTime();
}

void UWDFirstPersonAnimComponent::UpdateWeaponEvents(const AWDWeapon* Weapon, bool bReloading, float DeltaTime)
{
	// 새 무기는 시야 아래에서 올라온다
	if (Weapon != LastWeapon.Get())
	{
		LastWeapon = Weapon;
		EquipAlpha = Weapon ? 0.f : 1.f;
		LastFireTime = Weapon ? GetFireTime(*Weapon) : -1.0;
		RecoilLocation.Reset();
		RecoilRotation.Reset();
		PendingAimRecoil = FVector2D::ZeroVector;
		bWasReloading = false;
		bLoweredEquip = !Weapon || Weapon->DrawMotion.IsEmpty();
		FireMotionIndex = 0;
		PlayMotion(Weapon ? Weapon->DrawMotion : FWDFirstPersonMotion());
		// 꺼내는 동작이 처음부터 그 자세여야 하므로 이전 무기 자세에서 넘어오지 않는다
		if (!bLoweredEquip)
		{
			MotionFadeAlpha = 0.f;
		}
	}
	EquipAlpha = FMath::Min(EquipAlpha + DeltaTime / EquipTime, 1.f);

	if (!Weapon)
	{
		ReloadWeight = FMath::FInterpTo(ReloadWeight, 0.f, DeltaTime, 12.f);
		return;
	}

	// 발사마다 무기의 공격 동작을, 없으면 스프링이 뒤, 위, 약간 무작위 옆으로 찬다
	const double FireTime = GetFireTime(*Weapon);
	if (FireTime != LastFireTime)
	{
		const bool bChained = LastFireTime >= 0.0 && FireTime - LastFireTime <= FireMotionChainTime;
		LastFireTime = FireTime;
		const FWDFirstPersonMotion* Motion = nullptr;
		if (Weapon->GetLastAttack() == EWDAttack::Alt)
		{
			Motion = Weapon->AltFireMotion.IsEmpty() ? nullptr : &Weapon->AltFireMotion;
		}
		else if (!Weapon->FireMotions.IsEmpty())
		{
			FireMotionIndex = bChained ? FireMotionIndex + 1 : 0;
			Motion = &Weapon->FireMotions[FireMotionIndex % Weapon->FireMotions.Num()];
		}

		if (Motion)
		{
			PlayMotion(*Motion);
		}
		else
		{
			RecoilLocation.Velocity += FVector(-Weapon->RecoilKickBack, FMath::FRandRange(-0.2f, 0.2f) * Weapon->RecoilKickBack, 0.f);
			RecoilRotation.Velocity += FVector(Weapon->RecoilPitch, FMath::FRandRange(-1.f, 1.f) * Weapon->RecoilYaw, FMath::FRandRange(-1.f, 1.f) * Weapon->RecoilYaw);
			if (bInspecting)
			{
				PlayMotion(FWDFirstPersonMotion());
			}
			// 모형 무기는 LastFireTime이 없어 IsCyclingBolt가 늘 거짓이다(탄은 줄지 않으므로 볼트 액션 주무기면 당긴다)
			const bool bCyclingBolt = Character->IsPuppetFirstPerson()
				? Weapon->HasBoltAction() && Weapon->GetLastAttack() == EWDAttack::Primary
				: Weapon->IsCyclingBolt(GetWorld()->GetTimeSeconds());
			if (bCyclingBolt && !Weapon->BoltMotion.IsEmpty())
			{
				PlayMotion(Weapon->BoltMotion);
			}
		}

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

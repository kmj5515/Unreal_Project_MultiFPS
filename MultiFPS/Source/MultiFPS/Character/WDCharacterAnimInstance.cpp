// Copyright Epic Games, Inc. All Rights Reserved.

#include "Character/WDCharacterAnimInstance.h"
#include "Animation/AnimNodeBase.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimationPoseData.h"
#include "AnimationRuntime.h"
#include "BonePose.h"
#include "Character/WDCharacter.h"
#include "Character/WDHandPose.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkeletalMeshSocket.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "TwoBoneIK.h"
#include "Weapon/WDEquipmentComponent.h"
#include "Weapon/WDWeapon.h"

namespace WDCharacterAnim
{
	// Speed of the walk and run clips' root motion; the clips play faster or slower to match the character
	constexpr float WalkSpeed = 240.f;
	constexpr float RunSpeed = 532.f;
	// Distance covered by one cycle of each clip
	constexpr float WalkCycleLength = 656.f;
	constexpr float RunCycleLength = 1010.f;
	// Standing blends into walking up to this speed
	constexpr float MoveBlendSpeed = 150.f;
	// Below this the legs face forward
	constexpr float MinMoveSpeed = 10.f;
	// Beyond this angle from forward the legs face backward and the clips run in reverse. The angle moves by the
	// margin toward the current facing so moving near it does not flip the legs back and forth.
	constexpr float BackwardAngle = 100.f;
	constexpr float BackwardAngleMargin = 15.f;
	constexpr float CrouchDepth = 35.f;
	// The weapon pitches with the view around this point, relative to the feet: forward, right, up
	const FVector AimPivot(0.f, 10.f, 145.f);
	// Aiming lifts the weapon to the eye and toward the body's center
	constexpr float AimRaise = 10.f;
	constexpr float AimRightScale = 0.25f;
	// Elbows point out to the side and down, knees forward
	constexpr float ElbowOut = 25.f;
	constexpr float ElbowDown = 45.f;
	constexpr float KneeForward = 50.f;
	// Share of the aim pitch the spine takes; the neck and head take the rest
	constexpr float SpinePitchShare = 0.5f;
	const FName WeaponSocketName(TEXT("Weapon"));
	// How far each knuckle bends around the grip
	constexpr float FingerCurl = 45.f;
	// A shot pushes the weapon back and up, settling over FireKickTime
	constexpr float FireKickBack = 5.f;
	constexpr float FireKickPitch = 6.f;
	constexpr float FireKickTime = 0.15f;
	// Reloading tips the weapon down and in, and the left hand drops to the magazine
	constexpr float ReloadTilt = 25.f;
	constexpr float ReloadBlendTime = 0.25f;
	const FVector ReloadLeftHandGrip(0.f, 6.f, -12.f);
	// Seated, the capsule centre is on the seat, so the hips stay put and the feet rest forward of and below them
	constexpr float SeatDrop = 5.f;
	const FVector SeatFootOffset(65.f, 0.f, -30.f);
	constexpr float SeatKneeRaise = 80.f;

	/** Actor frame (forward, right, up) to the mesh's component space, which faces +Y with +X to the left. */
	FVector ToComponent(const FVector& ActorVector)
	{
		return FVector(-ActorVector.Y, ActorVector.X, ActorVector.Z);
	}

	FQuat AxisRotation(const FVector& Axis, float Degrees)
	{
		return FQuat(Axis, FMath::DegreesToRadians(Degrees));
	}

	FCompactPoseBoneIndex FindBone(const FBoneContainer& Bones, const TCHAR* Name)
	{
		const int32 MeshIndex = Bones.GetPoseBoneIndexForBoneName(FName(Name));
		return MeshIndex == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshIndex));
	}

	/** Turns a bone about its own position by a component-space rotation; its children follow. */
	void RotateBone(FCSPose<FCompactPose>& Pose, FCompactPoseBoneIndex Bone, const FQuat& Rotation)
	{
		if (!Bone.IsValid())
		{
			return;
		}
		FTransform Transform = Pose.GetComponentSpaceTransform(Bone);
		Transform.SetRotation((Rotation * Transform.GetRotation()).GetNormalized());
		const FBoneTransform BoneTransform(Bone, Transform);
		Pose.SafeSetCSBoneTransforms(MakeArrayView(&BoneTransform, 1));
	}

	/** Bends a limb of three bones so its end reaches EndLocation, pointing the middle joint at JointTarget. */
	void SolveLimb(FCSPose<FCompactPose>& Pose, FCompactPoseBoneIndex Root, FCompactPoseBoneIndex Joint, FCompactPoseBoneIndex End,
		const FVector& EndLocation, const FQuat& EndRotation, const FVector& JointTarget)
	{
		if (!Root.IsValid() || !Joint.IsValid() || !End.IsValid())
		{
			return;
		}
		FTransform RootTransform = Pose.GetComponentSpaceTransform(Root);
		FTransform JointTransform = Pose.GetComponentSpaceTransform(Joint);
		FTransform EndTransform = Pose.GetComponentSpaceTransform(End);
		AnimationCore::SolveTwoBoneIK(RootTransform, JointTransform, EndTransform, JointTarget, EndLocation, false, 1.0, 1.0);
		EndTransform.SetRotation(EndRotation);

		const FBoneTransform Transforms[] = { { Root, RootTransform }, { Joint, JointTransform }, { End, EndTransform } };
		Pose.SafeSetCSBoneTransforms(MakeArrayView(Transforms));
	}

	void Sample(const UAnimSequence* Clip, float Time, FPoseContext& Pose)
	{
		FAnimationPoseData PoseData(Pose);
		Clip->GetAnimationPose(PoseData, FAnimExtractContext(static_cast<double>(Time), false, {}, true));
	}

	/** Blends Other into Base by OtherWeight, leaving the result in Base. */
	void BlendInto(FPoseContext& Base, FPoseContext& Other, float OtherWeight)
	{
		FAnimationPoseData BaseData(Base);
		const FAnimationPoseData OtherData(Other);
		FAnimationRuntime::BlendTwoPosesTogetherInPlace(BaseData, OtherData, 1.f - OtherWeight);
	}
}

FAnimInstanceProxy* UWDCharacterAnimInstance::CreateAnimInstanceProxy()
{
	return new FWDCharacterAnimInstanceProxy(this);
}

void FWDCharacterAnimInstanceProxy::PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds)
{
	FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);

	const UWDCharacterAnimInstance* Instance = CastChecked<UWDCharacterAnimInstance>(InAnimInstance);
	Hold = FWDThirdPersonHold();
	const AWDCharacter* Character = Cast<AWDCharacter>(Instance->GetOwningActor());
	IdleClip = Character ? Character->GetIdleClip() : nullptr;
	WalkClip = Character ? Character->GetWalkClip() : nullptr;
	RunClip = Character ? Character->GetRunClip() : nullptr;
	FallClip = Character ? Character->GetFallClip() : nullptr;
	if (!Character)
	{
		LocalVelocity = FVector::ZeroVector;
		bFalling = bCrouched = bAiming = bDead = false;
		TargetAimPitch = 0.f;
		return;
	}

	// A seated character rides along without stepping
	bSeated = Character->IsSeated();
	const UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
	LocalVelocity = bSeated ? FVector::ZeroVector : Character->GetActorTransform().InverseTransformVectorNoScale(Movement->Velocity);
	bFalling = !bSeated && Movement->IsFalling();
	bCrouched = Character->bIsCrouched;
	bAiming = Character->IsAiming();
	bDead = Character->IsDead();
	TargetAimPitch = FRotator::NormalizeAxis(Character->GetBaseAimRotation().Pitch);

	const USkeletalMeshComponent* Mesh = Instance->GetSkelMeshComponent();
	const USkeletalMesh* MeshAsset = Mesh ? Mesh->GetSkeletalMeshAsset() : nullptr;
	const USkeletalMeshSocket* Socket = MeshAsset ? MeshAsset->FindSocket(WDCharacterAnim::WeaponSocketName) : nullptr;
	const AWDWeapon* Weapon = Character->GetEquipment() ? Character->GetEquipment()->GetCurrentWeapon() : nullptr;
	if (Weapon && Socket)
	{
		WeaponSocket = Socket->GetSocketLocalTransform();
		Hold.bHasWeapon = true;
		Hold.bTwoHanded = Weapon->bTwoHandedHold;
		Hold.Location = Weapon->ThirdPersonHoldLocation;
		Hold.LeftHandGrip = Weapon->LeftHandGripLocation;
		Hold.TorsoYaw = Weapon->ThirdPersonTorsoYaw;
		Hold.ReloadTime = Weapon->ReloadTime;
		const double Now = Character->GetWorld()->GetTimeSeconds();
		const double LastFire = Weapon->GetLastFireEffectTime();
		const double LastReload = Weapon->GetLastReloadEffectTime();
		Hold.TimeSinceFire = LastFire < 0.0 ? BIG_NUMBER : static_cast<float>(Now - LastFire);
		Hold.TimeSinceReload = LastReload < 0.0 ? BIG_NUMBER : static_cast<float>(Now - LastReload);
	}
}

void FWDCharacterAnimInstanceProxy::Update(float DeltaSeconds)
{
	using namespace WDCharacterAnim;

	const FVector2D PlanarVelocity(LocalVelocity.X, LocalVelocity.Y);
	const float PlanarSpeed = PlanarVelocity.Size();
	Speed = FMath::FInterpTo(Speed, PlanarSpeed, DeltaSeconds, 10.f);

	// The legs face the way the character moves, turning around rather than past the side when it backs up
	float TargetLegYaw = 0.f;
	if (PlanarSpeed > MinMoveSpeed)
	{
		TargetLegYaw = FMath::RadiansToDegrees(FMath::Atan2(PlanarVelocity.Y, PlanarVelocity.X));
		const float FlipAngle = BackwardAngle + (StrideDirection < 0.f ? -BackwardAngleMargin : BackwardAngleMargin);
		StrideDirection = 1.f;
		if (FMath::Abs(TargetLegYaw) > FlipAngle)
		{
			TargetLegYaw -= 180.f * FMath::Sign(TargetLegYaw);
			StrideDirection = -1.f;
		}
	}
	LegYaw = FMath::FInterpTo(LegYaw, TargetLegYaw, DeltaSeconds, 8.f);

	const float RunAlpha = FMath::Clamp((Speed - WalkSpeed) / (RunSpeed - WalkSpeed), 0.f, 1.f);
	const float CycleLength = FMath::Lerp(WalkCycleLength, RunCycleLength, RunAlpha);
	StridePhase = FMath::Frac(StridePhase + StrideDirection * Speed * DeltaSeconds / CycleLength);

	IdleTime += DeltaSeconds;
	FallTime = bFalling ? FallTime + DeltaSeconds : 0.f;
	FallAlpha = FMath::FInterpTo(FallAlpha, bFalling ? 1.f : 0.f, DeltaSeconds, 6.f);
	CrouchAlpha = FMath::FInterpTo(CrouchAlpha, bCrouched ? 1.f : 0.f, DeltaSeconds, 10.f);
	AimAlpha = FMath::FInterpTo(AimAlpha, bAiming ? 1.f : 0.f, DeltaSeconds, 12.f);
	AimPitch = FMath::FInterpTo(AimPitch, TargetAimPitch, DeltaSeconds, 15.f);
	TorsoYaw = FMath::FInterpTo(TorsoYaw, Hold.TorsoYaw, DeltaSeconds, 10.f);
	SeatAlpha = FMath::FInterpTo(SeatAlpha, bSeated ? 1.f : 0.f, DeltaSeconds, 8.f);
	HoldLocation = HoldLocation.IsZero() ? Hold.Location : FMath::VInterpTo(HoldLocation, Hold.Location, DeltaSeconds, 12.f);
}

bool FWDCharacterAnimInstanceProxy::Evaluate(FPoseContext& Output)
{
	EvaluateLocomotion(Output);
	// A dead body is a ragdoll; physics poses it
	if (!bDead)
	{
		ApplyProceduralPose(Output);
	}
	return true;
}

void FWDCharacterAnimInstanceProxy::EvaluateLocomotion(FPoseContext& Output) const
{
	using namespace WDCharacterAnim;

	if (IdleClip && WalkClip && RunClip)
	{
		Sample(IdleClip, FMath::Fmod(IdleTime, IdleClip->GetPlayLength()), Output);

		const float MoveAlpha = FMath::Clamp(Speed / MoveBlendSpeed, 0.f, 1.f);
		if (MoveAlpha > KINDA_SMALL_NUMBER)
		{
			// Walk and run share one phase so their footfalls line up
			FPoseContext Stride(Output);
			Sample(WalkClip, StridePhase * WalkClip->GetPlayLength(), Stride);

			const float RunAlpha = FMath::Clamp((Speed - WalkSpeed) / (RunSpeed - WalkSpeed), 0.f, 1.f);
			if (RunAlpha > KINDA_SMALL_NUMBER)
			{
				FPoseContext Run(Output);
				Sample(RunClip, StridePhase * RunClip->GetPlayLength(), Run);
				BlendInto(Stride, Run, RunAlpha);
			}
			BlendInto(Output, Stride, MoveAlpha);
		}
	}
	else
	{
		Output.ResetToRefPose();
	}

	if (FallClip && FallAlpha > KINDA_SMALL_NUMBER)
	{
		FPoseContext Fall(Output);
		Sample(FallClip, FMath::Fmod(FallTime, FallClip->GetPlayLength()), Fall);
		BlendInto(Output, Fall, FallAlpha);
	}

	// The capsule carries the character; the clips' own travel would walk the body away from it
	Output.Pose[FCompactPoseBoneIndex(0)] = FTransform(AxisRotation(FVector::UpVector, LegYaw));
}

void FWDCharacterAnimInstanceProxy::ApplyProceduralPose(FPoseContext& Output) const
{
	using namespace WDCharacterAnim;

	const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
	if (Hold.bHasWeapon)
	{
		WDHandPose::CurlFingers(Output.Pose, TEXT("r"), FingerCurl);
		if (Hold.bTwoHanded)
		{
			WDHandPose::CurlFingers(Output.Pose, TEXT("l"), FingerCurl);
		}
	}

	FCSPose<FCompactPose> Pose;
	Pose.InitPose(Output.Pose);

	// Crouching lowers the hips and bends the legs to keep the feet where the clip put them. Sitting drops them
	// further and puts the feet out in front.
	const float CrouchDrop = CrouchDepth * CrouchAlpha + SeatDrop * SeatAlpha;
	const FCompactPoseBoneIndex Pelvis = FindBone(Bones, TEXT("pelvis"));
	if ((CrouchDrop > KINDA_SMALL_NUMBER || SeatAlpha > KINDA_SMALL_NUMBER) && Pelvis.IsValid())
	{
		const FCompactPoseBoneIndex Thighs[] = { FindBone(Bones, TEXT("thigh_l")), FindBone(Bones, TEXT("thigh_r")) };
		const FCompactPoseBoneIndex Calves[] = { FindBone(Bones, TEXT("calf_l")), FindBone(Bones, TEXT("calf_r")) };
		const FCompactPoseBoneIndex Feet[] = { FindBone(Bones, TEXT("foot_l")), FindBone(Bones, TEXT("foot_r")) };
		FTransform FootTransforms[2];
		for (int32 Side = 0; Side < 2; ++Side)
		{
			if (Feet[Side].IsValid())
			{
				FootTransforms[Side] = Pose.GetComponentSpaceTransform(Feet[Side]);
			}
		}

		FTransform PelvisTransform = Pose.GetComponentSpaceTransform(Pelvis);
		PelvisTransform.AddToTranslation(FVector(0.f, 0.f, -CrouchDrop));
		const FBoneTransform PelvisBone(Pelvis, PelvisTransform);
		Pose.SafeSetCSBoneTransforms(MakeArrayView(&PelvisBone, 1));

		const FVector KneeOffset = AxisRotation(FVector::UpVector, LegYaw).RotateVector(FVector(0.f, KneeForward, 0.f));
		const FVector SeatFoot = ToComponent(SeatFootOffset);
		for (int32 Side = 0; Side < 2; ++Side)
		{
			if (Calves[Side].IsValid())
			{
				// Keep the foot's spread across the body (component X), measure the rest from the hips
				const FVector SeatedFoot = FootTransforms[Side].GetLocation() * FVector(1.f, 0.f, 0.f) + PelvisTransform.GetLocation() * FVector(0.f, 1.f, 1.f) + SeatFoot;
				FootTransforms[Side].SetLocation(FMath::Lerp(FootTransforms[Side].GetLocation(), SeatedFoot, SeatAlpha));
				// Seated knees point up as well as forward
				const FVector KneeTarget = Pose.GetComponentSpaceTransform(Calves[Side]).GetLocation() + KneeOffset + FVector(0.f, 0.f, SeatKneeRaise * SeatAlpha);
				SolveLimb(Pose, Thighs[Side], Calves[Side], Feet[Side], FootTransforms[Side].GetLocation(), FootTransforms[Side].GetRotation(), KneeTarget);
			}
		}
	}

	// The chest turns from the legs back to the view, and leans with the aim; the head looks straight along it
	const FQuat SpineYaw = AxisRotation(FVector::UpVector, (TorsoYaw - LegYaw) / 3.f);
	const FQuat SpinePitch = AxisRotation(FVector::ForwardVector, AimPitch * SpinePitchShare / 3.f);
	const FQuat NeckPitch = AxisRotation(FVector::ForwardVector, AimPitch * (1.f - SpinePitchShare) / 2.f);
	RotateBone(Pose, FindBone(Bones, TEXT("spine_01")), SpineYaw);
	RotateBone(Pose, FindBone(Bones, TEXT("spine_02")), SpineYaw);
	RotateBone(Pose, FindBone(Bones, TEXT("spine_03")), SpinePitch * SpineYaw);
	RotateBone(Pose, FindBone(Bones, TEXT("spine_04")), SpinePitch);
	RotateBone(Pose, FindBone(Bones, TEXT("spine_05")), SpinePitch);
	RotateBone(Pose, FindBone(Bones, TEXT("neck_01")), NeckPitch * AxisRotation(FVector::UpVector, -TorsoYaw));
	RotateBone(Pose, FindBone(Bones, TEXT("head")), NeckPitch);

	if (Hold.bHasWeapon)
	{
		// Shots kick the weapon back and up; a reload tips it down toward the body for its duration
		const float Kick = FMath::Max(0.f, 1.f - Hold.TimeSinceFire / FireKickTime);
		const float ReloadAlpha = FMath::Clamp(FMath::Min(Hold.TimeSinceReload, Hold.ReloadTime - Hold.TimeSinceReload) / ReloadBlendTime, 0.f, 1.f);

		// The weapon points along the view, swung about the shoulders; aiming raises it to the eye
		FVector Grip = HoldLocation;
		Grip.X -= FireKickBack * Kick;
		Grip.Y *= FMath::Lerp(1.f, AimRightScale, AimAlpha);
		Grip.Z += AimRaise * AimAlpha - CrouchDrop;
		const FVector Pivot = ToComponent(AimPivot - FVector(0.f, 0.f, CrouchDrop));
		const FQuat WeaponRotation = AxisRotation(FVector::ForwardVector, AimPitch + FireKickPitch * Kick - ReloadTilt * ReloadAlpha);
		// The weapon mesh faces +Y with +Z up, the same as the body mesh
		const FTransform Weapon(WeaponRotation, Pivot + WeaponRotation.RotateVector(ToComponent(Grip) - Pivot));
		const FTransform SocketInverse = WeaponSocket.Inverse();

		const FCompactPoseBoneIndex UpperArmR = FindBone(Bones, TEXT("upperarm_r"));
		if (UpperArmR.IsValid())
		{
			const FTransform HandR = SocketInverse * Weapon;
			const FVector Shoulder = Pose.GetComponentSpaceTransform(UpperArmR).GetLocation();
			const FVector Elbow = (Shoulder + HandR.GetLocation()) * 0.5f + ToComponent(FVector(0.f, ElbowOut, -ElbowDown));
			SolveLimb(Pose, UpperArmR, FindBone(Bones, TEXT("lowerarm_r")), FindBone(Bones, TEXT("hand_r")), HandR.GetLocation(), HandR.GetRotation(), Elbow);
		}

		const FCompactPoseBoneIndex UpperArmL = FindBone(Bones, TEXT("upperarm_l"));
		if (Hold.bTwoHanded && UpperArmL.IsValid())
		{
			// The left hand grips like a right hand would, mirrored across the weapon. Mirrored left bones'
			// axes are the right bones' turned half a turn about X.
			const FVector GripPoint = Weapon.TransformPosition(FMath::Lerp(Hold.LeftHandGrip, ReloadLeftHandGrip, ReloadAlpha));
			const FTransform RightLikeHand = SocketInverse * FTransform(WeaponRotation, GripPoint);
			FVector HandLLocation = RightLikeHand.GetLocation();
			HandLLocation.X = 2.f * GripPoint.X - HandLLocation.X;
			const FQuat HandLRotation = AxisRotation(FVector::ForwardVector, 180.f) * RightLikeHand.GetRotation();

			const FVector Shoulder = Pose.GetComponentSpaceTransform(UpperArmL).GetLocation();
			const FVector Elbow = (Shoulder + HandLLocation) * 0.5f + ToComponent(FVector(0.f, -ElbowOut, -ElbowDown));
			SolveLimb(Pose, UpperArmL, FindBone(Bones, TEXT("lowerarm_l")), FindBone(Bones, TEXT("hand_l")), HandLLocation, HandLRotation, Elbow);
		}
	}

	FCSPose<FCompactPose>::ConvertComponentPosesToLocalPoses(MoveTemp(Pose), Output.Pose);
}

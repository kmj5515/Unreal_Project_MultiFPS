// Copyright Epic Games, Inc. All Rights Reserved.

#include "Character/WDCharacterAnimInstance.h"
#include "Animation/AnimNodeBase.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimationPoseData.h"
#include "AnimationRuntime.h"
#include "BonePose.h"
#include "Character/WDCharacter.h"
#include "Character/WDHandPose.h"
#include "Character/WDThirdPersonAnimSet.h"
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
	// Upper-body clips fade in and out over this long
	constexpr float ActionBlendTime = 0.2f;
	// The direction of travel the stepping clips blend toward turns at this rate
	constexpr float MoveDirectionInterpSpeed = 8.f;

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

	/** Blends Layer into Base by Weight from spine_01 up, in local space; the legs and hips keep Base. */
	void BlendUpperBody(FPoseContext& Base, const FPoseContext& Layer, float Weight)
	{
		const FBoneContainer& Bones = Base.Pose.GetBoneContainer();
		const FCompactPoseBoneIndex Spine = FindBone(Bones, TEXT("spine_01"));
		if (Weight <= KINDA_SMALL_NUMBER || !Spine.IsValid())
		{
			return;
		}

		// Parents come before their children, so each bone can look up whether its parent is in the upper body
		TArray<bool, TInlineAllocator<256>> InUpperBody;
		InUpperBody.SetNumZeroed(Base.Pose.GetNumBones());
		for (const FCompactPoseBoneIndex Bone : Base.Pose.ForEachBoneIndex())
		{
			const FCompactPoseBoneIndex Parent = Base.Pose.GetParentBoneIndex(Bone);
			InUpperBody[Bone.GetInt()] = Bone == Spine || (Parent.IsValid() && InUpperBody[Parent.GetInt()]);
			if (InUpperBody[Bone.GetInt()])
			{
				Base.Pose[Bone].BlendWith(Layer.Pose[Bone], Weight);
			}
		}
	}

	/** Weight of a clip Time into a play of Length: fading in at the start and out at the end, 0 outside it. */
	float ActionWeight(float Time, float Length)
	{
		if (Time < 0.f || Time >= Length)
		{
			return 0.f;
		}
		return FMath::Clamp(FMath::Min(Time, Length - Time) / ActionBlendTime, 0.f, 1.f);
	}

	/**
	 * Where the left hand grips a weapon held at Weapon (component space, turned only about the X axis): like a right
	 * hand would, mirrored across the weapon. Mirrored left bones' axes are the right bones' turned half a turn about X.
	 */
	FTransform LeftHandOnWeapon(const FTransform& Weapon, const FTransform& SocketInverse, const FVector& Grip)
	{
		const FVector GripPoint = Weapon.TransformPosition(Grip);
		const FTransform RightLikeHand = SocketInverse * FTransform(Weapon.GetRotation(), GripPoint);
		FVector Location = RightLikeHand.GetLocation();
		Location.X = 2.f * GripPoint.X - Location.X;
		return FTransform(AxisRotation(FVector::ForwardVector, 180.f) * RightLikeHand.GetRotation(), Location);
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

	const UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
	LocalVelocity = Character->GetActorTransform().InverseTransformVectorNoScale(Movement->Velocity);
	bFalling = Movement->IsFalling();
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
		const auto TimeSince = [Now](double Time) { return Time < 0.0 ? BIG_NUMBER : static_cast<float>(Now - Time); };
		Hold.TimeSinceFire = TimeSince(Weapon->GetLastFireEffectTime());
		Hold.TimeSinceReload = TimeSince(Weapon->GetLastReloadEffectTime());
		Hold.TimeSinceEquip = TimeSince(Weapon->GetLastEquipTime());

		const UWDThirdPersonAnimSet* AnimSet = Weapon->ThirdPersonAnims;
		if (AnimSet && AnimSet->CanAnimate())
		{
			Hold.AnimSet = AnimSet;
			Hold.WalkSpeed = AnimSet->GetWalkSpeed();
			Hold.RunSpeed = AnimSet->GetRunSpeed();
			Hold.WalkCycleLength = AnimSet->GetWalkCycleLength();
			Hold.RunCycleLength = AnimSet->GetRunCycleLength();
			Hold.CrouchCycleLength = AnimSet->GetCrouchCycleLength();
			Hold.HoldOffset = AnimSet->HoldOffset;
		}
	}
}

void FWDCharacterAnimInstanceProxy::Update(float DeltaSeconds)
{
	using namespace WDCharacterAnim;

	const FVector2D PlanarVelocity(LocalVelocity.X, LocalVelocity.Y);
	const float PlanarSpeed = PlanarVelocity.Size();
	Speed = FMath::FInterpTo(Speed, PlanarSpeed, DeltaSeconds, 10.f);

	// Armed clips step in the direction of travel; otherwise the legs face the way the character moves, turning
	// around rather than past the side when it backs up
	float TargetLegYaw = 0.f;
	if (PlanarSpeed > MinMoveSpeed)
	{
		MoveDirection = FMath::Vector2DInterpTo(MoveDirection, PlanarVelocity / PlanarSpeed, DeltaSeconds, MoveDirectionInterpSpeed).GetSafeNormal();
	}
	if (Hold.AnimSet)
	{
		StrideDirection = 1.f;
	}
	else if (PlanarSpeed > MinMoveSpeed)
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

	CrouchAlpha = FMath::FInterpTo(CrouchAlpha, bCrouched ? 1.f : 0.f, DeltaSeconds, 10.f);
	float CycleLength = 0.f;
	if (Hold.AnimSet)
	{
		const float RunAlpha = FMath::Clamp((Speed - Hold.WalkSpeed) / (Hold.RunSpeed - Hold.WalkSpeed), 0.f, 1.f);
		CycleLength = FMath::Lerp(FMath::Lerp(Hold.WalkCycleLength, Hold.RunCycleLength, RunAlpha), Hold.CrouchCycleLength, CrouchAlpha);
	}
	else
	{
		const float RunAlpha = FMath::Clamp((Speed - WalkSpeed) / (RunSpeed - WalkSpeed), 0.f, 1.f);
		CycleLength = FMath::Lerp(WalkCycleLength, RunCycleLength, RunAlpha);
	}
	if (CycleLength > KINDA_SMALL_NUMBER)
	{
		StridePhase = FMath::Frac(StridePhase + StrideDirection * Speed * DeltaSeconds / CycleLength);
	}

	IdleTime += DeltaSeconds;
	FallTime = bFalling ? FallTime + DeltaSeconds : 0.f;
	FallAlpha = FMath::FInterpTo(FallAlpha, bFalling ? 1.f : 0.f, DeltaSeconds, 6.f);
	AimAlpha = FMath::FInterpTo(AimAlpha, bAiming ? 1.f : 0.f, DeltaSeconds, 12.f);
	AimPitch = FMath::FInterpTo(AimPitch, TargetAimPitch, DeltaSeconds, 15.f);
	TorsoYaw = FMath::FInterpTo(TorsoYaw, Hold.AnimSet ? 0.f : Hold.TorsoYaw, DeltaSeconds, 10.f);
	HoldLocation = HoldLocation.IsZero() ? Hold.Location : FMath::VInterpTo(HoldLocation, Hold.Location, DeltaSeconds, 12.f);
}

bool FWDCharacterAnimInstanceProxy::Evaluate(FPoseContext& Output)
{
	// A dead body is a ragdoll; physics poses it
	if (Hold.AnimSet)
	{
		EvaluateArmedLocomotion(Output);
		if (!bDead)
		{
			ApplyArmedPose(Output, ApplyArmedActions(Output));
		}
	}
	else
	{
		EvaluateLocomotion(Output);
		if (!bDead)
		{
			ApplyProceduralPose(Output);
		}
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

	const float CrouchDrop = CrouchLegs(Pose);
	TurnSpine(Pose);
	if (Hold.bHasWeapon)
	{
		PlaceHandsOnWeapon(Pose, CrouchDrop);
	}

	FCSPose<FCompactPose>::ConvertComponentPosesToLocalPoses(MoveTemp(Pose), Output.Pose);
}

float FWDCharacterAnimInstanceProxy::CrouchLegs(FCSPose<FCompactPose>& Pose) const
{
	using namespace WDCharacterAnim;

	// Crouching lowers the hips and bends the legs to keep the feet where the clip put them
	const FBoneContainer& Bones = Pose.GetPose().GetBoneContainer();
	const float CrouchDrop = CrouchDepth * CrouchAlpha;
	const FCompactPoseBoneIndex Pelvis = FindBone(Bones, TEXT("pelvis"));
	if (CrouchDrop > KINDA_SMALL_NUMBER && Pelvis.IsValid())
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
		for (int32 Side = 0; Side < 2; ++Side)
		{
			if (Calves[Side].IsValid())
			{
				const FVector KneeTarget = Pose.GetComponentSpaceTransform(Calves[Side]).GetLocation() + KneeOffset;
				SolveLimb(Pose, Thighs[Side], Calves[Side], Feet[Side], FootTransforms[Side].GetLocation(), FootTransforms[Side].GetRotation(), KneeTarget);
			}
		}
	}
	return CrouchDrop;
}

void FWDCharacterAnimInstanceProxy::TurnSpine(FCSPose<FCompactPose>& Pose) const
{
	using namespace WDCharacterAnim;

	// The chest turns from the legs back to the view, and leans with the aim; the head looks straight along it
	const FBoneContainer& Bones = Pose.GetPose().GetBoneContainer();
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
}

void FWDCharacterAnimInstanceProxy::PlaceHandsOnWeapon(FCSPose<FCompactPose>& Pose, float CrouchDrop) const
{
	using namespace WDCharacterAnim;

	const FBoneContainer& Bones = Pose.GetPose().GetBoneContainer();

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
		const FTransform HandL = LeftHandOnWeapon(Weapon, SocketInverse, FMath::Lerp(Hold.LeftHandGrip, ReloadLeftHandGrip, ReloadAlpha));
		const FVector Shoulder = Pose.GetComponentSpaceTransform(UpperArmL).GetLocation();
		const FVector Elbow = (Shoulder + HandL.GetLocation()) * 0.5f + ToComponent(FVector(0.f, -ElbowOut, -ElbowDown));
		SolveLimb(Pose, UpperArmL, FindBone(Bones, TEXT("lowerarm_l")), FindBone(Bones, TEXT("hand_l")), HandL.GetLocation(), HandL.GetRotation(), Elbow);
	}
}

void FWDCharacterAnimInstanceProxy::EvaluateArmedLocomotion(FPoseContext& Output) const
{
	using namespace WDCharacterAnim;

	const UWDThirdPersonAnimSet& Set = *Hold.AnimSet;
	const float MoveAlpha = FMath::Clamp(Speed / FMath::Min(MoveBlendSpeed, Hold.WalkSpeed), 0.f, 1.f);

	Sample(Set.Idle, FMath::Fmod(IdleTime, Set.Idle->GetPlayLength()), Output);
	if (MoveAlpha > KINDA_SMALL_NUMBER)
	{
		FPoseContext Stride(Output);
		SampleDirectional(Set.Walk, StridePhase, Stride);
		const float RunAlpha = FMath::Clamp((Speed - Hold.WalkSpeed) / (Hold.RunSpeed - Hold.WalkSpeed), 0.f, 1.f);
		if (RunAlpha > KINDA_SMALL_NUMBER)
		{
			FPoseContext Run(Output);
			SampleDirectional(Set.Run, StridePhase, Run);
			BlendInto(Stride, Run, RunAlpha);
		}
		BlendInto(Output, Stride, MoveAlpha);
	}

	if (CrouchAlpha > KINDA_SMALL_NUMBER && Set.CanCrouch())
	{
		FPoseContext Crouch(Output);
		Sample(Set.CrouchIdle, FMath::Fmod(IdleTime, Set.CrouchIdle->GetPlayLength()), Crouch);
		if (MoveAlpha > KINDA_SMALL_NUMBER)
		{
			FPoseContext Stride(Output);
			SampleDirectional(Set.CrouchWalk, StridePhase, Stride);
			BlendInto(Crouch, Stride, MoveAlpha);
		}
		BlendInto(Output, Crouch, CrouchAlpha);
	}

	if (Set.Fall && FallAlpha > KINDA_SMALL_NUMBER)
	{
		FPoseContext Fall(Output);
		Sample(Set.Fall, FMath::Fmod(FallTime, Set.Fall->GetPlayLength()), Fall);
		BlendInto(Output, Fall, FallAlpha);
	}

	// The capsule carries the character; the clips' own travel would walk the body away from it
	Output.Pose[FCompactPoseBoneIndex(0)] = FTransform::Identity;
}

void FWDCharacterAnimInstanceProxy::SampleDirectional(const FWDDirectionalClips& Clips, float Phase, FPoseContext& Output) const
{
	using namespace WDCharacterAnim;

	const UAnimSequence* const Directions[] = { Clips.Forward, Clips.Backward, Clips.Left, Clips.Right };
	const float Weights[] = { FMath::Max(0.f, MoveDirection.X), FMath::Max(0.f, -MoveDirection.X), FMath::Max(0.f, -MoveDirection.Y), FMath::Max(0.f, MoveDirection.Y) };
	float TotalWeight = 0.f;
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Directions); ++Index)
	{
		const float Weight = Weights[Index];
		if (Weight <= KINDA_SMALL_NUMBER)
		{
			continue;
		}

		const UAnimSequence* Clip = Directions[Index];
		if (TotalWeight <= 0.f)
		{
			Sample(Clip, Phase * Clip->GetPlayLength(), Output);
		}
		else
		{
			FPoseContext Direction(Output);
			Sample(Clip, Phase * Clip->GetPlayLength(), Direction);
			BlendInto(Output, Direction, Weight / (TotalWeight + Weight));
		}
		TotalWeight += Weight;
	}
}

float FWDCharacterAnimInstanceProxy::ApplyArmedActions(FPoseContext& Output) const
{
	using namespace WDCharacterAnim;

	const UWDThirdPersonAnimSet& Set = *Hold.AnimSet;
	if (Set.AimIdle && AimAlpha > KINDA_SMALL_NUMBER)
	{
		FPoseContext Aim(Output);
		Sample(Set.AimIdle, FMath::Fmod(IdleTime, Set.AimIdle->GetPlayLength()), Aim);
		BlendUpperBody(Output, Aim, AimAlpha);
	}

	float ActionAlpha = 0.f;
	const float EquipAlpha = Set.Equip ? ActionWeight(Hold.TimeSinceEquip, Set.Equip->GetPlayLength()) : 0.f;
	if (EquipAlpha > 0.f)
	{
		FPoseContext Equip(Output);
		Sample(Set.Equip, Hold.TimeSinceEquip, Equip);
		BlendUpperBody(Output, Equip, EquipAlpha);
		ActionAlpha = EquipAlpha;
	}

	// The reload clip is stretched over the weapon's reload time
	const float ReloadAlpha = Set.Reload ? ActionWeight(Hold.TimeSinceReload, Hold.ReloadTime) : 0.f;
	if (ReloadAlpha > 0.f)
	{
		FPoseContext Reload(Output);
		Sample(Set.Reload, Hold.TimeSinceReload / Hold.ReloadTime * Set.Reload->GetPlayLength(), Reload);
		BlendUpperBody(Output, Reload, ReloadAlpha);
		ActionAlpha = FMath::Max(ActionAlpha, ReloadAlpha);
	}

	if (Set.Fire && Hold.TimeSinceFire < Set.Fire->GetPlayLength())
	{
		FPoseContext Fire(Output);
		Sample(Set.Fire, Hold.TimeSinceFire, Fire);
		if (Set.Fire->IsValidAdditive() && Set.Fire->GetAdditiveAnimType() == AAT_RotationOffsetMeshSpace)
		{
			FAnimationPoseData BaseData(Output);
			const FAnimationPoseData FireData(Fire);
			FAnimationRuntime::AccumulateMeshSpaceRotationAdditiveToLocalPose(BaseData, FireData, 1.f);
		}
		else
		{
			const float FireAlpha = ActionWeight(Hold.TimeSinceFire, Set.Fire->GetPlayLength());
			BlendUpperBody(Output, Fire, FireAlpha);
			if (Set.bFireMovesHands)
			{
				ActionAlpha = FMath::Max(ActionAlpha, FireAlpha);
			}
		}
	}
	return ActionAlpha;
}

void FWDCharacterAnimInstanceProxy::ApplyArmedPose(FPoseContext& Output, float ActionAlpha) const
{
	using namespace WDCharacterAnim;

	const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
	FCSPose<FCompactPose> Pose;
	Pose.InitPose(Output.Pose);

	// The clips hold the weapon level; the chest takes the whole aim pitch so the arms and the head follow the view
	const FQuat SpinePitch = AxisRotation(FVector::ForwardVector, AimPitch / 3.f);
	RotateBone(Pose, FindBone(Bones, TEXT("spine_03")), SpinePitch);
	RotateBone(Pose, FindBone(Bones, TEXT("spine_04")), SpinePitch);
	RotateBone(Pose, FindBone(Bones, TEXT("spine_05")), SpinePitch);

	// The clips were made for another weapon, so the right hand turns this one to point along the view and the left
	// hand takes its grip, except while an action has the hands
	const float HoldAlpha = 1.f - ActionAlpha;
	const FCompactPoseBoneIndex HandR = FindBone(Bones, TEXT("hand_r"));
	if (HoldAlpha > KINDA_SMALL_NUMBER && HandR.IsValid())
	{
		const float Kick = FMath::Max(0.f, 1.f - Hold.TimeSinceFire / FireKickTime);
		// The weapon mesh faces +Y with +Z up, the same as the body mesh
		const FQuat AimRotation = AxisRotation(FVector::ForwardVector, AimPitch + FireKickPitch * Kick);
		FTransform HandRTransform = Pose.GetComponentSpaceTransform(HandR);
		const FQuat Correction = AimRotation * (WeaponSocket * HandRTransform).GetRotation().Inverse();
		HandRTransform.SetRotation((FQuat::Slerp(FQuat::Identity, Correction, HoldAlpha) * HandRTransform.GetRotation()).GetNormalized());
		// The weapon is held out from the chest, the arm reaching after it and bending as the clip bends it
		HandRTransform.AddToTranslation(AimRotation.RotateVector(ToComponent(Hold.HoldOffset)) * HoldAlpha);
		const FCompactPoseBoneIndex UpperArmR = FindBone(Bones, TEXT("upperarm_r"));
		const FCompactPoseBoneIndex LowerArmR = FindBone(Bones, TEXT("lowerarm_r"));
		if (UpperArmR.IsValid() && LowerArmR.IsValid())
		{
			SolveLimb(Pose, UpperArmR, LowerArmR, HandR, HandRTransform.GetLocation(), HandRTransform.GetRotation(),
				Pose.GetComponentSpaceTransform(LowerArmR).GetLocation());
		}

		const FCompactPoseBoneIndex UpperArmL = FindBone(Bones, TEXT("upperarm_l"));
		const FCompactPoseBoneIndex LowerArmL = FindBone(Bones, TEXT("lowerarm_l"));
		const FCompactPoseBoneIndex HandL = FindBone(Bones, TEXT("hand_l"));
		if (Hold.bTwoHanded && UpperArmL.IsValid() && LowerArmL.IsValid() && HandL.IsValid())
		{
			const FTransform Grip = LeftHandOnWeapon(WeaponSocket * HandRTransform, WeaponSocket.Inverse(), Hold.LeftHandGrip);
			const FTransform Current = Pose.GetComponentSpaceTransform(HandL);
			// The clip's elbow shows which way the arm bends
			const FVector Elbow = Pose.GetComponentSpaceTransform(LowerArmL).GetLocation();
			SolveLimb(Pose, UpperArmL, LowerArmL, HandL, FMath::Lerp(Current.GetLocation(), Grip.GetLocation(), HoldAlpha),
				FQuat::Slerp(Current.GetRotation(), Grip.GetRotation(), HoldAlpha), Elbow);
		}
	}

	FCSPose<FCompactPose>::ConvertComponentPosesToLocalPoses(MoveTemp(Pose), Output.Pose);
}

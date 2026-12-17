// Copyright Epic Games, Inc. All Rights Reserved.

#include "Character/WDCharacterAnimInstance.h"
#include "Animation/AnimNodeBase.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimationPoseData.h"
#include "AnimationRuntime.h"
#include "BonePose.h"
#include "Character/WDBombHandWork.h"
#include "Character/WDCharacter.h"
#include "Character/WDGait.h"
#include "Character/WDHandPose.h"
#include "Character/WDThirdPersonAnimSet.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkeletalMeshSocket.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "TwoBoneIK.h"
#include "Weapon/WDEquipmentComponent.h"
#include "Weapon/WDWeapon.h"
#include <atomic>

namespace WDCharacterAnim
{
	// 맨손 걷기 · 달리기 클립에 루트 모션이 없을 때 가정하는 속도. 있으면 클립에서 잰다(WDGait)
	constexpr float DefaultWalkSpeed = 240.f;
	constexpr float DefaultRunSpeed = 532.f;
	// 서 있다가 이 속도까지 걷기로 섞인다
	constexpr float MoveBlendSpeed = 150.f;
	// 이보다 느리면 다리가 앞을 향한다
	constexpr float MinMoveSpeed = 10.f;
	// 전방에서 이 각도를 넘으면 다리가 뒤를 향하고 클립이 거꾸로 돈다. 그 각도는 현재 방향 쪽으로
	// 여유만큼 움직여, 경계 근처에서 움직여도 다리가 앞뒤로 튀지 않게 한다.
	constexpr float BackwardAngle = 100.f;
	constexpr float BackwardAngleMargin = 15.f;
	constexpr float CrouchDepth = 35.f;
	// 무기는 발 기준 이 점을 중심으로 시점과 함께 피치한다: 전방, 오른쪽, 위
	const FVector AimPivot(0.f, 10.f, 145.f);
	// 조준하면 무기가 눈높이로, 몸 중심 쪽으로 올라간다
	constexpr float AimRaise = 10.f;
	constexpr float AimRightScale = 0.25f;
	// 팔꿈치는 옆과 아래, 무릎은 앞을 향한다
	constexpr float ElbowOut = 25.f;
	constexpr float ElbowDown = 45.f;
	// 받치는 왼손의 손목 꺾임 줄이기(WDHandPose::FWristEase, 1인칭과 같은 이유): 팔꿈치가 주어진 방향에서
	// 어깨-손 축 둘레로 도는 최대 각도(도). 손을 굴리는 각도는 무기마다(AWDWeapon::LeftHandRollLimit)
	constexpr float LeftElbowSwivel = 45.f;
	constexpr float KneeForward = 50.f;
	// 척추가 받는 조준 피치 비율. 나머지는 목과 머리가 받는다
	constexpr float SpinePitchShare = 0.5f;
	const FName WeaponSocketName(TEXT("Weapon"));
	// 그립 주위에서 각 마디가 굽는 정도
	constexpr float FingerCurl = 45.f;
	// 발사하면 무기가 뒤와 위로 밀렸다가 FireKickTime에 걸쳐 가라앉는다
	constexpr float FireKickBack = 5.f;
	constexpr float FireKickPitch = 6.f;
	constexpr float FireKickTime = 0.15f;
	// 재장전하면 무기가 아래와 안쪽으로 기울고 왼손이 탄창으로 내려간다
	constexpr float ReloadTilt = 25.f;
	constexpr float ReloadBlendTime = 0.25f;
	const FVector ReloadLeftHandGrip(0.f, 6.f, -12.f);
	// 상체 클립이 이 시간 동안 페이드 인 · 아웃한다
	constexpr float ActionBlendTime = 0.2f;
	// 걷기 클립이 섞이는 이동 방향이 이 속도로 돈다
	constexpr float MoveDirectionInterpSpeed = 8.f;
	// 맞으면 HitReactRise초에 걸쳐 젖혔다가 HitReactRecover초에 걸쳐 돌아온다. 각도는 수평으로 맞았을 때 최대(도)
	constexpr float HitReactRise = 0.04f;
	constexpr float HitReactRecover = 0.3f;
	constexpr float HitReactSpineBody = 9.f;
	constexpr float HitReactHeadBody = 4.f;
	constexpr float HitReactSpineHead = 3.f;
	constexpr float HitReactHeadHead = 16.f;
	// 폭탄 설치 · 해체: 오른 무릎을 바닥에 대고 왼발을 앞으로 디딘 채(한쪽 무릎 꿇기) 골반과 허리를 숙여(도)
	// 두 손을 폭탄 양옆(간격 · 바닥에서 높이 cm)에 댄다
	constexpr float BombBlendSpeed = 8.f;
	// 꿇은 쪽 허벅지가 수직에서 앞으로 기우는 각도, 왼발을 앞으로 내딛는 거리(cm), 꿇은 발의 발목을 서 있을 때보다 드는 높이(cm, 발가락을 세움)
	constexpr float BombThighTilt = 15.f;
	constexpr float BombFrontStep = 16.f;
	constexpr float BombBackFootLift = 6.f;
	// 숙이는 각도: 골반이 먼저 기울고 나머지를 허리 세 마디가 나눈다
	constexpr float BombPelvisTilt = 20.f;
	constexpr float BombLean = 38.f;
	constexpr float BombHeadLift = 28.f;
	constexpr float BombHandSpacing = 11.f;
	constexpr float BombHandHeight = 16.f;
	// 설치는 바닥에 내려놓은 폭탄(높이 19cm) 윗면을 누른다
	constexpr float BombPlantHandHeight = 25.f;
	// 폭탄까지의 수평 거리를 이 범위(cm)로 잘라 손을 뻗는다. 멀면 앞까지만, 너무 가까우면 무릎 앞
	const FVector2D BombReachRange(32.f, 58.f);
	// 폭탄 쪽으로 상체를 트는 최대 각도와, 그중 척추가 받는 비율(나머지는 팔이 옆으로 뻗음)
	constexpr float BombMaxTwist = 75.f;
	constexpr float BombTwistShare = 0.7f;
	// 손이 번갈아 누르는 높이 · 앞뒤로 만지는 폭(cm), 초당 횟수
	constexpr float BombHandPress = 4.f;
	constexpr float BombHandWiggle = 2.5f;
	constexpr float BombPlantWorkRate = 1.6f;
	// 해체 손 움직임(WDBombHandWork)은 1인칭 화면 기준이라 멀리서 보이게 키우고, 두드릴 때 바닥에 묻히지 않게 띄운다(cm)
	constexpr float BombDefuseWorkScale = 1.6f;
	constexpr float BombDefuseHandLift = 3.f;
	// 손끝을 바닥 쪽으로 꺾는 각도
	constexpr float BombWristBend = 30.f;

	/** 액터 프레임(전방, 오른쪽, 위)을 메시 컴포넌트 공간으로: +Y를 향하고 +X가 왼쪽이다. */
	// 콘솔 명령을 실행할 때마다 늘고, 각 몸은 다음 평가에서 한 번 기록한다
	std::atomic<int32> ClipLeftGripRequest{0};
	FAutoConsoleCommand LogClipLeftGripCommand(
		TEXT("WD.LogClipLeftGrip"),
		TEXT("무기를 든 3인칭 몸마다 클립 원래 왼손을 LeftHandGrip 소켓(그립 공간 위치 · 회전) 값으로 바꿔 로그에 찍는다."),
		FConsoleCommandDelegate::CreateLambda([] { ++ClipLeftGripRequest; }));

	/**
	 * 손 IK 전 클립의 왼손을, WDHandPose::LeftHandOnWeapon에 넣으면 그 손이 나오는 그립 공간 소켓으로 되돌린다.
	 * LeftHandOnWeapon은 회전 = 소켓 · X 반 바퀴 · 오른손 소켓 역, 위치 = 소켓 + 거울에 비친 오른손 소켓 역 위치.
	 */
	FTransform ClipLeftGrip(const FTransform& ClipHandL, const FTransform& ClipHandR, const FTransform& WeaponSocket)
	{
		const FTransform HandInGrip = ClipHandL.GetRelativeTransform(WeaponSocket * ClipHandR);
		const FTransform SocketInverse = WeaponSocket.Inverse();
		const FQuat Rotation = HandInGrip.GetRotation() * SocketInverse.GetRotation().Inverse() * FQuat(FVector::XAxisVector, -UE_PI);
		FVector Mirrored = SocketInverse.GetLocation();
		Mirrored.X = -Mirrored.X;
		return FTransform(Rotation.GetNormalized(), HandInGrip.GetLocation() - Rotation.RotateVector(Mirrored));
	}

	FVector ToComponent(const FVector& ActorVector)
	{
		return FVector(-ActorVector.Y, ActorVector.X, ActorVector.Z);
	}

	FQuat AxisRotation(const FVector& Axis, float Degrees)
	{
		return FQuat(Axis, FMath::DegreesToRadians(Degrees));
	}

	/** 두 뼈 IK로 끝을 EndLocation에 두고, 끝의 회전은 가운데 뼈에 대해 들어오던 포즈 그대로 둔다(정강이를 따라 발이 돈다). */
	void SolveLimbKeepEnd(FCSPose<FCompactPose>& Pose, FCompactPoseBoneIndex Root, FCompactPoseBoneIndex Joint, FCompactPoseBoneIndex End,
		const FVector& EndLocation, const FVector& JointTarget)
	{
		FTransform RootTransform = Pose.GetComponentSpaceTransform(Root);
		FTransform JointTransform = Pose.GetComponentSpaceTransform(Joint);
		FTransform EndTransform = Pose.GetComponentSpaceTransform(End);
		const FQuat EndInJoint = JointTransform.GetRotation().Inverse() * EndTransform.GetRotation();
		AnimationCore::SolveTwoBoneIK(RootTransform, JointTransform, EndTransform, JointTarget, EndLocation, false, 1.0, 1.0);
		EndTransform.SetRotation((JointTransform.GetRotation() * EndInJoint).GetNormalized());
		const FBoneTransform Transforms[] = { { Root, RootTransform }, { Joint, JointTransform }, { End, EndTransform } };
		Pose.SafeSetCSBoneTransforms(MakeArrayView(Transforms));
	}

	FCompactPoseBoneIndex FindBone(const FBoneContainer& Bones, const TCHAR* Name)
	{
		const int32 MeshIndex = Bones.GetPoseBoneIndexForBoneName(FName(Name));
		return MeshIndex == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshIndex));
	}

	/** 본을 자기 위치 기준으로 컴포넌트 공간 회전만큼 돌린다. 자식이 따라온다. */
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

	/**
	 * 세 본의 팔다리를 굽혀 끝이 EndLocation에 닿게 하며, 가운데 관절은 JointTarget을 향한다.
	 * 팔이면 LowerArmName(lowerarm_l|r)을 주어 손을 돌린 만큼 팔뚝 트위스트 뼈가 나눠 받게 한다.
	 * 중립은 기준 자세의 손-아래팔 관계: 클립은 트위스트 뼈를 안 움직인 채 손만 돌려 놓아 클립 자세를 중립으로 보면 꼬임이 남는다.
	 */
	void SolveLimb(FCSPose<FCompactPose>& Pose, FCompactPoseBoneIndex Root, FCompactPoseBoneIndex Joint, FCompactPoseBoneIndex End,
		const FVector& EndLocation, const FQuat& EndRotation, const FVector& JointTarget, const TCHAR* LowerArmName = nullptr)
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
		if (LowerArmName)
		{
			WDHandPose::SpreadForearmTwist(Pose, Joint, End, Pose.GetPose().GetBoneContainer().GetRefPoseTransform(End).GetRotation(), LowerArmName);
		}
	}

	/**
	 * 무기를 받치는 왼손이 손목을 덜 꺾게 HandTarget(왼손 자리, 바뀜)을 총열 덮개 둘레로 굴리고 팔꿈치 목표 Elbow를 돌려 돌려준다.
	 * Weapon · LeftGrip은 WDHandPose::LeftHandOnWeapon에 준 것, RollDegrees는 손을 굴리는 최대 각도
	 */
	FVector EaseLeftWrist(FCSPose<FCompactPose>& Pose, FCompactPoseBoneIndex UpperArm, FCompactPoseBoneIndex LowerArm, FCompactPoseBoneIndex Hand,
		const FTransform& Weapon, const FTransform& LeftGrip, float RollDegrees, const FVector& Elbow, FTransform& HandTarget)
	{
		const FVector Shoulder = Pose.GetComponentSpaceTransform(UpperArm).GetLocation();
		const FVector ElbowJoint = Pose.GetComponentSpaceTransform(LowerArm).GetLocation();
		return WDHandPose::EaseWrist(Pose.GetPose().GetBoneContainer(), Hand, Shoulder, FVector::Dist(Shoulder, ElbowJoint),
			FVector::Dist(ElbowJoint, Pose.GetComponentSpaceTransform(Hand).GetLocation()), Elbow,
			WDHandPose::LeftHandEase(Weapon, LeftGrip, RollDegrees, LeftElbowSwivel), HandTarget);
	}

	void Sample(const UAnimSequence* Clip, float Time, FPoseContext& Pose)
	{
		FAnimationPoseData PoseData(Pose);
		Clip->GetAnimationPose(PoseData, FAnimExtractContext(static_cast<double>(Time), false, {}, true));
	}

	/** Other를 OtherWeight로 Base에 섞어 결과를 Base에 둔다. */
	void BlendInto(FPoseContext& Base, FPoseContext& Other, float OtherWeight)
	{
		FAnimationPoseData BaseData(Base);
		const FAnimationPoseData OtherData(Other);
		FAnimationRuntime::BlendTwoPosesTogetherInPlace(BaseData, OtherData, 1.f - OtherWeight);
	}

	/** spine_01부터 위로 Layer를 Weight로 Base에 로컬 공간에서 섞는다. 다리와 엉덩이는 Base를 유지한다. */
	void BlendUpperBody(FPoseContext& Base, const FPoseContext& Layer, float Weight)
	{
		const FBoneContainer& Bones = Base.Pose.GetBoneContainer();
		const FCompactPoseBoneIndex Spine = FindBone(Bones, TEXT("spine_01"));
		if (Weight <= KINDA_SMALL_NUMBER || !Spine.IsValid())
		{
			return;
		}

		// 부모가 자식보다 앞에 오므로, 각 본이 부모가 상체인지 찾아볼 수 있다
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

	/** 길이 Length의 재생에서 Time 시점 클립의 가중치: 처음에 페이드 인, 끝에 페이드 아웃, 범위 밖은 0. */
	float ActionWeight(float Time, float Length)
	{
		if (Time < 0.f || Time >= Length)
		{
			return 0.f;
		}
		return FMath::Clamp(FMath::Min(Time, Length - Time) / ActionBlendTime, 0.f, 1.f);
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
	if (WalkClip != MeasuredWalkClip || RunClip != MeasuredRunClip)
	{
		MeasuredWalkClip = WalkClip;
		MeasuredRunClip = RunClip;
		const WDGait::FCycle WalkGait = WDGait::Measure(WalkClip, WDCharacterAnim::DefaultWalkSpeed);
		const WDGait::FCycle RunGait = WDGait::Measure(RunClip, WDCharacterAnim::DefaultRunSpeed);
		WalkSpeed = WalkGait.Speed;
		WalkCycleLength = WalkGait.Length;
		RunSpeed = FMath::Max(RunGait.Speed, WalkSpeed + 1.f);
		RunCycleLength = RunGait.Length;
	}
	TimeSinceHit = BIG_NUMBER;
	if (Character && Character->GetHitReactTime() >= 0.0)
	{
		TimeSinceHit = static_cast<float>(Character->GetWorld()->GetTimeSeconds() - Character->GetHitReactTime());
		if (const USkeletalMeshComponent* HitMesh = Instance->GetSkelMeshComponent())
		{
			HitDirection = HitMesh->GetComponentTransform().InverseTransformVectorNoScale(Character->GetHitReactDirection());
		}
		bHitHead = Character->WasHitReactHead();
	}
	if (!Character)
	{
		LocalVelocity = FVector::ZeroVector;
		bFalling = bCrouched = bAiming = bDead = false;
		BombAction = EWDBombAction::None;
		TargetAimPitch = 0.f;
		return;
	}

	const UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
	LocalVelocity = Character->GetActorTransform().InverseTransformVectorNoScale(Movement->Velocity);
	bFalling = Movement->IsFalling();
	bCrouched = Character->bIsCrouched;
	bAiming = Character->IsAiming();
	bDead = Character->IsDead();
	BombAction = Character->GetBombAction();
	BombActionElapsed = Character->GetBombActionElapsed();
	if (BombAction != EWDBombAction::None)
	{
		if (const USkeletalMeshComponent* BodyMesh = Instance->GetSkelMeshComponent())
		{
			BombTarget = BodyMesh->GetComponentTransform().InverseTransformPositionNoScale(Character->GetBombActionTarget());
		}
	}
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
		Hold.LeftHandGrip = Weapon->GetLeftHandGrip(*Weapon->GetThirdPersonMesh());
		Hold.LeftHandRoll = Weapon->LeftHandRollLimit;
		Hold.TorsoYaw = Weapon->ThirdPersonTorsoYaw;
		Hold.ReloadTime = Weapon->GetLastReloadDuration();
		const double Now = Character->GetWorld()->GetTimeSeconds();
		const auto TimeSince = [Now](double Time) { return Time < 0.0 ? BIG_NUMBER : static_cast<float>(Now - Time); };
		Hold.TimeSinceFire = TimeSince(Weapon->GetLastFireEffectTime());
		Hold.bAltFire = Weapon->GetLastAttack() == EWDAttack::Alt;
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

	// 무기를 든 클립은 이동 방향으로 걷는다. 아니면 다리는 캐릭터가 움직이는 쪽을 향하며,
	// 뒤로 물러날 때는 옆을 지나지 않고 돌아선다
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
	BombAlpha = FMath::FInterpTo(BombAlpha, BombAction != EWDBombAction::None ? 1.f : 0.f, DeltaSeconds, BombBlendSpeed);
	if (BombAction != EWDBombAction::None)
	{
		LastBombAction = BombAction;
	}
	// 숙인 상체는 시점을 따라 더 숙이지 않는다(폭탄을 내려다보면 머리만 숙임)
	SpineAimPitch = AimPitch * (1.f - BombAlpha);
	TorsoYaw = FMath::FInterpTo(TorsoYaw, Hold.AnimSet ? 0.f : Hold.TorsoYaw, DeltaSeconds, 10.f);
	HoldLocation = HoldLocation.IsZero() ? Hold.Location : FMath::VInterpTo(HoldLocation, Hold.Location, DeltaSeconds, 12.f);
}

bool FWDCharacterAnimInstanceProxy::Evaluate(FPoseContext& Output)
{
	// 죽은 몸은 래그돌이며 피직스가 포즈를 잡는다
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
	if (!bDead)
	{
		ApplyBombActionPose(Output);
		ApplyHitReact(Output);
	}
	return true;
}

void FWDCharacterAnimInstanceProxy::ApplyBombActionPose(FPoseContext& Output) const
{
	using namespace WDCharacterAnim;

	const float Alpha = FMath::SmoothStep(0.f, 1.f, BombAlpha);
	if (Alpha <= KINDA_SMALL_NUMBER)
	{
		return;
	}
	const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
	FCSPose<FCompactPose> Pose;
	Pose.InitPose(Output.Pose);

	// 손이 갈 곳: 폭탄(해체) 또는 놓일 자리(설치). 몸은 시점을 따라 돌아 있어 폭탄이 옆에 있을 수 있으므로,
	// 그 방향으로 상체를 틀고(다리는 그대로) 손이 닿는 거리로 당기거나 민다. 액터 프레임: 전방, 오른쪽
	const FVector2D ToTarget(BombTarget.Y, -BombTarget.X);
	const float ReachYaw = FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan2(ToTarget.Y, ToTarget.X)), -BombMaxTwist, BombMaxTwist);
	const float Reach = FMath::Clamp(ToTarget.Size(), BombReachRange.X, BombReachRange.Y);
	const float Twist = ReachYaw * Alpha;

	// 한쪽 무릎을 꿇고, 틀어진 쪽으로 상체를 숙인다. 머리는 숙인 만큼 일부 되들어 손을 본다
	KneelOnRightKnee(Pose, Alpha);
	const FVector LeanAxis = AxisRotation(FVector::UpVector, Twist).RotateVector(FVector::ForwardVector);
	const FQuat Step = AxisRotation(LeanAxis, -BombLean * Alpha / 3.f) * AxisRotation(FVector::UpVector, Twist * BombTwistShare / 3.f);
	RotateBone(Pose, FindBone(Bones, TEXT("spine_01")), Step);
	RotateBone(Pose, FindBone(Bones, TEXT("spine_02")), Step);
	RotateBone(Pose, FindBone(Bones, TEXT("spine_03")), Step);
	RotateBone(Pose, FindBone(Bones, TEXT("neck_01")), AxisRotation(LeanAxis, BombHeadLift * Alpha));

	// 두 손은 그 자리 양옆에서 번갈아 누르고 만진다. 해체는 그보다 조금 빠르게
	const FVector2D WorkForward(FMath::Cos(FMath::DegreesToRadians(ReachYaw)), FMath::Sin(FMath::DegreesToRadians(ReachYaw)));
	const FVector2D WorkRight(-WorkForward.Y, WorkForward.X);
	const float Phase = UE_TWO_PI * BombPlantWorkRate * BombActionElapsed;
	const TCHAR* const UpperArms[] = { TEXT("upperarm_l"), TEXT("upperarm_r") };
	const TCHAR* const LowerArms[] = { TEXT("lowerarm_l"), TEXT("lowerarm_r") };
	const TCHAR* const Hands[] = { TEXT("hand_l"), TEXT("hand_r") };
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const FCompactPoseBoneIndex UpperArm = FindBone(Bones, UpperArms[Side]);
		const FCompactPoseBoneIndex LowerArm = FindBone(Bones, LowerArms[Side]);
		const FCompactPoseBoneIndex Hand = FindBone(Bones, Hands[Side]);
		if (!UpperArm.IsValid() || !LowerArm.IsValid() || !Hand.IsValid())
		{
			continue;
		}
		// 액터 프레임: 왼손(Side 0)은 왼쪽(-오른쪽)
		const float Outward = Side == 0 ? -1.f : 1.f;
		// 설치는 두 손이 번갈아 누르고, 해체는 왼손이 받치고 오른손이 여러 자리를 짚는다(1인칭과 같은 박자)
		FVector Work(FMath::Cos(Phase + Side * UE_PI) * BombHandWiggle, 0.f, FMath::Max(0.f, FMath::Sin(Phase + Side * UE_PI)) * BombHandPress);
		if (LastBombAction == EWDBombAction::Defuse)
		{
			Work = Side == 0 ? WDBombHandWork::DefuseLeftHand(BombActionElapsed) : WDBombHandWork::DefuseRightHand(BombActionElapsed) * BombDefuseWorkScale;
			Work.Z += BombDefuseHandLift;
		}
		const FVector2D Planar = WorkForward * (Reach + Work.X) + WorkRight * (BombHandSpacing * Outward + Work.Y);
		const float HandHeight = LastBombAction == EWDBombAction::Defuse ? BombHandHeight : BombPlantHandHeight;
		const FVector Target = ToComponent(FVector(Planar.X, Planar.Y, HandHeight + Work.Z));

		const FTransform OldLower = Pose.GetComponentSpaceTransform(LowerArm);
		const FTransform OldHand = Pose.GetComponentSpaceTransform(Hand);
		const FVector Location = FMath::Lerp(OldHand.GetLocation(), Target, Alpha);
		// 팔꿈치는 옆 바깥 · 위로 벌어진다
		const FVector Shoulder = Pose.GetComponentSpaceTransform(UpperArm).GetLocation();
		const FVector Elbow = (Shoulder + Location) * 0.5f + ToComponent(FVector(0.f, ElbowOut * Outward, ElbowDown * 0.5f));
		FTransform UpperTransform = Pose.GetComponentSpaceTransform(UpperArm);
		FTransform LowerTransform = OldLower;
		FTransform HandTransform = OldHand;
		AnimationCore::SolveTwoBoneIK(UpperTransform, LowerTransform, HandTransform, Elbow, Location, false, 1.0, 1.0);
		// 손목은 아래팔에 대해 들어오던 포즈 그대로 두고, 손끝을 아래로 꺾어 바닥을 짚게 한다
		const FQuat HandInLower = OldLower.GetRotation().Inverse() * OldHand.GetRotation();
		const FQuat Kept = LowerTransform.GetRotation() * HandInLower;
		const FVector ForearmAxis = (HandTransform.GetLocation() - LowerTransform.GetLocation()).GetSafeNormal();
		const FVector Sideways = FVector::CrossProduct(ForearmAxis, FVector::UpVector).GetSafeNormal();
		const FQuat Bend = Sideways.IsZero() ? FQuat::Identity : FQuat(Sideways, FMath::DegreesToRadians(BombWristBend));
		HandTransform.SetRotation((FQuat::Slerp(OldHand.GetRotation(), Bend * Kept, Alpha)).GetNormalized());

		const FBoneTransform Transforms[] = { { UpperArm, UpperTransform }, { LowerArm, LowerTransform }, { Hand, HandTransform } };
		Pose.SafeSetCSBoneTransforms(MakeArrayView(Transforms));
	}

	FCSPose<FCompactPose>::ConvertComponentPosesToLocalPoses(MoveTemp(Pose), Output.Pose);
}

void FWDCharacterAnimInstanceProxy::KneelOnRightKnee(FCSPose<FCompactPose>& Pose, float Alpha) const
{
	using namespace WDCharacterAnim;

	const FBoneContainer& Bones = Pose.GetPose().GetBoneContainer();
	const FCompactPoseBoneIndex Pelvis = FindBone(Bones, TEXT("pelvis"));
	const FCompactPoseBoneIndex Thighs[] = { FindBone(Bones, TEXT("thigh_l")), FindBone(Bones, TEXT("thigh_r")) };
	const FCompactPoseBoneIndex Calves[] = { FindBone(Bones, TEXT("calf_l")), FindBone(Bones, TEXT("calf_r")) };
	const FCompactPoseBoneIndex Feet[] = { FindBone(Bones, TEXT("foot_l")), FindBone(Bones, TEXT("foot_r")) };
	for (int32 Side = 0; Side < 2; ++Side)
	{
		if (!Pelvis.IsValid() || !Thighs[Side].IsValid() || !Calves[Side].IsValid() || !Feet[Side].IsValid())
		{
			return;
		}
	}

	// 다리가 향한 방향(메시 공간 +Y가 정면, 이동 중이면 LegYaw만큼 돈다)
	const FQuat LegTurn = AxisRotation(FVector::UpVector, LegYaw);
	const FVector Forward = LegTurn.RotateVector(FVector(0.f, 1.f, 0.f));
	const FVector Left = LegTurn.RotateVector(FVector(1.f, 0.f, 0.f));
	const FVector FootL = Pose.GetComponentSpaceTransform(Feet[0]).GetLocation();
	const FVector FootR = Pose.GetComponentSpaceTransform(Feet[1]).GetLocation();
	// 바닥에 선 발목 높이. 무릎(종아리 뼈 머리)도 바닥에 닿으면 대략 이 높이다
	const float AnkleZ = FMath::Min(FootL.Z, FootR.Z);
	const float ThighLength = FVector::Dist(Pose.GetComponentSpaceTransform(Thighs[1]).GetLocation(), Pose.GetComponentSpaceTransform(Calves[1]).GetLocation());
	const float CalfLength = FVector::Dist(Pose.GetComponentSpaceTransform(Calves[1]).GetLocation(), FootR);

	// 오른 엉덩이가 무릎 위 허벅지 길이만큼에 오도록 골반을 내리고 앞으로 기울인다(앉기로 이미 내려가 있으면 그만큼 덜)
	const float HipHeight = AnkleZ + ThighLength * FMath::Cos(FMath::DegreesToRadians(BombThighTilt));
	const float Drop = FMath::Max(0.f, Pose.GetComponentSpaceTransform(Thighs[1]).GetLocation().Z - HipHeight) * Alpha;
	FTransform PelvisTransform = Pose.GetComponentSpaceTransform(Pelvis);
	PelvisTransform.AddToTranslation(FVector(0.f, 0.f, -Drop));
	PelvisTransform.SetRotation((AxisRotation(Left, -BombPelvisTilt * Alpha) * PelvisTransform.GetRotation()).GetNormalized());
	const FBoneTransform PelvisBone(Pelvis, PelvisTransform);
	Pose.SafeSetCSBoneTransforms(MakeArrayView(&PelvisBone, 1));

	// 꿇은 다리: 무릎은 엉덩이 조금 앞 바닥, 정강이는 뒤로 눕고 발가락을 세운다
	const FVector HipR = Pose.GetComponentSpaceTransform(Thighs[1]).GetLocation();
	FVector Knee = HipR + Forward * ThighLength * FMath::Sin(FMath::DegreesToRadians(BombThighTilt));
	Knee.Z = AnkleZ;
	const float BackFootRise = BombBackFootLift;
	const float ShinRun = FMath::Sqrt(FMath::Max(FMath::Square(CalfLength) - FMath::Square(BackFootRise), 1.f));
	const FVector KneelFoot = Knee - Forward * ShinRun + FVector(0.f, 0.f, BackFootRise);
	SolveLimbKeepEnd(Pose, Thighs[1], Calves[1], Feet[1], FMath::Lerp(FootR, KneelFoot, Alpha), Knee + Forward * 30.f - FVector(0.f, 0.f, 10.f));

	// 앞 다리: 발을 앞으로 디디고 무릎은 앞 위로 선다
	const FVector StepFoot = FootL + Forward * BombFrontStep * Alpha;
	const FVector HipL = Pose.GetComponentSpaceTransform(Thighs[0]).GetLocation();
	SolveLimb(Pose, Thighs[0], Calves[0], Feet[0], StepFoot, Pose.GetComponentSpaceTransform(Feet[0]).GetRotation(),
		(HipL + StepFoot) * 0.5f + Forward * KneeForward + FVector(0.f, 0.f, 20.f));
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
			// 걷기와 달리기는 한 걸음 위상을 공유해 발 디딤이 맞는다
			FPoseContext Stride(Output);
			Sample(WalkClip, WDGait::ClipTime(*WalkClip, StridePhase), Stride);

			const float RunAlpha = FMath::Clamp((Speed - WalkSpeed) / (RunSpeed - WalkSpeed), 0.f, 1.f);
			if (RunAlpha > KINDA_SMALL_NUMBER)
			{
				FPoseContext Run(Output);
				Sample(RunClip, WDGait::ClipTime(*RunClip, StridePhase), Run);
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

	// 캐릭터는 캡슐이 옮기므로, 클립 자체의 이동이 몸을 캡슐에서 멀어지게 하지 않게 한다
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

	const float CrouchDrop = CrouchDepth * CrouchAlpha;
	DropPelvis(Pose, CrouchDrop);
	return CrouchDrop;
}

void FWDCharacterAnimInstanceProxy::DropPelvis(FCSPose<FCompactPose>& Pose, float Drop) const
{
	using namespace WDCharacterAnim;

	// 엉덩이를 낮추고 다리를 굽혀 발이 클립이 둔 자리에 있게 한다
	const FBoneContainer& Bones = Pose.GetPose().GetBoneContainer();
	const FCompactPoseBoneIndex Pelvis = FindBone(Bones, TEXT("pelvis"));
	if (Drop > KINDA_SMALL_NUMBER && Pelvis.IsValid())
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
		PelvisTransform.AddToTranslation(FVector(0.f, 0.f, -Drop));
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
}

void FWDCharacterAnimInstanceProxy::TurnSpine(FCSPose<FCompactPose>& Pose) const
{
	using namespace WDCharacterAnim;

	// 가슴은 다리에서 시점 쪽으로 돌아가며 조준에 맞춰 기울고, 머리는 그 방향을 똑바로 본다
	const FBoneContainer& Bones = Pose.GetPose().GetBoneContainer();
	const FQuat SpineYaw = AxisRotation(FVector::UpVector, (TorsoYaw - LegYaw) / 3.f);
	const FQuat SpinePitch = AxisRotation(FVector::ForwardVector, SpineAimPitch * SpinePitchShare / 3.f);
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

	// 발사하면 무기가 뒤와 위로 차고, 재장전 동안은 몸 쪽 아래로 기운다
	const float Kick = FMath::Max(0.f, 1.f - Hold.TimeSinceFire / FireKickTime);
	const float ReloadAlpha = FMath::Clamp(FMath::Min(Hold.TimeSinceReload, Hold.ReloadTime - Hold.TimeSinceReload) / ReloadBlendTime, 0.f, 1.f);

	// 무기는 시점 방향을 가리키며 어깨를 중심으로 휘둘리고, 조준하면 눈높이로 올라간다
	FVector Grip = HoldLocation;
	Grip.X -= FireKickBack * Kick;
	Grip.Y *= FMath::Lerp(1.f, AimRightScale, AimAlpha);
	Grip.Z += AimRaise * AimAlpha - CrouchDrop;
	const FVector Pivot = ToComponent(AimPivot - FVector(0.f, 0.f, CrouchDrop));
	const FQuat WeaponRotation = AxisRotation(FVector::ForwardVector, AimPitch + FireKickPitch * Kick - ReloadTilt * ReloadAlpha);
	// 무기 메시는 몸 메시처럼 +Y를 향하고 +Z가 위다
	const FTransform Weapon(WeaponRotation, Pivot + WeaponRotation.RotateVector(ToComponent(Grip) - Pivot));
	const FTransform SocketInverse = WeaponSocket.Inverse();

	const FCompactPoseBoneIndex UpperArmR = FindBone(Bones, TEXT("upperarm_r"));
	if (UpperArmR.IsValid())
	{
		const FTransform HandR = SocketInverse * Weapon;
		const FVector Shoulder = Pose.GetComponentSpaceTransform(UpperArmR).GetLocation();
		const FVector Elbow = (Shoulder + HandR.GetLocation()) * 0.5f + ToComponent(FVector(0.f, ElbowOut, -ElbowDown));
		SolveLimb(Pose, UpperArmR, FindBone(Bones, TEXT("lowerarm_r")), FindBone(Bones, TEXT("hand_r")), HandR.GetLocation(), HandR.GetRotation(), Elbow, TEXT("lowerarm_r"));
	}

	const FCompactPoseBoneIndex UpperArmL = FindBone(Bones, TEXT("upperarm_l"));
	if (Hold.bTwoHanded && UpperArmL.IsValid())
	{
		FTransform LeftGrip = Hold.LeftHandGrip;
		LeftGrip.BlendWith(FTransform(ReloadLeftHandGrip), ReloadAlpha);
		FTransform HandL = WDHandPose::LeftHandOnWeapon(Weapon, SocketInverse, LeftGrip);
		const FVector Shoulder = Pose.GetComponentSpaceTransform(UpperArmL).GetLocation();
		const FCompactPoseBoneIndex LowerArmL = FindBone(Bones, TEXT("lowerarm_l"));
		const FCompactPoseBoneIndex HandBoneL = FindBone(Bones, TEXT("hand_l"));
		if (LowerArmL.IsValid() && HandBoneL.IsValid())
		{
			const FVector Elbow = EaseLeftWrist(Pose, UpperArmL, LowerArmL, HandBoneL, Weapon, LeftGrip, Hold.LeftHandRoll * (1.f - ReloadAlpha),
				(Shoulder + HandL.GetLocation()) * 0.5f + ToComponent(FVector(0.f, -ElbowOut, -ElbowDown)), HandL);
			SolveLimb(Pose, UpperArmL, LowerArmL, HandBoneL, HandL.GetLocation(), HandL.GetRotation(), Elbow, TEXT("lowerarm_l"));
		}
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

	// 캐릭터는 캡슐이 옮기므로, 클립 자체의 이동이 몸을 캡슐에서 멀어지게 하지 않게 한다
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
			Sample(Clip, WDGait::ClipTime(*Clip, Phase), Output);
		}
		else
		{
			FPoseContext Direction(Output);
			Sample(Clip, WDGait::ClipTime(*Clip, Phase), Direction);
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

	// 재장전 클립을 무기 재장전 시간에 맞춰 늘린다
	const float ReloadAlpha = Set.Reload ? ActionWeight(Hold.TimeSinceReload, Hold.ReloadTime) : 0.f;
	if (ReloadAlpha > 0.f)
	{
		FPoseContext Reload(Output);
		Sample(Set.Reload, Hold.TimeSinceReload / Hold.ReloadTime * Set.Reload->GetPlayLength(), Reload);
		BlendUpperBody(Output, Reload, ReloadAlpha);
		ActionAlpha = FMath::Max(ActionAlpha, ReloadAlpha);
	}

	float FirePlayRate = 1.f;
	const UAnimSequence* FireClip = Set.GetFireClip(Hold.bAltFire ? EWDAttack::Alt : EWDAttack::Primary, FirePlayRate);
	const float FireClipTime = Hold.TimeSinceFire * FirePlayRate;
	if (FireClip && FireClipTime < FireClip->GetPlayLength())
	{
		FPoseContext Fire(Output);
		Sample(FireClip, FireClipTime, Fire);
		if (FireClip->IsValidAdditive() && FireClip->GetAdditiveAnimType() == AAT_RotationOffsetMeshSpace)
		{
			FAnimationPoseData BaseData(Output);
			const FAnimationPoseData FireData(Fire);
			FAnimationRuntime::AccumulateMeshSpaceRotationAdditiveToLocalPose(BaseData, FireData, 1.f);
		}
		else
		{
			const float FireAlpha = ActionWeight(FireClipTime, FireClip->GetPlayLength());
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

	// 클립은 다른 무기용이므로 오른손을 돌려 이 무기를 시점 방향으로 향하게 하고 왼손이 쥔다.
	// 동작이 손을 차지하는 동안은 제외
	const float HoldAlpha = 1.f - ActionAlpha;
	if (Hold.bTwoHanded)
	{
		// 클립의 받치는 손가락은 펴져 있어 1인칭처럼 총열 덮개를 감싸 쥐게 한다(동작 중엔 클립 손가락)
		WDHandPose::GripFingersFromRefPose(Output.Pose, TEXT("l"), FingerCurl, HoldAlpha);
	}

	const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
	FCSPose<FCompactPose> Pose;
	Pose.InitPose(Output.Pose);

	// 클립은 무기를 수평으로 들고 있으므로, 팔과 머리가 시점을 따르도록 가슴이 조준 피치 전부를 받는다
	const FQuat SpinePitch = AxisRotation(FVector::ForwardVector, SpineAimPitch / 3.f);
	RotateBone(Pose, FindBone(Bones, TEXT("spine_03")), SpinePitch);
	RotateBone(Pose, FindBone(Bones, TEXT("spine_04")), SpinePitch);
	RotateBone(Pose, FindBone(Bones, TEXT("spine_05")), SpinePitch);

	const FCompactPoseBoneIndex HandR = FindBone(Bones, TEXT("hand_r"));
	if (HoldAlpha > KINDA_SMALL_NUMBER && HandR.IsValid())
	{
		const int32 Request = ClipLeftGripRequest.load();
		const FCompactPoseBoneIndex ClipHandL = FindBone(Bones, TEXT("hand_l"));
		if (LoggedClipLeftGrip != Request && ClipHandL.IsValid())
		{
			LoggedClipLeftGrip = Request;
			const FTransform Grip = ClipLeftGrip(Pose.GetComponentSpaceTransform(ClipHandL), Pose.GetComponentSpaceTransform(HandR), WeaponSocket);
			const FRotator Rotation = Grip.Rotator();
			// 어느 몸인지는 위치로 가린다(진열 맵은 무기마다 Y가 다름)
			const FVector Where = GetComponentTransform().GetLocation();
			UE_LOG(LogTemp, Log, TEXT("CLIPGRIP (%.0f, %.0f) %s [[%.2f, %.2f, %.2f], [%.1f, %.1f, %.1f]]"), Where.X, Where.Y,
				Hold.AnimSet ? *Hold.AnimSet->GetName() : TEXT("-"), Grip.GetLocation().X, Grip.GetLocation().Y, Grip.GetLocation().Z,
				Rotation.Roll, Rotation.Pitch, Rotation.Yaw);
		}

		const float Kick = FMath::Max(0.f, 1.f - Hold.TimeSinceFire / FireKickTime);
		// 무기 메시는 몸 메시처럼 +Y를 향하고 +Z가 위다
		const FQuat AimRotation = AxisRotation(FVector::ForwardVector, AimPitch + FireKickPitch * Kick);
		FTransform HandRTransform = Pose.GetComponentSpaceTransform(HandR);
		const FQuat Correction = AimRotation * (WeaponSocket * HandRTransform).GetRotation().Inverse();
		HandRTransform.SetRotation((FQuat::Slerp(FQuat::Identity, Correction, HoldAlpha) * HandRTransform.GetRotation()).GetNormalized());
		// 무기는 가슴에서 떨어져 들리고, 팔은 그 뒤를 따라가며 클립이 굽히는 대로 굽는다
		HandRTransform.AddToTranslation(AimRotation.RotateVector(ToComponent(Hold.HoldOffset)) * HoldAlpha);
		const FCompactPoseBoneIndex UpperArmR = FindBone(Bones, TEXT("upperarm_r"));
		const FCompactPoseBoneIndex LowerArmR = FindBone(Bones, TEXT("lowerarm_r"));
		if (UpperArmR.IsValid() && LowerArmR.IsValid())
		{
			SolveLimb(Pose, UpperArmR, LowerArmR, HandR, HandRTransform.GetLocation(), HandRTransform.GetRotation(),
				Pose.GetComponentSpaceTransform(LowerArmR).GetLocation(), TEXT("lowerarm_r"));
		}

		const FCompactPoseBoneIndex UpperArmL = FindBone(Bones, TEXT("upperarm_l"));
		const FCompactPoseBoneIndex LowerArmL = FindBone(Bones, TEXT("lowerarm_l"));
		const FCompactPoseBoneIndex HandL = FindBone(Bones, TEXT("hand_l"));
		if (Hold.bTwoHanded && UpperArmL.IsValid() && LowerArmL.IsValid() && HandL.IsValid())
		{
			const FTransform Weapon = WeaponSocket * HandRTransform;
			FTransform Grip = WDHandPose::LeftHandOnWeapon(Weapon, WeaponSocket.Inverse(), Hold.LeftHandGrip);
			// 클립의 팔꿈치가 팔이 굽는 방향을 보여 주지만, 이 무기를 쥔 손 방향과는 어긋나 손목이 꺾이므로 손과 함께 고친다
			const FVector ClipElbow = Pose.GetComponentSpaceTransform(LowerArmL).GetLocation();
			const FVector EasedElbow = EaseLeftWrist(Pose, UpperArmL, LowerArmL, HandL, Weapon, Hold.LeftHandGrip, Hold.LeftHandRoll, ClipElbow, Grip);
			const FTransform Current = Pose.GetComponentSpaceTransform(HandL);
			SolveLimb(Pose, UpperArmL, LowerArmL, HandL, FMath::Lerp(Current.GetLocation(), Grip.GetLocation(), HoldAlpha),
				FQuat::Slerp(Current.GetRotation(), Grip.GetRotation(), HoldAlpha), FMath::Lerp(ClipElbow, EasedElbow, HoldAlpha), TEXT("lowerarm_l"));
		}
	}

	FCSPose<FCompactPose>::ConvertComponentPosesToLocalPoses(MoveTemp(Pose), Output.Pose);
}

void FWDCharacterAnimInstanceProxy::ApplyHitReact(FPoseContext& Output) const
{
	using namespace WDCharacterAnim;

	if (TimeSinceHit >= HitReactRise + HitReactRecover)
	{
		return;
	}
	// 빠르게 젖히고 천천히 돌아온다
	const float Recover = FMath::Clamp((TimeSinceHit - HitReactRise) / HitReactRecover, 0.f, 1.f);
	const float Alpha = TimeSinceHit < HitReactRise ? TimeSinceHit / HitReactRise : FMath::Square(1.f - Recover);
	// 위쪽 본을 탄이 날아간 쪽으로 넘기는 축. 크기는 수평 성분이라 위아래로 맞으면 덜 젖힌다
	const FVector Axis = FVector::CrossProduct(FVector::UpVector, HitDirection);
	const float AxisSize = Axis.Size();
	if (Alpha <= KINDA_SMALL_NUMBER || AxisSize <= KINDA_SMALL_NUMBER)
	{
		return;
	}
	const FVector AxisNormal = Axis / AxisSize;
	const float Spine = (bHitHead ? HitReactSpineHead : HitReactSpineBody) * Alpha * AxisSize;
	const float Head = (bHitHead ? HitReactHeadHead : HitReactHeadBody) * Alpha * AxisSize;

	FCSPose<FCompactPose> Pose;
	Pose.InitPose(Output.Pose);
	const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
	const FQuat SpineStep = AxisRotation(AxisNormal, Spine / 3.f);
	RotateBone(Pose, FindBone(Bones, TEXT("spine_03")), SpineStep);
	RotateBone(Pose, FindBone(Bones, TEXT("spine_04")), SpineStep);
	RotateBone(Pose, FindBone(Bones, TEXT("spine_05")), SpineStep);
	RotateBone(Pose, FindBone(Bones, TEXT("head")), AxisRotation(AxisNormal, Head));
	FCSPose<FCompactPose>::ConvertComponentPosesToLocalPoses(MoveTemp(Pose), Output.Pose);
}

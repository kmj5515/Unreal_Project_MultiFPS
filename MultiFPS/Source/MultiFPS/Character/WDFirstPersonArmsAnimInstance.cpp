// Copyright Epic Games, Inc. All Rights Reserved.

#include "Character/WDFirstPersonArmsAnimInstance.h"
#include "Animation/AnimNodeBase.h"
#include "BonePose.h"
#include "Character/WDCharacter.h"
#include "Character/WDHandPose.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkeletalMeshSocket.h"
#include "TwoBoneIK.h"
#include "Weapon/WDEquipmentComponent.h"
#include "Weapon/WDWeapon.h"

namespace WDFirstPersonArms
{
	// 팔꿈치는 아래로, 약간 바깥쪽으로 늘어진다. 메시 컴포넌트 공간(+X는 몸의 왼쪽)
	constexpr float ElbowOut = 15.f;
	constexpr float ElbowDown = 40.f;
	// 그립 주위에서 각 마디가 굽는 정도
	constexpr float FingerCurl = 45.f;
	// 손이 멀어도 팔꿈치는 이만큼(펴진 팔 대비 도) 굽어 있게, 모자란 거리는 쇄골을 손 쪽으로 돌려(어깨 내밈) 메운다.
	// 쇄골은 MaxShoulderReach도까지만 돈다
	constexpr float MinElbowBend = 20.f;
	constexpr float MaxShoulderReach = 40.f;
	// 받치는 왼손의 손목 꺾임 줄이기(WDHandPose::FWristEase): 팔꿈치가 기본 방향(ElbowOut · ElbowDown)에서
	// 어깨-손 축 둘레로 도는 최대 각도(도). 손을 굴리는 각도는 무기마다(AWDWeapon::LeftHandRollLimit)
	constexpr float LeftElbowSwivel = 45.f;
	const FName WeaponSocketName(TEXT("Weapon"));
	// 해체 손: 두 손을 앞 아래로 펴서(손바닥 아래) 번갈아 누르는 깊이 · 앞뒤로 만지는 폭(cm), 초당 횟수
	constexpr float DefusePress = 2.5f;
	constexpr float DefuseWiggle = 1.5f;
	constexpr float DefuseWorkRate = 2.2f;

	FWDFirstPersonHandPose DefuseHands()
	{
		FWDFirstPersonHandPose Hands;
		Hands.bOpenHands = true;
		Hands.bMirrorLeftHand = true;
		Hands.RightHandLocation = FVector(-11.f, 46.f, 145.f);
		Hands.RightHandRotation = FRotator(-30.f, 0.f, -80.f);
		Hands.FingerCurl = 25.f;
		return Hands;
	}

	FCompactPoseBoneIndex FindBone(const FBoneContainer& Bones, const TCHAR* Name)
	{
		const int32 MeshIndex = Bones.GetPoseBoneIndexForBoneName(FName(Name));
		return MeshIndex == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshIndex));
	}

	/** 손이 팔꿈치를 MinElbowBend 이상 굽힌 채 닿을 만큼 쇄골(윗팔의 부모)을 손 쪽으로 돌린다. 자식 뼈는 따라온다. */
	void ReachShoulder(FCSPose<FCompactPose>& Pose, const FBoneContainer& Bones, FCompactPoseBoneIndex UpperArm,
		FCompactPoseBoneIndex LowerArm, FCompactPoseBoneIndex Hand, const FVector& Target)
	{
		const FCompactPoseBoneIndex Clavicle = Bones.GetParentBoneIndex(UpperArm);
		if (!Clavicle.IsValid())
		{
			return;
		}
		const FVector Shoulder = Pose.GetComponentSpaceTransform(UpperArm).GetLocation();
		const FVector Elbow = Pose.GetComponentSpaceTransform(LowerArm).GetLocation();
		const float UpperLength = FVector::Dist(Shoulder, Elbow);
		const float LowerLength = FVector::Dist(Elbow, Pose.GetComponentSpaceTransform(Hand).GetLocation());
		// 팔꿈치를 MinElbowBend만큼 굽혔을 때 어깨-손 거리
		const float Reach = FMath::Sqrt(FMath::Square(UpperLength) + FMath::Square(LowerLength)
			+ 2.f * UpperLength * LowerLength * FMath::Cos(FMath::DegreesToRadians(MinElbowBend)));
		if (FVector::Dist(Shoulder, Target) <= Reach)
		{
			return;
		}

		// 쇄골 뿌리 C를 중심으로 어깨 U를 C-U-목표 평면에서 목표 쪽으로 돌려 |U' - 목표| = Reach가 되는 각도
		FTransform ClavicleTransform = Pose.GetComponentSpaceTransform(Clavicle);
		const FVector Root = ClavicleTransform.GetLocation();
		const FVector ToShoulder = Shoulder - Root;
		const FVector ToTarget = Target - Root;
		const float ClavicleLength = ToShoulder.Size();
		const float TargetDistance = ToTarget.Size();
		const FVector Axis = FVector::CrossProduct(ToShoulder, ToTarget).GetSafeNormal();
		if (ClavicleLength <= UE_KINDA_SMALL_NUMBER || Axis.IsZero())
		{
			return;
		}
		const float Between = FMath::Acos(FMath::Clamp(FVector::DotProduct(ToShoulder, ToTarget) / (ClavicleLength * TargetDistance), -1.f, 1.f));
		const float Remaining = FMath::Acos(FMath::Clamp((FMath::Square(ClavicleLength) + FMath::Square(TargetDistance) - FMath::Square(Reach))
			/ (2.f * ClavicleLength * TargetDistance), -1.f, 1.f));
		const float Angle = FMath::Min(Between - Remaining, FMath::DegreesToRadians(MaxShoulderReach));
		if (Angle <= 0.f)
		{
			return;
		}
		ClavicleTransform.SetRotation(FQuat(Axis, Angle) * ClavicleTransform.GetRotation());
		const FBoneTransform Transforms[] = { { Clavicle, ClavicleTransform } };
		Pose.SafeSetCSBoneTransforms(MakeArrayView(Transforms));
	}

	/**
	 * 윗팔과 아래팔을 굽혀 손이 HandTarget에 닿게 하며, 팔꿈치는 팔 중간에서 ElbowOffset 쪽으로 향한다.
	 * Ease가 있으면 손목이 덜 꺾이게 손을 굴리고 팔꿈치를 돌린다(WDHandPose::EaseWrist).
	 */
	void SolveArm(FCSPose<FCompactPose>& Pose, const FBoneContainer& Bones, const TCHAR* UpperArmName, const TCHAR* LowerArmName,
		const TCHAR* HandName, const FTransform& HandTarget, const FVector& ElbowOffset, const WDHandPose::FWristEase* Ease = nullptr)
	{
		FTransform HandTransform = HandTarget;
		const FCompactPoseBoneIndex UpperArm = FindBone(Bones, UpperArmName);
		const FCompactPoseBoneIndex LowerArm = FindBone(Bones, LowerArmName);
		const FCompactPoseBoneIndex Hand = FindBone(Bones, HandName);
		if (!UpperArm.IsValid() || !LowerArm.IsValid() || !Hand.IsValid())
		{
			return;
		}

		ReachShoulder(Pose, Bones, UpperArm, LowerArm, Hand, HandTransform.GetLocation());
		FTransform UpperArmTransform = Pose.GetComponentSpaceTransform(UpperArm);
		FTransform LowerArmTransform = Pose.GetComponentSpaceTransform(LowerArm);
		FTransform HandBoneTransform = Pose.GetComponentSpaceTransform(Hand);
		const FQuat RestHandInLowerArm = LowerArmTransform.GetRotation().Inverse() * HandBoneTransform.GetRotation();
		FVector Elbow = (UpperArmTransform.GetLocation() + HandTransform.GetLocation()) * 0.5f + ElbowOffset;
		if (Ease)
		{
			Elbow = WDHandPose::EaseWrist(Bones, Hand, UpperArmTransform.GetLocation(),
				FVector::Dist(UpperArmTransform.GetLocation(), LowerArmTransform.GetLocation()),
				FVector::Dist(LowerArmTransform.GetLocation(), HandBoneTransform.GetLocation()), Elbow, *Ease, HandTransform);
		}
		AnimationCore::SolveTwoBoneIK(UpperArmTransform, LowerArmTransform, HandBoneTransform, Elbow, HandTransform.GetLocation(), false, 1.0, 1.0);

		// 손을 팔뚝 축 둘레로 돌리는 만큼은 팔뚝이 함께 비틀려야 한다. 손만 돌리면 손목 살이 꽈배기처럼 꼬인다(칼 · 살펴보기).
		// 기준 자세의 손-아래팔 관계를 중립으로 보고 그 비틀림을 팔뚝 트위스트 뼈에 손목에서 가까운 만큼 나눈다.
		// 아래팔 뼈째 돌리면 팔꿈치 쪽 소매까지 돌아 찢어져 보인다. 남는 꺾임(스윙)만 손목에 둔다
		const FVector ForearmAxis = (HandBoneTransform.GetLocation() - LowerArmTransform.GetLocation()).GetSafeNormal();
		FQuat Twist = FQuat::Identity;
		if (!ForearmAxis.IsZero())
		{
			const FQuat NeutralHand = LowerArmTransform.GetRotation() * RestHandInLowerArm;
			FQuat Swing;
			(HandTransform.GetRotation() * NeutralHand.Inverse()).ToSwingTwist(ForearmAxis, Swing, Twist);
		}
		HandBoneTransform.SetRotation(HandTransform.GetRotation());

		const FBoneTransform Transforms[] = { { UpperArm, UpperArmTransform }, { LowerArm, LowerArmTransform }, { Hand, HandBoneTransform } };
		Pose.SafeSetCSBoneTransforms(MakeArrayView(Transforms));

		if (Twist.IsIdentity())
		{
			return;
		}
		FVector TwistAxis;
		float TwistAngle;
		Twist.ToAxisAndAngle(TwistAxis, TwistAngle);
		// 나눠 줄 때 짧은 쪽으로 돌게(0~2π를 -π~π로)
		TwistAngle = FMath::UnwindRadians(TwistAngle);
		const FVector ElbowJoint = LowerArmTransform.GetLocation();
		const float ForearmLength = FVector::Dist(ElbowJoint, HandBoneTransform.GetLocation());
		// lowerarm_r → lowerarm_twist_01_r, lowerarm_twist_02_r
		const FString LowerArmString(LowerArmName);
		const FString Side = LowerArmString.Right(2);
		const FString TwistPrefix = LowerArmString.LeftChop(2) + TEXT("_twist_0");
		for (int32 Number = 1; Number <= 2; ++Number)
		{
			const FCompactPoseBoneIndex TwistBone = FindBone(Bones, *FString::Printf(TEXT("%s%d%s"), *TwistPrefix, Number, *Side));
			if (!TwistBone.IsValid() || ForearmLength <= UE_KINDA_SMALL_NUMBER)
			{
				continue;
			}
			FTransform TwistTransform = Pose.GetComponentSpaceTransform(TwistBone);
			const float Share = FMath::Clamp(FVector::Dist(ElbowJoint, TwistTransform.GetLocation()) / ForearmLength, 0.f, 1.f);
			TwistTransform.SetRotation(FQuat(TwistAxis, TwistAngle * Share) * TwistTransform.GetRotation());
			const FBoneTransform TwistBoneTransform[] = { { TwistBone, TwistTransform } };
			Pose.SafeSetCSBoneTransforms(MakeArrayView(TwistBoneTransform));
		}
	}
}

FAnimInstanceProxy* UWDFirstPersonArmsAnimInstance::CreateAnimInstanceProxy()
{
	return new FWDFirstPersonArmsAnimInstanceProxy(this);
}

void FWDFirstPersonArmsAnimInstanceProxy::PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds)
{
	FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);

	bHasWeapon = false;
	RightHandWork = LeftHandWork = FVector::ZeroVector;
	const USkeletalMeshComponent* Mesh = InAnimInstance->GetSkelMeshComponent();
	const AWDCharacter* Character = Cast<AWDCharacter>(InAnimInstance->GetOwningActor());
	const AWDWeapon* CurrentWeapon = Character && Character->GetEquipment() ? Character->GetEquipment()->GetCurrentWeapon() : nullptr;
	const USkeletalMesh* MeshAsset = Mesh ? Mesh->GetSkeletalMeshAsset() : nullptr;
	const USkeletalMeshSocket* Socket = MeshAsset ? MeshAsset->FindSocket(WDFirstPersonArms::WeaponSocketName) : nullptr;
	if (!Socket)
	{
		return;
	}

	// 해체: 무기는 숨어 있고(AWDCharacter::SetBombAction) 두 손을 펴서 앞 아래에서 번갈아 누르고 만진다
	if (Character && Character->GetBombAction() == EWDBombAction::Defuse)
	{
		bHasWeapon = true;
		bTwoHanded = false;
		BoltHandAlpha = 0.f;
		WeaponSocket = Socket->GetSocketLocalTransform();
		HandPose = WDFirstPersonArms::DefuseHands();
		const float Phase = UE_TWO_PI * WDFirstPersonArms::DefuseWorkRate * Character->GetBombActionElapsed();
		const auto Work = [](float HandPhase)
		{
			return FVector(0.f, FMath::Cos(HandPhase) * WDFirstPersonArms::DefuseWiggle, -FMath::Max(0.f, FMath::Sin(HandPhase)) * WDFirstPersonArms::DefusePress);
		};
		RightHandWork = Work(Phase);
		LeftHandWork = Work(Phase + UE_PI);
		return;
	}
	if (!CurrentWeapon)
	{
		return;
	}

	// 둘 다 1인칭 리그에 달려 있어 리그가 어떻게 움직여도 안정적이다
	bHasWeapon = true;
	FTransform WeaponMesh = CurrentWeapon->GetFirstPersonMesh()->GetComponentTransform().GetRelativeTransform(Mesh->GetComponentTransform());
	WeaponMesh.SetScale3D(FVector::OneVector);
	// 아래 계산은 손잡이가 원점 · +Y가 앞인 무기 기준이라, 그립 변환으로 그런 무기처럼 보이게 한다
	const FTransform& Grip = CurrentWeapon->GetFirstPersonGrip();
	Weapon = Grip * WeaponMesh;
	WeaponSocket = Socket->GetSocketLocalTransform();
	bTwoHanded = CurrentWeapon->bTwoHandedHold;
	LeftHandGrip = CurrentWeapon->GetLeftHandGrip(*CurrentWeapon->GetFirstPersonMesh());
	LeftHandRoll = CurrentWeapon->LeftHandRollLimit;
	HandPose = CurrentWeapon->FirstPersonHands;

	// 노리쇠 뼈는 무기 애니메이션이 움직이므로 손이 그 뼈를 따라가면 손잡이를 들고 당기는 모양이 된다
	const USkeletalMeshComponent* WeaponMeshComponent = CurrentWeapon->GetFirstPersonMesh();
	BoltHandAlpha = CurrentWeapon->GetBoltHandAlpha(InAnimInstance->GetWorld()->GetTimeSeconds());
	if (BoltHandAlpha > 0.f && WeaponMeshComponent->DoesSocketExist(CurrentWeapon->BoltBone))
	{
		BoltGrip = CurrentWeapon->BoltHand * WeaponMeshComponent->GetSocketTransform(CurrentWeapon->BoltBone, RTS_Component) * WeaponMesh;
	}
	else
	{
		BoltHandAlpha = 0.f;
	}
}

bool FWDFirstPersonArmsAnimInstanceProxy::Evaluate(FPoseContext& Output)
{
	using namespace WDFirstPersonArms;

	// 무기가 없으면 팔은 시야 아래 기준 포즈로 늘어진다
	Output.ResetToRefPose();
	if (!bHasWeapon)
	{
		return true;
	}

	const FTransform SocketInverse = WeaponSocket.Inverse();
	const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
	if (HandPose.bOpenHands)
	{
		WDHandPose::CurlFingers(Output.Pose, TEXT("r"), HandPose.FingerCurl);
		if (HandPose.bMirrorLeftHand)
		{
			WDHandPose::CurlFingers(Output.Pose, TEXT("l"), HandPose.FingerCurl);
		}
		FCSPose<FCompactPose> Pose;
		Pose.InitPose(Output.Pose);

		const FTransform HandR = SocketInverse * FTransform(HandPose.RightHandRotation, HandPose.RightHandLocation);
		SolveArm(Pose, Bones, TEXT("upperarm_r"), TEXT("lowerarm_r"), TEXT("hand_r"), FTransform(HandR.GetRotation(), HandR.GetLocation() + RightHandWork),
			FVector(-ElbowOut, 0.f, -ElbowDown));
		if (HandPose.bMirrorLeftHand)
		{
			// 몸 가운데(X = 0) 평면에 대해 반전. 반전된 왼쪽 본의 축은 오른쪽 본 축을 X 둘레로 반 바퀴 돌린 것이다
			const FVector Location = HandR.GetLocation();
			const FTransform HandL(FQuat(FVector::XAxisVector, PI) * HandR.GetRotation(), FVector(-Location.X, Location.Y, Location.Z) + LeftHandWork);
			SolveArm(Pose, Bones, TEXT("upperarm_l"), TEXT("lowerarm_l"), TEXT("hand_l"), HandL, FVector(ElbowOut, 0.f, -ElbowDown));
		}
		FCSPose<FCompactPose>::ConvertComponentPosesToLocalPoses(MoveTemp(Pose), Output.Pose);
		return true;
	}

	WDHandPose::CurlFingers(Output.Pose, TEXT("r"), FingerCurl);
	if (bTwoHanded)
	{
		WDHandPose::CurlFingers(Output.Pose, TEXT("l"), FingerCurl);
	}

	FCSPose<FCompactPose> Pose;
	Pose.InitPose(Output.Pose);

	// 무기 메시는 팔처럼 +Y를 향하고 +Z가 위여서, 몸과 같은 방식으로 손 소켓이 그립에 맞는다
	FTransform RightGrip = Weapon;
	if (BoltHandAlpha > 0.f)
	{
		RightGrip.Blend(Weapon, BoltGrip, BoltHandAlpha);
	}
	SolveArm(Pose, Bones, TEXT("upperarm_r"), TEXT("lowerarm_r"), TEXT("hand_r"), SocketInverse * RightGrip, FVector(-ElbowOut, 0.f, -ElbowDown));

	if (bTwoHanded)
	{
		const FTransform HandL = WDHandPose::LeftHandOnWeapon(Weapon, SocketInverse, LeftHandGrip);
		const WDHandPose::FWristEase Ease = WDHandPose::LeftHandEase(Weapon, LeftHandGrip, LeftHandRoll, LeftElbowSwivel);
		SolveArm(Pose, Bones, TEXT("upperarm_l"), TEXT("lowerarm_l"), TEXT("hand_l"), HandL, FVector(ElbowOut, 0.f, -ElbowDown), &Ease);
	}

	FCSPose<FCompactPose>::ConvertComponentPosesToLocalPoses(MoveTemp(Pose), Output.Pose);
	return true;
}

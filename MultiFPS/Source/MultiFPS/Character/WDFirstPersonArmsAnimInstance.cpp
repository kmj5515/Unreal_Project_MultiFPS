// Copyright Epic Games, Inc. All Rights Reserved.

#include "Character/WDFirstPersonArmsAnimInstance.h"
#include "Animation/AnimNodeBase.h"
#include "BonePose.h"
#include "Character/WDBombHandWork.h"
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
	// 손잡이를 쥔 오른손도 같음: 팔꿈치가 아래로 처지면 팔뚝이 밑에서 올라와 손목이 위로 꺾인다.
	// 오른손은 손잡이를 감싸 쥐어 굴리지 않고 팔꿈치만 돌린다(도). 팔이 많이 굽어(100~125°) 효과가 크고,
	// 90°를 넘기면 거의 안 펴지면서 팔꿈치만 어깨-손 선 위로 들린다
	constexpr float RightElbowSwivel = 90.f;
	const FName WeaponSocketName(TEXT("Weapon"));
	// 해체 손이 처음 이만큼 아래 뒤(팔 컴포넌트 공간 cm)에서 DefuseRaiseTime초에 걸쳐 올라온다. 움직임 자체는 WDBombHandWork
	const FVector DefuseRaiseOffset(0.f, -10.f, -35.f);
	constexpr float DefuseRaiseTime = 0.35f;
	// 재장전 왼손이 탄창을 따라가는 보간 속도. 탄창이 숨고 나타날 때 손 자리가 바뀐다
	constexpr float ReloadHandInterpSpeed = 14.f;

	FWDFirstPersonHandPose DefuseHands()
	{
		FWDFirstPersonHandPose Hands;
		Hands.bOpenHands = true;
		Hands.bMirrorLeftHand = true;
		// 화면 아래 HUD(체력 · 능력 줄) 위로 손이 보이는 높이. 더 낮으면 손이 HUD 뒤에 가려 해체하는 모습이 안 보인다
		Hands.RightHandLocation = FVector(-11.f, 52.f, 154.f);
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

		HandBoneTransform.SetRotation(HandTransform.GetRotation());

		const FBoneTransform Transforms[] = { { UpperArm, UpperArmTransform }, { LowerArm, LowerArmTransform }, { Hand, HandBoneTransform } };
		Pose.SafeSetCSBoneTransforms(MakeArrayView(Transforms));
		// 칼 · 살펴보기처럼 손을 크게 돌려도 손목이 꼬이지 않게. 기준 자세의 손-아래팔 관계가 중립
		WDHandPose::SpreadForearmTwist(Pose, LowerArm, Hand, RestHandInLowerArm, LowerArmName);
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

	// 해체: 무기는 숨어 있고(AWDCharacter::SetBombAction) 두 손이 아래에서 올라와, 왼손은 장치를 받치고 오른손은 여러 자리를 짚는다
	if (Character && Character->GetBombAction() == EWDBombAction::Defuse)
	{
		bHasWeapon = true;
		bTwoHanded = false;
		BoltHandAlpha = 0.f;
		ReloadHandAlpha = 0.f;
		WeaponSocket = Socket->GetSocketLocalTransform();
		HandPose = WDFirstPersonArms::DefuseHands();
		const float Elapsed = Character->GetBombActionElapsed();
		// 작업 평면(앞, 오른쪽, 위) → 팔 컴포넌트 공간(+X 왼쪽, +Y 앞, +Z 위)
		const auto ToArms = [](const FVector& Work) { return FVector(-Work.Y, Work.X, Work.Z); };
		const FVector Raise = WDFirstPersonArms::DefuseRaiseOffset * (1.f - FMath::SmoothStep(0.f, WDFirstPersonArms::DefuseRaiseTime, Elapsed));
		RightHandWork = ToArms(WDBombHandWork::DefuseRightHand(Elapsed)) + Raise;
		// 받치는 손은 오른손보다 조금 늦게 올라온다
		LeftHandWork = ToArms(WDBombHandWork::DefuseLeftHand(Elapsed))
			+ WDFirstPersonArms::DefuseRaiseOffset * (1.f - FMath::SmoothStep(0.05f, WDFirstPersonArms::DefuseRaiseTime + 0.05f, Elapsed));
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

	// 재장전 애니메이션이 탄창을 빼고 넣으면 왼손이 그 탄창을 받친다
	FVector ReloadTarget;
	const float NewReloadAlpha = CurrentWeapon->GetReloadHandTarget(*WeaponMeshComponent, InAnimInstance->GetWorld()->GetTimeSeconds(), ReloadTarget);
	if (NewReloadAlpha > 0.f)
	{
		ReloadHand = ReloadHandAlpha > 0.f ? FMath::VInterpTo(ReloadHand, ReloadTarget, DeltaSeconds, WDFirstPersonArms::ReloadHandInterpSpeed) : ReloadTarget;
	}
	ReloadHandAlpha = NewReloadAlpha;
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

	WDHandPose::CurlFingers(Output.Pose, TEXT("r"), HandPose.GripFingerCurl);
	if (HandPose.GripThumbCurl > 0.f)
	{
		WDHandPose::CurlThumb(Output.Pose, TEXT("r"), HandPose.GripThumbCurl);
	}
	const bool bLeftHandOnWeapon = bTwoHanded || ReloadHandAlpha > 0.f;
	if (bLeftHandOnWeapon)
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
	WDHandPose::FWristEase RightEase;
	RightEase.MaxSwivelDegrees = RightElbowSwivel;
	SolveArm(Pose, Bones, TEXT("upperarm_r"), TEXT("lowerarm_r"), TEXT("hand_r"), SocketInverse * RightGrip, FVector(-ElbowOut, 0.f, -ElbowDown),
		&RightEase);

	if (bLeftHandOnWeapon)
	{
		// 탄창을 받칠 때도 손 방향은 덮개를 쥘 때 그대로(밑에서 감싸 쥠), 굴림은 탄창 쪽에선 뺀다
		FTransform LeftGrip = LeftHandGrip;
		LeftGrip.SetTranslation(FMath::Lerp(LeftHandGrip.GetTranslation(), ReloadHand, ReloadHandAlpha));
		FTransform HandL = WDHandPose::LeftHandOnWeapon(Weapon, SocketInverse, LeftGrip);
		if (!bTwoHanded)
		{
			// 한 손 무기는 왼손이 늘어진 기준 자세에서 탄창으로 왔다 간다
			const FCompactPoseBoneIndex HandBone = FindBone(Bones, TEXT("hand_l"));
			if (HandBone.IsValid())
			{
				const FTransform Rest = Pose.GetComponentSpaceTransform(HandBone);
				HandL.SetLocation(FMath::Lerp(Rest.GetLocation(), HandL.GetLocation(), ReloadHandAlpha));
				HandL.SetRotation(FQuat::Slerp(Rest.GetRotation(), HandL.GetRotation(), ReloadHandAlpha));
			}
		}
		const WDHandPose::FWristEase Ease = WDHandPose::LeftHandEase(Weapon, LeftGrip, LeftHandRoll * (1.f - ReloadHandAlpha), LeftElbowSwivel);
		SolveArm(Pose, Bones, TEXT("upperarm_l"), TEXT("lowerarm_l"), TEXT("hand_l"), HandL, FVector(ElbowOut, 0.f, -ElbowDown), &Ease);
	}

	FCSPose<FCompactPose>::ConvertComponentPosesToLocalPoses(MoveTemp(Pose), Output.Pose);
	return true;
}

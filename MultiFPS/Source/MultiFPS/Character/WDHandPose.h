// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "BonePose.h"

namespace WDHandPose
{
	/** 손가락을 그립에 감아 각 마디를 Degrees만큼 굽힌다. Side는 TEXT("r") 또는 TEXT("l"). */
	inline void CurlFingers(FCompactPose& Pose, const TCHAR* Side, float Degrees)
	{
		static const TCHAR* const Fingers[] = { TEXT("index"), TEXT("middle"), TEXT("ring"), TEXT("pinky") };
		const FBoneContainer& Bones = Pose.GetBoneContainer();
		// 마디는 본의 Z축을 중심으로 굽으며, 좌우 대칭인 두 손에서 방향이 같다
		const FQuat Bend(FVector::UpVector, -FMath::DegreesToRadians(Degrees));
		for (const TCHAR* Finger : Fingers)
		{
			for (int32 Joint = 1; Joint <= 3; ++Joint)
			{
				const int32 MeshIndex = Bones.GetPoseBoneIndexForBoneName(FName(FString::Printf(TEXT("%s_0%d_%s"), Finger, Joint, Side)));
				if (MeshIndex == INDEX_NONE)
				{
					continue;
				}
				FTransform& Local = Pose[Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshIndex))];
				Local.SetRotation(Local.GetRotation() * Bend);
			}
		}
	}

	/** 엄지 둘째 · 셋째 마디만 굽힌다(첫 마디는 손바닥 쪽으로 모이는 축이라 그대로). */
	inline void CurlThumb(FCompactPose& Pose, const TCHAR* Side, float Degrees)
	{
		const FBoneContainer& Bones = Pose.GetBoneContainer();
		const FQuat Bend(FVector::UpVector, -FMath::DegreesToRadians(Degrees));
		for (int32 Joint = 2; Joint <= 3; ++Joint)
		{
			const int32 MeshIndex = Bones.GetPoseBoneIndexForBoneName(FName(FString::Printf(TEXT("thumb_0%d_%s"), Joint, Side)));
			if (MeshIndex != INDEX_NONE)
			{
				FTransform& Local = Pose[Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshIndex))];
				Local.SetRotation(Local.GetRotation() * Bend);
			}
		}
	}

	/**
	 * 손가락(엄지 포함)을 기준 자세에서 CurlFingers(Degrees)한 모양 쪽으로 Alpha만큼 섞는다. 1인칭 팔이 쥐는 모양과 같다.
	 * 3인칭 클립은 다른 무기용이라 받치는 손가락이 펴져 있어, 그 위에 굽히면 총열 덮개를 감싸지 못한다.
	 */
	inline void GripFingersFromRefPose(FCompactPose& Pose, const TCHAR* Side, float Degrees, float Alpha)
	{
		if (Alpha <= 0.f)
		{
			return;
		}
		static const TCHAR* const Fingers[] = { TEXT("thumb"), TEXT("index"), TEXT("middle"), TEXT("ring"), TEXT("pinky") };
		const FBoneContainer& Bones = Pose.GetBoneContainer();
		const FQuat Bend(FVector::UpVector, -FMath::DegreesToRadians(Degrees));
		for (const TCHAR* Finger : Fingers)
		{
			// 엄지는 1인칭처럼 기준 자세 그대로(소켓 회전을 그 모양에 맞춰 둠)
			const bool bThumb = FCString::Strcmp(Finger, TEXT("thumb")) == 0;
			for (int32 Joint = 1; Joint <= 3; ++Joint)
			{
				const int32 MeshIndex = Bones.GetPoseBoneIndexForBoneName(FName(FString::Printf(TEXT("%s_0%d_%s"), Finger, Joint, Side)));
				if (MeshIndex == INDEX_NONE)
				{
					continue;
				}
				const FCompactPoseBoneIndex Index = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshIndex));
				const FQuat Target = bThumb ? Bones.GetRefPoseTransform(Index).GetRotation() : Bones.GetRefPoseTransform(Index).GetRotation() * Bend;
				FTransform& Local = Pose[Index];
				Local.SetRotation(FQuat::Slerp(Local.GetRotation(), Target, Alpha).GetNormalized());
			}
		}
	}

	/**
	 * 손을 팔뚝 축 둘레로 돌린 만큼은 팔뚝이 함께 비틀려야 한다. 손만 돌리면 손목 살이 꽈배기처럼 꼬인다.
	 * RestHandInLowerArm(비틀림 없다고 보는 손-아래팔 회전 관계, 보통 IK 전 자세)에서 벗어난 비틀림을
	 * 팔뚝 트위스트 뼈(lowerarm_twist_01/02_l|r)에 팔꿈치에서 먼 만큼 나눈다. 아래팔 뼈째 돌리면 팔꿈치 쪽 소매까지 돌아
	 * 찢어져 보인다. 남는 꺾임(스윙)만 손목에 둔다. 아래팔 · 손 뼈는 이미 새 자리 · 회전에 있어야 한다.
	 * LowerArmName은 lowerarm_l 또는 lowerarm_r.
	 */
	inline void SpreadForearmTwist(FCSPose<FCompactPose>& Pose, FCompactPoseBoneIndex LowerArm, FCompactPoseBoneIndex Hand,
		const FQuat& RestHandInLowerArm, const TCHAR* LowerArmName)
	{
		const FTransform& LowerArmTransform = Pose.GetComponentSpaceTransform(LowerArm);
		const FTransform& HandTransform = Pose.GetComponentSpaceTransform(Hand);
		const FVector ElbowJoint = LowerArmTransform.GetLocation();
		const FVector ForearmAxis = (HandTransform.GetLocation() - ElbowJoint).GetSafeNormal();
		const float ForearmLength = FVector::Dist(ElbowJoint, HandTransform.GetLocation());
		if (ForearmAxis.IsZero())
		{
			return;
		}
		FQuat Swing;
		FQuat Twist;
		(HandTransform.GetRotation() * (LowerArmTransform.GetRotation() * RestHandInLowerArm).Inverse()).ToSwingTwist(ForearmAxis, Swing, Twist);
		FVector TwistAxis;
		float TwistAngle;
		Twist.ToAxisAndAngle(TwistAxis, TwistAngle);
		// 나눠 줄 때 짧은 쪽으로 돌게(0~2π를 -π~π로)
		TwistAngle = FMath::UnwindRadians(TwistAngle);
		if (FMath::IsNearlyZero(TwistAngle))
		{
			return;
		}

		const FBoneContainer& Bones = Pose.GetPose().GetBoneContainer();
		const FString LowerArmString(LowerArmName);
		const FString Side = LowerArmString.Right(2);
		const FString TwistPrefix = LowerArmString.LeftChop(2) + TEXT("_twist_0");
		for (int32 Number = 1; Number <= 2; ++Number)
		{
			const int32 MeshIndex = Bones.GetPoseBoneIndexForBoneName(FName(*FString::Printf(TEXT("%s%d%s"), *TwistPrefix, Number, *Side)));
			if (MeshIndex == INDEX_NONE)
			{
				continue;
			}
			const FCompactPoseBoneIndex TwistBone = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshIndex));
			if (!TwistBone.IsValid())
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

	/** Axis에 수직인 평면에서 From을 To 쪽으로 돌리는 부호 있는 각(라디안). 둘 중 하나가 축과 나란하면 0 */
	inline float AngleAround(const FVector& From, const FVector& To, const FVector& Axis)
	{
		const FVector A = FVector::VectorPlaneProject(From, Axis);
		const FVector B = FVector::VectorPlaneProject(To, Axis);
		if (A.IsNearlyZero() || B.IsNearlyZero())
		{
			return 0.f;
		}
		return FMath::Atan2(FVector::DotProduct(FVector::CrossProduct(A, B), Axis), FVector::DotProduct(A, B));
	}

	/**
	 * 무기를 받치는 손의 손목 꺾임 줄이기. 손 방향은 무기 소켓이 정하고 팔꿈치는 정해진 쪽으로 굽으므로
	 * 둘이 어긋난 만큼이 모두 손목에서 꺾인다. 두 가지로 푼다:
	 * 총열 덮개처럼 원통을 쥔 손은 그 축(RollAxis, RollPivot을 지남) 둘레로 굴려도 손가락이 감긴 채라 팔뚝 쪽으로 굴리고,
	 * 팔꿈치 목표를 어깨-손 축 둘레로 손목이 펴지는 쪽으로 돌린다(너무 돌리면 팔꿈치가 들려 MaxSwivel까지).
	 */
	struct FWristEase
	{
		FVector RollPivot = FVector::ZeroVector;
		FVector RollAxis = FVector::ZeroVector;
		float MaxRollDegrees = 0.f;
		float MaxSwivelDegrees = 0.f;
	};

	/**
	 * Ease대로 Hand(컴포넌트 공간, 굴린 결과로 바뀜)와 팔꿈치 목표(반환)를 정한다. Shoulder는 윗팔 뿌리, DefaultElbow는 원래 팔꿈치 목표.
	 * 기준 자세에서 손은 아래팔의 자식이고 손목이 펴져 있다고 본다.
	 */
	inline FVector EaseWrist(const FBoneContainer& Bones, FCompactPoseBoneIndex HandBone, const FVector& Shoulder, float UpperLength,
		float ForearmLength, const FVector& DefaultElbow, const FWristEase& Ease, FTransform& Hand)
	{
		const FTransform& Rest = Bones.GetRefPoseTransform(HandBone);
		const FVector ForearmInHand = Rest.GetRotation().UnrotateVector(Rest.GetLocation().GetSafeNormal());

		// 손목이 펴지는 팔꿈치 자리 쪽으로 기본 목표를 돌린다
		const auto SwivelElbow = [&]()
		{
			const FVector Straight = Hand.GetLocation() - Hand.GetRotation().RotateVector(ForearmInHand) * ForearmLength;
			const FVector ArmAxis = (Hand.GetLocation() - Shoulder).GetSafeNormal();
			const FVector Middle = (Shoulder + Hand.GetLocation()) * 0.5f;
			const float MaxSwivel = FMath::DegreesToRadians(Ease.MaxSwivelDegrees);
			const float Wanted = AngleAround(DefaultElbow - Middle, Straight - Middle, ArmAxis);
			// 펴지는 자리가 정반대(±180°)를 넘나들면 제한값이 +Max ↔ -Max로 뒤집혀 팔꿈치가 한 프레임에 튄다
			// (노리쇠 당기는 손). 마지막 20° 동안 0으로 줄여 양쪽이 0에서 만나게 한다(넓히면 권총 왼손처럼 135°를 넘게 돌려야 하는 자세가 덜 펴짐)
			const float Fade = FMath::DegreesToRadians(20.f);
			const float Limit = FMath::Min(MaxSwivel, MaxSwivel * (UE_PI - FMath::Abs(Wanted)) / Fade);
			const float Swivel = FMath::Clamp(Wanted, -Limit, Limit);
			return Middle + FQuat(ArmAxis, Swivel).RotateVector(DefaultElbow - Middle);
		};
		FVector Elbow = SwivelElbow();
		if (Ease.MaxRollDegrees <= 0.f || Ease.RollAxis.IsNearlyZero())
		{
			return Elbow;
		}

		// 이 목표로 두 본 IK가 놓을 팔꿈치(두 뼈 길이 · 코사인 법칙)에서 팔뚝 방향을 구하고 손을 그쪽으로 굴린다
		const FVector ToHand = Hand.GetLocation() - Shoulder;
		const float Distance = FMath::Clamp(static_cast<float>(ToHand.Size()), UE_KINDA_SMALL_NUMBER, UpperLength + ForearmLength);
		const FVector ArmAxis = ToHand.GetSafeNormal();
		const FVector Bend = FVector::VectorPlaneProject(Elbow - Shoulder, ArmAxis).GetSafeNormal();
		const float CosShoulder = FMath::Clamp((FMath::Square(UpperLength) + FMath::Square(Distance) - FMath::Square(ForearmLength))
			/ (2.f * UpperLength * Distance), -1.f, 1.f);
		const FVector ElbowJoint = Shoulder + (ArmAxis * CosShoulder + Bend * FMath::Sqrt(1.f - FMath::Square(CosShoulder))) * UpperLength;
		const FVector Forearm = Hand.GetLocation() - ElbowJoint;
		const FVector Neutral = Hand.GetRotation().RotateVector(ForearmInHand);
		const FVector RollAxis = Ease.RollAxis.GetSafeNormal();
		const float MaxRoll = FMath::DegreesToRadians(Ease.MaxRollDegrees);
		const FQuat Roll(RollAxis, FMath::Clamp(AngleAround(Neutral, Forearm, RollAxis), -MaxRoll, MaxRoll));
		Hand = FTransform(Roll * Hand.GetRotation(), Ease.RollPivot + Roll.RotateVector(Hand.GetLocation() - Ease.RollPivot));
		return SwivelElbow();
	}

	/**
	 * 왼손 hand_l의 컴포넌트 공간 변환. Weapon은 무기 그립(컴포넌트 공간), LeftGrip은 그립 공간의 왼손 자리
	 * (AWDWeapon::GetLeftHandGrip). 오른손이 그 자리를 쥔 모양을 그 자리의 X축(무기 좌우) 방향으로 반전한다.
	 * 반전된 왼쪽 본의 축은 오른쪽 본 축을 X 둘레로 반 바퀴 돌린 것이다.
	 */
	inline FTransform LeftHandOnWeapon(const FTransform& Weapon, const FTransform& HandSocketInverse, const FTransform& LeftGrip)
	{
		FTransform Frame = LeftGrip * Weapon;
		Frame.SetScale3D(FVector::OneVector);
		const FTransform RightLikeHand = HandSocketInverse * Frame;
		const FVector Across = Frame.GetRotation().GetAxisX();
		const FVector Offset = RightLikeHand.GetLocation() - Frame.GetLocation();
		return FTransform(FQuat(Across, UE_PI) * RightLikeHand.GetRotation(),
			Frame.GetLocation() + Offset - 2.f * FVector::DotProduct(Offset, Across) * Across);
	}

	/** LeftHandOnWeapon의 손을 왼손 자리를 지나는 무기 앞(+Y) 축, 곧 총열 덮개 둘레로 굴리는 설정 */
	inline FWristEase LeftHandEase(const FTransform& Weapon, const FTransform& LeftGrip, float MaxRollDegrees, float MaxSwivelDegrees)
	{
		FWristEase Ease;
		Ease.RollPivot = (LeftGrip * Weapon).GetLocation();
		Ease.RollAxis = Weapon.GetRotation().GetAxisY();
		Ease.MaxRollDegrees = MaxRollDegrees;
		Ease.MaxSwivelDegrees = MaxSwivelDegrees;
		return Ease;
	}
}

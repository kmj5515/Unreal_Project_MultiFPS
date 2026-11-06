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
}

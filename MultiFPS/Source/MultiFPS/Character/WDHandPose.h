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
}

// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "BonePose.h"

namespace WDHandPose
{
	/** Closes a hand's fingers around a grip, bending each knuckle by Degrees. Side is TEXT("r") or TEXT("l"). */
	inline void CurlFingers(FCompactPose& Pose, const TCHAR* Side, float Degrees)
	{
		static const TCHAR* const Fingers[] = { TEXT("index"), TEXT("middle"), TEXT("ring"), TEXT("pinky") };
		const FBoneContainer& Bones = Pose.GetBoneContainer();
		// The knuckles bend about the bones' Z axes, the same way on both mirrored hands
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

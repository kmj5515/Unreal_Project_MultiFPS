// Copyright Epic Games, Inc. All Rights Reserved.

#include "Weapon/WDFirstPersonMotion.h"

namespace WDFirstPersonMotion
{
	/** 회전을 각도 그대로(정규화 없이) 다뤄 한 바퀴 넘게 도는 키도 보간한다. */
	FVector ToVector(const FRotator& Rotation)
	{
		return FVector(Rotation.Pitch, Rotation.Yaw, Rotation.Roll);
	}

	/** Index 키의 기울기(초당 변화). 양 끝은 멈춰 있어 동작이 부드럽게 시작하고 끝난다. */
	FVector GetTangent(const TArray<FWDMotionKey>& Keys, int32 Index, FVector (*Value)(const FWDMotionKey&))
	{
		if (Index <= 0 || Index >= Keys.Num() - 1)
		{
			return FVector::ZeroVector;
		}
		const float Span = Keys[Index + 1].Time - Keys[Index - 1].Time;
		return Span > UE_KINDA_SMALL_NUMBER ? (Value(Keys[Index + 1]) - Value(Keys[Index - 1])) / Span : FVector::ZeroVector;
	}
}

FWDMotionPose FWDFirstPersonMotion::Evaluate(float Time) const
{
	using namespace WDFirstPersonMotion;

	FWDMotionPose Pose;
	if (Keys.IsEmpty())
	{
		return Pose;
	}

	int32 Next = 0;
	while (Next < Keys.Num() && Keys[Next].Time < Time)
	{
		++Next;
	}
	if (Next == 0 || Next == Keys.Num())
	{
		const FWDMotionKey& Key = Keys[FMath::Min(Next, Keys.Num() - 1)];
		return { Key.Offset, Key.Rotation, Key.HandRotation };
	}

	// 키 사이는 캣멀롬 곡선: 지나가는 키에서 멈추지 않아 휘두르기가 한 호로 이어진다
	const int32 Prev = Next - 1;
	const float Span = FMath::Max(Keys[Next].Time - Keys[Prev].Time, UE_KINDA_SMALL_NUMBER);
	const float Alpha = (Time - Keys[Prev].Time) / Span;
	const auto Curve = [&](FVector (*Value)(const FWDMotionKey&))
	{
		return FMath::CubicInterp(Value(Keys[Prev]), GetTangent(Keys, Prev, Value) * Span,
			Value(Keys[Next]), GetTangent(Keys, Next, Value) * Span, Alpha);
	};
	Pose.Offset = Curve([](const FWDMotionKey& Key) { return Key.Offset; });
	const FVector Rotation = Curve([](const FWDMotionKey& Key) { return ToVector(Key.Rotation); });
	const FVector HandRotation = Curve([](const FWDMotionKey& Key) { return ToVector(Key.HandRotation); });
	Pose.Rotation = FRotator(Rotation.X, Rotation.Y, Rotation.Z);
	Pose.HandRotation = FRotator(HandRotation.X, HandRotation.Y, HandRotation.Z);
	return Pose;
}

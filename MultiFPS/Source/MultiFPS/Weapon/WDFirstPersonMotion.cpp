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

void FWDFirstPersonMotion::Evaluate(float Time, FVector& OutOffset, FRotator& OutRotation) const
{
	using namespace WDFirstPersonMotion;

	OutOffset = FVector::ZeroVector;
	OutRotation = FRotator::ZeroRotator;
	if (Keys.IsEmpty())
	{
		return;
	}

	int32 Next = 0;
	while (Next < Keys.Num() && Keys[Next].Time < Time)
	{
		++Next;
	}
	if (Next == 0 || Next == Keys.Num())
	{
		const FWDMotionKey& Key = Keys[FMath::Min(Next, Keys.Num() - 1)];
		OutOffset = Key.Offset;
		OutRotation = Key.Rotation;
		return;
	}

	// 키 사이는 캣멀롬 곡선: 지나가는 키에서 멈추지 않아 휘두르기가 한 호로 이어진다
	const int32 Prev = Next - 1;
	const float Span = FMath::Max(Keys[Next].Time - Keys[Prev].Time, UE_KINDA_SMALL_NUMBER);
	const float Alpha = (Time - Keys[Prev].Time) / Span;
	const auto OffsetOf = [](const FWDMotionKey& Key) { return Key.Offset; };
	const auto RotationOf = [](const FWDMotionKey& Key) { return ToVector(Key.Rotation); };
	OutOffset = FMath::CubicInterp(Keys[Prev].Offset, GetTangent(Keys, Prev, OffsetOf) * Span,
		Keys[Next].Offset, GetTangent(Keys, Next, OffsetOf) * Span, Alpha);
	const FVector Rotation = FMath::CubicInterp(ToVector(Keys[Prev].Rotation), GetTangent(Keys, Prev, RotationOf) * Span,
		ToVector(Keys[Next].Rotation), GetTangent(Keys, Next, RotationOf) * Span, Alpha);
	OutRotation = FRotator(Rotation.X, Rotation.Y, Rotation.Z);
}

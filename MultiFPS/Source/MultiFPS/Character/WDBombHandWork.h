// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * 폭탄 해체 손 움직임. 1인칭 팔(UWDFirstPersonArmsAnimInstance)과 3인칭 몸(UWDCharacterAnimInstance)이 같은 박자를 쓴다.
 * 오프셋은 작업 평면 기준 cm: X 앞, Y 오른쪽, Z 위. 왼손은 장치를 받치고, 오른손은 장치 위 여러 자리를 옮겨 다니며 짚는다.
 * 두 손이 같은 사인파로 번갈아 누르면 기계처럼 보여서, 자리 · 머무는 시간 · 두드리는 횟수를 섞어 둔 순서를 돈다.
 */
namespace WDBombHandWork
{
	struct FSpot
	{
		float Forward;
		float Right;
		/** 이 자리로 옮겨 머무는 전체 시간(초). */
		float Duration;
		/** 머무는 동안 두드리는 횟수. 0이면 짚은 채 살짝 비튼다. */
		int32 Taps;
	};

	inline constexpr FSpot DefuseSpots[] = {
		{ 0.f, 0.f, 0.6f, 1 },
		{ 2.5f, -2.f, 0.75f, 2 },
		{ -1.5f, 1.5f, 0.55f, 1 },
		{ 1.f, 3.f, 0.85f, 0 },
		{ -2.f, -1.f, 0.65f, 2 },
		{ 3.f, 1.f, 0.7f, 1 },
	};
	inline constexpr int32 NumDefuseSpots = static_cast<int32>(UE_ARRAY_COUNT(DefuseSpots));
	// 다음 자리로 옮기는 시간(초), 옮기는 동안 손을 드는 높이 · 두드리는 깊이 · 비트는 폭(cm)
	inline constexpr float MoveTime = 0.22f;
	inline constexpr float MoveLift = 1.5f;
	inline constexpr float TapDepth = 1.8f;
	inline constexpr float TwistWiggle = 0.6f;

	inline FVector DefuseRightHand(float Elapsed)
	{
		float Total = 0.f;
		for (const FSpot& Spot : DefuseSpots)
		{
			Total += Spot.Duration;
		}
		float Local = FMath::Fmod(FMath::Max(Elapsed, 0.f), Total);
		int32 Index = 0;
		while (Local > DefuseSpots[Index].Duration && Index + 1 < NumDefuseSpots)
		{
			Local -= DefuseSpots[Index].Duration;
			++Index;
		}
		const FSpot& Spot = DefuseSpots[Index];
		const FSpot& Previous = DefuseSpots[(Index + NumDefuseSpots - 1) % NumDefuseSpots];

		const float Move = FMath::SmoothStep(0.f, MoveTime, Local);
		FVector Offset(FMath::Lerp(Previous.Forward, Spot.Forward, Move), FMath::Lerp(Previous.Right, Spot.Right, Move), 0.f);
		Offset.Z += FMath::Sin(UE_PI * Move) * MoveLift;

		const float Dwell = Local - MoveTime;
		const float DwellTime = Spot.Duration - MoveTime;
		if (Dwell > 0.f && DwellTime > 0.f)
		{
			if (Spot.Taps > 0)
			{
				// 빠르게 누르고 천천히 뗀다
				const float Phase = FMath::Fmod(Dwell, DwellTime / Spot.Taps) / (DwellTime / Spot.Taps);
				Offset.Z -= TapDepth * FMath::Square(FMath::Sin(UE_PI * FMath::Pow(Phase, 0.6f)));
			}
			else
			{
				Offset.Y += FMath::Sin(UE_TWO_PI * 2.f * Dwell) * TwistWiggle;
			}
		}
		return Offset;
	}

	/** 받치는 손: 거의 가만히, 서로 다른 느린 주기로 미세하게 흔들린다. */
	inline FVector DefuseLeftHand(float Elapsed)
	{
		return FVector(FMath::Sin(Elapsed * 2.1f) * 0.4f, FMath::Sin(Elapsed * 1.3f + 1.f) * 0.3f, (FMath::Sin(Elapsed * 1.7f + 2.f) - 1.f) * 0.25f);
	}
}

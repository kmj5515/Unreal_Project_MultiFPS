// Copyright Epic Games, Inc. All Rights Reserved.

#include "Character/WDGait.h"
#include "Animation/AnimSequence.h"

namespace WDGait
{
	namespace
	{
		const FName LeftFootMarker(TEXT("L"));
		const FName RightFootMarker(TEXT("R"));

		/** 첫 왼발 디딤 · 그 뒤 오른발 디딤 · 다음 왼발 디딤 시간. 다음 왼발은 클립 끝을 넘을 수 있다(되감아 샘플). */
		void FindCycle(const UAnimSequence& Clip, float& OutStart, float& OutMiddle, float& OutEnd)
		{
			const float Length = Clip.GetPlayLength();
			OutStart = -1.f;
			OutEnd = -1.f;
			OutMiddle = -1.f;
			for (const FAnimSyncMarker& Marker : Clip.AuthoredSyncMarkers)
			{
				if (Marker.MarkerName == LeftFootMarker && (OutStart < 0.f || Marker.Time < OutStart))
				{
					OutStart = Marker.Time;
				}
			}
			if (OutStart < 0.f)
			{
				OutStart = 0.f;
				OutMiddle = Length * 0.5f;
				OutEnd = Length;
				return;
			}
			for (const FAnimSyncMarker& Marker : Clip.AuthoredSyncMarkers)
			{
				if (Marker.Time <= OutStart)
				{
					continue;
				}
				if (Marker.MarkerName == LeftFootMarker && (OutEnd < 0.f || Marker.Time < OutEnd))
				{
					OutEnd = Marker.Time;
				}
			}
			// 왼발 마커가 하나뿐이면 클립이 한 주기
			if (OutEnd < 0.f)
			{
				OutEnd = OutStart + Length;
			}
			for (const FAnimSyncMarker& Marker : Clip.AuthoredSyncMarkers)
			{
				const float Time = Marker.Time < OutStart ? Marker.Time + Length : Marker.Time;
				if (Marker.MarkerName == RightFootMarker && Time > OutStart && Time < OutEnd && (OutMiddle < 0.f || Time < OutMiddle))
				{
					OutMiddle = Time;
				}
			}
			if (OutMiddle < 0.f)
			{
				OutMiddle = (OutStart + OutEnd) * 0.5f;
			}
		}
	}

	FCycle Measure(const UAnimSequence* Clip, float DefaultSpeed)
	{
		FCycle Cycle;
		Cycle.Speed = DefaultSpeed;
		const float Length = Clip ? Clip->GetPlayLength() : 0.f;
		if (Length <= KINDA_SMALL_NUMBER)
		{
			return Cycle;
		}

		const float Travel = Clip->ExtractRootMotionFromRange(0.0, Length, FAnimExtractContext()).GetTranslation().Size2D();
		if (Travel > 1.f)
		{
			Cycle.Speed = Travel / Length;
		}
		float Start, Middle, End;
		FindCycle(*Clip, Start, Middle, End);
		Cycle.Length = Cycle.Speed * (End - Start);
		return Cycle;
	}

	float ClipTime(const UAnimSequence& Clip, float Phase)
	{
		float Start, Middle, End;
		FindCycle(Clip, Start, Middle, End);
		// 디딤 사이는 고르게: 왼발 → 오른발이 위상 절반, 오른발 → 다음 왼발이 나머지
		const float Time = Phase < 0.5f
			? FMath::Lerp(Start, Middle, Phase * 2.f)
			: FMath::Lerp(Middle, End, (Phase - 0.5f) * 2.f);
		return FMath::Fmod(Time, Clip.GetPlayLength());
	}
}

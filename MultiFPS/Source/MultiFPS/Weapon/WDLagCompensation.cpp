// Copyright Epic Games, Inc. All Rights Reserved.

#include "Weapon/WDLagCompensation.h"
#include "Character/WDCharacter.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "TimerManager.h"

namespace WDLagCompensation
{
	static float MaxRewind = 0.3f;
	static FAutoConsoleVariableRef CVarMaxRewind(TEXT("wd.LagComp.MaxRewind"), MaxRewind,
		TEXT("Furthest back, in seconds, the server rewinds a target for a shot. Shooters with a higher ping get no more."));

	static float HitTolerance = 60.f;
	static FAutoConsoleVariableRef CVarHitTolerance(TEXT("wd.LagComp.HitTolerance"), HitTolerance,
		TEXT("How far, in cm, a claimed hit may lie outside the rewound capsule: limbs, weapon and the slack of the estimate."));

	static float TimeSlack = 0.1f;
	static FAutoConsoleVariableRef CVarTimeSlack(TEXT("wd.LagComp.TimeSlack"), TimeSlack,
		TEXT("Seconds either side of the rewind time a hit may match, for ping jitter and the client's interpolation."));

	static float SampleRate = 30.f;
	static FAutoConsoleVariableRef CVarSampleRate(TEXT("wd.LagComp.SampleRate"), SampleRate,
		TEXT("Capsule samples per second. Applies from the next level load."));
}

bool UWDLagCompensation::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld() && Super::ShouldCreateSubsystem(Outer);
}

void UWDLagCompensation::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);

	// Only the server judges hits
	if (InWorld.GetNetMode() != NM_Client)
	{
		InWorld.GetTimerManager().SetTimer(SampleTimer, this, &ThisClass::RecordSamples, 1.f / FMath::Max(WDLagCompensation::SampleRate, 1.f), true);
	}
}

void UWDLagCompensation::Deinitialize()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(SampleTimer);
	}
	Histories.Reset();

	Super::Deinitialize();
}

void UWDLagCompensation::Register(AWDCharacter* Character)
{
	if (Character && !Histories.ContainsByPredicate([Character](const FHistory& History) { return History.Character.Get() == Character; }))
	{
		FHistory& History = Histories.AddDefaulted_GetRef();
		History.Character = Character;
		History.Samples.Add(SampleCharacter(*Character, GetWorld()->GetTimeSeconds()));
	}
}

void UWDLagCompensation::Unregister(AWDCharacter* Character)
{
	Histories.RemoveAll([Character](const FHistory& History) { return !History.Character.IsValid() || History.Character.Get() == Character; });
}

float UWDLagCompensation::GetRewindTime(float PingSeconds)
{
	return FMath::Clamp(PingSeconds, 0.f, WDLagCompensation::MaxRewind);
}

void UWDLagCompensation::RecordSamples()
{
	const double Now = GetWorld()->GetTimeSeconds();
	// Kept a little past the furthest a rewind and its slack reach
	const double Oldest = Now - WDLagCompensation::MaxRewind - WDLagCompensation::TimeSlack - 0.1;

	for (int32 Index = Histories.Num() - 1; Index >= 0; --Index)
	{
		FHistory& History = Histories[Index];
		const AWDCharacter* Character = History.Character.Get();
		if (!Character)
		{
			Histories.RemoveAtSwap(Index);
			continue;
		}

		History.Samples.Add(SampleCharacter(*Character, Now));
		// One sample older than the window stays, so a rewind to its edge can interpolate
		int32 FirstKept = 0;
		while (FirstKept + 1 < History.Samples.Num() && History.Samples[FirstKept + 1].Time < Oldest)
		{
			++FirstKept;
		}
		if (FirstKept > 0)
		{
			History.Samples.RemoveAt(0, FirstKept, EAllowShrinking::No);
		}
	}
}

bool UWDLagCompensation::IsPointOnTarget(const AWDCharacter* Target, const FVector& Point, float PingSeconds) const
{
	if (!Target)
	{
		return false;
	}

	const double Now = GetWorld()->GetTimeSeconds();
	const FHistory* History = Histories.FindByPredicate([Target](const FHistory& Entry) { return Entry.Character.Get() == Target; });

	// Where it is now counts too: the newest stretch of the window, between the last sample and now
	float BestDistance = DistanceToCapsule(SampleCharacter(*Target, Now), Point);
	if (History && !History->Samples.IsEmpty())
	{
		const double RewindTime = Now - GetRewindTime(PingSeconds);
		const double From = RewindTime - WDLagCompensation::TimeSlack;
		const double To = FMath::Min(RewindTime + WDLagCompensation::TimeSlack, Now);

		BestDistance = FMath::Min(BestDistance, DistanceToCapsule(Interpolate(History->Samples, From), Point));
		BestDistance = FMath::Min(BestDistance, DistanceToCapsule(Interpolate(History->Samples, To), Point));
		for (const FCapsuleSample& Sample : History->Samples)
		{
			if (Sample.Time >= From && Sample.Time <= To)
			{
				BestDistance = FMath::Min(BestDistance, DistanceToCapsule(Sample, Point));
			}
		}
	}
	return BestDistance <= WDLagCompensation::HitTolerance;
}

UWDLagCompensation::FCapsuleSample UWDLagCompensation::SampleCharacter(const AWDCharacter& Character, double Time)
{
	const UCapsuleComponent* Capsule = Character.GetCapsuleComponent();
	FCapsuleSample Sample;
	Sample.Time = Time;
	Sample.Center = Capsule->GetComponentLocation();
	Capsule->GetScaledCapsuleSize(Sample.Radius, Sample.HalfHeight);
	return Sample;
}

float UWDLagCompensation::DistanceToCapsule(const FCapsuleSample& Sample, const FVector& Point)
{
	// Capsules stay upright, so the core is a vertical segment
	const float SegmentHalf = FMath::Max(Sample.HalfHeight - Sample.Radius, 0.f);
	const FVector Bottom = Sample.Center - FVector(0.f, 0.f, SegmentHalf);
	const FVector Top = Sample.Center + FVector(0.f, 0.f, SegmentHalf);
	const float ToCore = FMath::PointDistToSegment(Point, Bottom, Top);
	return FMath::Max(ToCore - Sample.Radius, 0.f);
}

UWDLagCompensation::FCapsuleSample UWDLagCompensation::Interpolate(const TArray<FCapsuleSample>& Samples, double Time)
{
	if (Time <= Samples[0].Time)
	{
		return Samples[0];
	}
	for (int32 Index = 1; Index < Samples.Num(); ++Index)
	{
		const FCapsuleSample& Before = Samples[Index - 1];
		const FCapsuleSample& After = Samples[Index];
		if (Time <= After.Time)
		{
			const float Alpha = After.Time > Before.Time ? static_cast<float>((Time - Before.Time) / (After.Time - Before.Time)) : 1.f;
			FCapsuleSample Sample;
			Sample.Time = Time;
			Sample.Center = FMath::Lerp(Before.Center, After.Center, Alpha);
			Sample.Radius = FMath::Lerp(Before.Radius, After.Radius, Alpha);
			Sample.HalfHeight = FMath::Lerp(Before.HalfHeight, After.HalfHeight, Alpha);
			return Sample;
		}
	}
	return Samples.Last();
}

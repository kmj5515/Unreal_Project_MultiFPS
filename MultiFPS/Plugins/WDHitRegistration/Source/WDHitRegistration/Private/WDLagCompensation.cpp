#include "WDLagCompensation.h"
#include "WDHitRegistration.h"
#include "Components/CapsuleComponent.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerState.h"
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

	// 되감지 않는 대상(문, 설치물)에 대한 명중이 현재 경계에서 벗어날 수 있는 거리(cm)
	constexpr float MaxHitDistanceFromBounds = 300.f;

	const UCapsuleComponent* FindCapsule(const AActor& Actor)
	{
		const UCapsuleComponent* Root = Cast<UCapsuleComponent>(Actor.GetRootComponent());
		return Root ? Root : Actor.FindComponentByClass<UCapsuleComponent>();
	}
}

float WDLagCompensationMath::DistanceToCapsule(const FWDCapsuleSample& Sample, const FVector& Point)
{
	return FMath::Max(SignedDistanceToCapsule(Sample, Point), 0.f);
}

float WDLagCompensationMath::SignedDistanceToCapsule(const FWDCapsuleSample& Sample, const FVector& Point)
{
	// 서 있는 캡슐의 중심 코어는 수직 선분이다
	const float SegmentHalf = FMath::Max(Sample.HalfHeight - Sample.Radius, 0.f);
	const FVector Bottom = Sample.Center - FVector(0.f, 0.f, SegmentHalf);
	const FVector Top = Sample.Center + FVector(0.f, 0.f, SegmentHalf);
	return FMath::PointDistToSegment(Point, Bottom, Top) - Sample.Radius;
}

FWDCapsuleSample WDLagCompensationMath::Interpolate(TConstArrayView<FWDCapsuleSample> Samples, double Time)
{
	check(!Samples.IsEmpty());
	if (Time <= Samples[0].Time)
	{
		return Samples[0];
	}
	for (int32 Index = 1; Index < Samples.Num(); ++Index)
	{
		const FWDCapsuleSample& Before = Samples[Index - 1];
		const FWDCapsuleSample& After = Samples[Index];
		if (Time <= After.Time)
		{
			const float Alpha = After.Time > Before.Time ? static_cast<float>((Time - Before.Time) / (After.Time - Before.Time)) : 1.f;
			FWDCapsuleSample Sample;
			Sample.Time = Time;
			Sample.Center = FMath::Lerp(Before.Center, After.Center, Alpha);
			Sample.Radius = FMath::Lerp(Before.Radius, After.Radius, Alpha);
			Sample.HalfHeight = FMath::Lerp(Before.HalfHeight, After.HalfHeight, Alpha);
			return Sample;
		}
	}
	return Samples.Last();
}

bool UWDLagCompensation::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld() && Super::ShouldCreateSubsystem(Outer);
}

void UWDLagCompensation::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);

	// 서버만 명중을 판정한다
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

void UWDLagCompensation::Register(AActor* Actor)
{
	const UCapsuleComponent* Capsule = Actor ? WDLagCompensation::FindCapsule(*Actor) : nullptr;
	if (Capsule && !IsRegistered(Actor))
	{
		FHistory& History = Histories.AddDefaulted_GetRef();
		History.Actor = Actor;
		History.Capsule = Capsule;
		History.Samples.Add(SampleCapsule(*Capsule, GetWorld()->GetTimeSeconds()));
	}
}

void UWDLagCompensation::Unregister(AActor* Actor)
{
	Histories.RemoveAll([Actor](const FHistory& History) { return !History.Actor.IsValid() || History.Actor.Get() == Actor; });
}

bool UWDLagCompensation::IsRegistered(const AActor* Actor) const
{
	return Actor && Histories.ContainsByPredicate([Actor](const FHistory& History) { return History.Actor.Get() == Actor; });
}

float UWDLagCompensation::GetRewindTime(float PingSeconds)
{
	return FMath::Clamp(PingSeconds, 0.f, WDLagCompensation::MaxRewind);
}

void UWDLagCompensation::RecordSamples()
{
	const double Now = GetWorld()->GetTimeSeconds();
	// 되감기와 여유가 닿는 최대 범위보다 조금 더 보관한다
	const double Oldest = Now - WDLagCompensation::MaxRewind - WDLagCompensation::TimeSlack - 0.1;

	for (int32 Index = Histories.Num() - 1; Index >= 0; --Index)
	{
		FHistory& History = Histories[Index];
		const UCapsuleComponent* Capsule = History.Capsule.Get();
		if (!History.Actor.IsValid() || !Capsule)
		{
			Histories.RemoveAtSwap(Index);
			continue;
		}

		History.Samples.Add(SampleCapsule(*Capsule, Now));
		// 창보다 오래된 샘플 하나를 남겨 창 경계로 되감아도 보간할 수 있게 한다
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

bool UWDLagCompensation::IsPointOnTarget(const AActor* Target, const FVector& Point, float PingSeconds) const
{
	if (!Target)
	{
		return false;
	}

	float Rewound = 0.f;
	float Current = 0.f;
	if (!GetDistances(Target, Point, PingSeconds, Rewound, Current))
	{
		// 되감지 않는 대상은 서버 위치와 대략 맞으면 된다
		FVector Origin;
		FVector Extent;
		Target->GetActorBounds(true, Origin, Extent);
		return FVector::Dist(Point, Origin) <= Extent.Size() + WDLagCompensation::MaxHitDistanceFromBounds;
	}
	return Rewound <= WDLagCompensation::HitTolerance;
}

bool UWDLagCompensation::GetDistances(const AActor* Target, const FVector& Point, float PingSeconds, float& OutRewound, float& OutNow) const
{
	const FHistory* History = Histories.FindByPredicate([Target](const FHistory& Entry) { return Entry.Actor.Get() == Target; });
	const UCapsuleComponent* Capsule = History ? History->Capsule.Get() : nullptr;
	if (!Capsule)
	{
		return false;
	}

	const double Now = GetWorld()->GetTimeSeconds();
	// 현재 위치도 포함한다. 마지막 샘플부터 지금까지가 창의 가장 최근 구간이다
	OutNow = WDLagCompensationMath::SignedDistanceToCapsule(SampleCapsule(*Capsule, Now), Point);
	float BestDistance = OutNow;
	if (!History->Samples.IsEmpty())
	{
		const double RewindTime = Now - GetRewindTime(PingSeconds);
		const double From = RewindTime - WDLagCompensation::TimeSlack;
		const double To = FMath::Min(RewindTime + WDLagCompensation::TimeSlack, Now);

		BestDistance = FMath::Min(BestDistance, WDLagCompensationMath::SignedDistanceToCapsule(WDLagCompensationMath::Interpolate(History->Samples, From), Point));
		BestDistance = FMath::Min(BestDistance, WDLagCompensationMath::SignedDistanceToCapsule(WDLagCompensationMath::Interpolate(History->Samples, To), Point));
		for (const FWDCapsuleSample& Sample : History->Samples)
		{
			if (Sample.Time >= From && Sample.Time <= To)
			{
				BestDistance = FMath::Min(BestDistance, WDLagCompensationMath::SignedDistanceToCapsule(Sample, Point));
			}
		}
	}
	OutRewound = BestDistance;
	return true;
}

bool UWDLagCompensation::IsHitWhereShooterSawIt(const APawn* Shooter, const FHitResult& Hit)
{
	const AActor* Target = Hit.GetActor();
	const UWorld* World = Shooter ? Shooter->GetWorld() : nullptr;
	if (!World || !Target)
	{
		return false;
	}
	const UWDLagCompensation* LagCompensation = World->GetSubsystem<UWDLagCompensation>();
	if (!LagCompensation)
	{
		return true;
	}
	const APlayerState* ShooterState = Shooter->GetPlayerState();
	const float PingSeconds = ShooterState ? ShooterState->GetPingInMilliseconds() / 1000.f : 0.f;

	float Rewound = 0.f;
	float Current = 0.f;
	if (!LagCompensation->GetDistances(Target, Hit.ImpactPoint, PingSeconds, Rewound, Current))
	{
		return LagCompensation->IsPointOnTarget(Target, Hit.ImpactPoint, PingSeconds);
	}

	const bool bAccepted = Rewound <= WDLagCompensation::HitTolerance;
	FWDLagCompStats& Stats = LagCompensation->Stats;
	++Stats.Checked;
	Stats.Accepted += bAccepted ? 1 : 0;
	Stats.AcceptedWithoutRewind += Current <= WDLagCompensation::HitTolerance ? 1 : 0;
	Stats.PingMsSum += PingSeconds * 1000.0;
	UE_LOGF(LogWDHitReg, Verbose, "LagComp hit: ping %.0f ms, off %.1f cm rewound, %.1f cm now -> %ls",
		PingSeconds * 1000.f, Rewound, Current, bAccepted ? TEXT("accepted") : TEXT("rejected"));
	return bAccepted;
}

namespace WDLagCompensation
{
	static FAutoConsoleCommandWithWorldAndArgs CmdStats(TEXT("wd.LagComp.Stats"),
		TEXT("Server: prints how many claimed hits on rewound targets were accepted, and how many would have been without rewinding. 'reset' clears."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			UWDLagCompensation* LagCompensation = World ? World->GetSubsystem<UWDLagCompensation>() : nullptr;
			if (!LagCompensation)
			{
				return;
			}
			const FWDLagCompStats& Stats = LagCompensation->GetStats();
			const double Count = FMath::Max(Stats.Checked, 1);
			UE_LOGF(LogWDHitReg, Display, "LagComp stats: %d checked, %d accepted (%.1f%%), %d without rewind (%.1f%%), mean ping %.0f ms",
				Stats.Checked, Stats.Accepted, 100.0 * Stats.Accepted / Count, Stats.AcceptedWithoutRewind, 100.0 * Stats.AcceptedWithoutRewind / Count,
				Stats.PingMsSum / Count);
			if (!Args.IsEmpty() && Args[0] == TEXT("reset"))
			{
				LagCompensation->ResetStats();
			}
		}));
}

FWDCapsuleSample UWDLagCompensation::SampleCapsule(const UCapsuleComponent& Capsule, double Time)
{
	FWDCapsuleSample Sample;
	Sample.Time = Time;
	Sample.Center = Capsule.GetComponentLocation();
	Capsule.GetScaledCapsuleSize(Sample.Radius, Sample.HalfHeight);
	return Sample;
}

// Copyright Epic Games, Inc. All Rights Reserved.

#include "Weapon/WDShotEffects.h"
#include "Character/WDCharacter.h"
#include "Engine/World.h"
#include "MultiFPS.h"
#include "Weapon/WDTracer.h"
#include "Weapon/WDWeapon.h"

bool UWDShotEffects::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld() && Super::ShouldCreateSubsystem(Outer);
}

void UWDShotEffects::Deinitialize()
{
	for (FTracerFlight& Flight : Tracers)
	{
		if (AWDTracer* Tracer = Flight.Tracer.Get())
		{
			Tracer->Destroy();
		}
	}
	Tracers.Reset();

	Super::Deinitialize();
}

ETickableTickType UWDShotEffects::GetTickableTickType() const
{
	// SpawnTracer switches it on
	return ETickableTickType::Never;
}

TStatId UWDShotEffects::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UWDShotEffects, STATGROUP_Tickables);
}

void UWDShotEffects::SetTicking(bool bTicking)
{
	SetTickableTickType(bTicking ? ETickableTickType::Always : ETickableTickType::Never);
}

void UWDShotEffects::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// Each tracer covers the time since its last step, none in the frame it was spawned
	const double Now = GetWorld()->GetTimeSeconds();
	for (int32 Index = Tracers.Num() - 1; Index >= 0; --Index)
	{
		FTracerFlight& Flight = Tracers[Index];
		const float Step = static_cast<float>(Now - Flight.Time);
		if (Step <= 0.f)
		{
			continue;
		}
		Flight.Time = Now;
		if (!StepTracer(Flight, Step))
		{
			Tracers.RemoveAtSwap(Index);
		}
	}

	if (Tracers.IsEmpty())
	{
		SetTicking(false);
	}
}

void UWDShotEffects::PlayShot(AWDCharacter* Shooter, AWDWeapon* Weapon, const FWDShot& Shot)
{
	UWorld* World = GetWorld();
	if (!Weapon || World->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	FCollisionQueryParams Params(SCENE_QUERY_STAT(WDShotEffectTrace), true, Shooter);
	Params.bReturnPhysicalMaterial = true;
	for (const FVector_NetQuantizeNormal& Direction : Shot.Directions)
	{
		const FVector Start = Shot.Origin;
		const FVector End = Start + FVector(Direction) * Weapon->MaxRange;
		FHitResult Hit;
		const bool bHit = Weapon->TraceRadius > 0.f
			? World->SweepSingleByChannel(Hit, Start, End, FQuat::Identity, WD_TRACE_CHANNEL_WEAPON, FCollisionShape::MakeSphere(Weapon->TraceRadius), Params)
			: World->LineTraceSingleByChannel(Hit, Start, End, WD_TRACE_CHANNEL_WEAPON, Params);

		if (bHit)
		{
			Weapon->PlayImpactEffects(Hit);
		}
		SpawnTracer(Weapon, bHit ? Hit.ImpactPoint : End);
	}
}

void UWDShotEffects::SpawnTracer(AWDWeapon* Weapon, const FVector& End)
{
	UWorld* World = GetWorld();
	if (!Weapon || !Weapon->TracerMesh || Weapon->TracerSpeed <= 0.f || World->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	FTracerFlight Flight;
	Flight.Start = Weapon->GetMuzzleLocation();
	Flight.Length = FVector::Dist(Flight.Start, End);
	if (Flight.Length <= UE_KINDA_SMALL_NUMBER)
	{
		return;
	}
	Flight.Direction = (End - Flight.Start) / Flight.Length;
	Flight.Speed = Weapon->TracerSpeed;
	Flight.Time = World->GetTimeSeconds();

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AWDTracer* Tracer = World->SpawnActor<AWDTracer>(Flight.Start, Flight.Direction.Rotation(), SpawnParams);
	if (!Tracer)
	{
		return;
	}
	Tracer->SetMesh(Weapon->TracerMesh);
	Flight.Tracer = Tracer;

	Tracers.Add(Flight);
	SetTicking(true);
}

bool UWDShotEffects::StepTracer(FTracerFlight& Flight, float DeltaSeconds)
{
	AWDTracer* Tracer = Flight.Tracer.Get();
	if (!Tracer)
	{
		return false;
	}

	// Shown at its end for a frame before it goes
	if (Flight.Flown >= Flight.Length)
	{
		Tracer->Destroy();
		return false;
	}

	Flight.Flown = FMath::Min(Flight.Flown + Flight.Speed * DeltaSeconds, Flight.Length);
	Tracer->PlaceHead(Flight.Start + Flight.Direction * Flight.Flown, Flight.Direction, Flight.Flown);
	return true;
}

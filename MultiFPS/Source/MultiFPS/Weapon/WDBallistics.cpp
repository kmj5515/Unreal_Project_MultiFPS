// Copyright Epic Games, Inc. All Rights Reserved.

#include "Weapon/WDBallistics.h"
#include "Camera/CameraComponent.h"
#include "Character/WDCharacter.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Player/WDPlayerState.h"
#include "Vehicle/WDVehicleSeatComponent.h"
#include "MultiFPS.h"
#include "Weapon/WDLagCompensation.h"
#include "Weapon/WDTracer.h"
#include "Weapon/WDWeapon.h"
#include "Weapon/WDWeaponHits.h"

namespace WDBallistics
{
	static float PathTolerance = 50.f;
	static FAutoConsoleVariableRef CVarPathTolerance(TEXT("wd.Ballistics.PathTolerance"), PathTolerance,
		TEXT("How far, in cm, a reported hit may lie off the arc the server works out for its bullet."));

	static float OriginTolerance = 150.f;
	static FAutoConsoleVariableRef CVarOriginTolerance(TEXT("wd.Ballistics.OriginTolerance"), OriginTolerance,
		TEXT("How far, in cm, a shot may start from the shooter's eye on the server, on top of how far the shooter moves in one rewind."));

	static float TimeSlack = 0.1f;
	static FAutoConsoleVariableRef CVarTimeSlack(TEXT("wd.Ballistics.TimeSlack"), TimeSlack,
		TEXT("Seconds a reported hit may arrive before its bullet could have flown there, for network jitter."));

	static bool bDrawDebug = false;
	static FAutoConsoleVariableRef CVarDrawDebug(TEXT("wd.Ballistics.DrawDebug"), bDrawDebug, TEXT("Draws bullet paths and hits."));

	// A shot's record is dropped once none of its bullets can still be flying
	constexpr double RecordLifetime = 3.0;
	constexpr float RangeTolerance = 100.f;
	// The server checks the arc for walls in pieces of this many seconds of flight
	constexpr float ArcCheckStep = 0.05f;
	constexpr int32 MaxArcCheckSteps = 32;
}

bool FWDGameplayAbilityTargetData_Shot::NetSerialize(FArchive& Ar, UPackageMap* Map, bool& bOutSuccess)
{
	bool bSuccess = true;
	bool bPartSuccess = true;
	Shot.Origin.NetSerialize(Ar, Map, bPartSuccess);
	bSuccess &= bPartSuccess;

	uint8 NumDirections = static_cast<uint8>(FMath::Min(Shot.Directions.Num(), FWDShot::MaxBullets));
	Ar << NumDirections;
	if (Ar.IsLoading())
	{
		Shot.Directions.SetNum(FMath::Min<int32>(NumDirections, FWDShot::MaxBullets));
	}
	for (FVector_NetQuantizeNormal& Direction : Shot.Directions)
	{
		Direction.NetSerialize(Ar, Map, bPartSuccess);
		bSuccess &= bPartSuccess;
	}

	Ar << Shot.Id;
	bOutSuccess = bSuccess && !Ar.IsError();
	return true;
}

bool UWDBallistics::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld() && Super::ShouldCreateSubsystem(Outer);
}

void UWDBallistics::Deinitialize()
{
	for (FBullet& Bullet : Bullets)
	{
		if (AWDTracer* Tracer = Bullet.Tracer.Get())
		{
			Tracer->Destroy();
		}
	}
	Bullets.Reset();
	Records.Reset();

	Super::Deinitialize();
}

ETickableTickType UWDBallistics::GetTickableTickType() const
{
	// FireShot switches it on
	return ETickableTickType::Never;
}

TStatId UWDBallistics::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UWDBallistics, STATGROUP_Tickables);
}

void UWDBallistics::SetTicking(bool bTicking)
{
	SetTickableTickType(bTicking ? ETickableTickType::Always : ETickableTickType::Never);
}

void UWDBallistics::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// Each bullet covers the time since its last step, none in the frame it was fired
	const double Now = GetWorld()->GetTimeSeconds();
	for (int32 Index = Bullets.Num() - 1; Index >= 0; --Index)
	{
		FBullet& Bullet = Bullets[Index];
		const float Step = static_cast<float>(Now - Bullet.Time);
		if (Step <= 0.f)
		{
			continue;
		}
		Bullet.Time = Now;
		if (!StepBullet(Bullet, Step))
		{
			Bullets.RemoveAtSwap(Index);
		}
	}

	if (Bullets.IsEmpty())
	{
		SetTicking(false);
	}
}

void UWDBallistics::FireShot(AWDCharacter* Shooter, AWDWeapon* Weapon, const FWDShot& Shot, bool bJudgeHits, bool bCosmetic)
{
	UWorld* World = GetWorld();
	bCosmetic &= World->GetNetMode() != NM_DedicatedServer;
	if (!Weapon || (!bJudgeHits && !bCosmetic))
	{
		return;
	}

	// A hitscan weapon covers its whole range in one step, at once
	const bool bHitscan = Weapon->IsHitscan();
	const float Speed = bHitscan ? Weapon->MaxRange : Weapon->MuzzleVelocity;
	const UWDVehicleSeatComponent* Seats = Shooter ? Shooter->GetVehicleSeats() : nullptr;
	const FVector Muzzle = bCosmetic ? Weapon->GetMuzzleLocation() : FVector(Shot.Origin);

	const int32 NumBullets = FMath::Min(Shot.Directions.Num(), FWDShot::MaxBullets);
	for (int32 Index = 0; Index < NumBullets; ++Index)
	{
		FBullet Bullet;
		Bullet.Shooter = Shooter;
		Bullet.Weapon = Weapon;
		Bullet.IgnoredVehicle = Seats ? Seats->GetOwner() : nullptr;
		Bullet.Location = Shot.Origin;
		Bullet.Velocity = FVector(Shot.Directions[Index]) * Speed;
		Bullet.Time = World->GetTimeSeconds();
		Bullet.MaxDistance = Weapon->MaxRange;
		Bullet.TraceRadius = Weapon->TraceRadius;
		Bullet.ShotId = Shot.Id;
		Bullet.Index = static_cast<uint8>(Index);
		Bullet.bFalls = !bHitscan;
		Bullet.bJudgeHits = bJudgeHits;
		Bullet.bCosmetic = bCosmetic;

		if (bCosmetic && !bHitscan && Weapon->TracerMesh)
		{
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			if (AWDTracer* Tracer = World->SpawnActor<AWDTracer>(Muzzle, FRotator::ZeroRotator, Params))
			{
				Tracer->SetMesh(Weapon->TracerMesh);
				Bullet.Tracer = Tracer;
				Bullet.TracerOffset = Muzzle - Bullet.Location;
			}
		}

		// Bullets in flight start moving next frame, so a hit never lands before the bullet could have got there
		if (!bHitscan || StepBullet(Bullet, 1.f))
		{
			Bullets.Add(MoveTemp(Bullet));
		}
	}

	if (!Bullets.IsEmpty())
	{
		SetTicking(true);
	}
}

bool UWDBallistics::StepBullet(FBullet& Bullet, float DeltaSeconds)
{
	UWorld* World = GetWorld();
	const float GravityZ = Bullet.bFalls ? World->GetGravityZ() : 0.f;
	const FVector Start = Bullet.Location;
	const FVector NewVelocity = Bullet.Velocity + FVector(0.f, 0.f, GravityZ * DeltaSeconds);
	FVector End = Start + (Bullet.Velocity + NewVelocity) * 0.5f * DeltaSeconds;

	const float StepLength = FVector::Dist(Start, End);
	const float Remaining = Bullet.MaxDistance - Bullet.Distance;
	const bool bLastStep = StepLength >= Remaining;
	if (bLastStep && StepLength > UE_KINDA_SMALL_NUMBER)
	{
		End = Start + (End - Start) * (Remaining / StepLength);
	}

	FCollisionQueryParams Params(SCENE_QUERY_STAT(WDBulletTrace), true, Bullet.Shooter.Get());
	Params.bReturnPhysicalMaterial = true;
	// Shooting out of a vehicle never hits the vehicle itself
	if (AActor* Vehicle = Bullet.IgnoredVehicle.Get())
	{
		Params.AddIgnoredActor(Vehicle);
	}

	FHitResult Hit;
	const bool bHit = Bullet.TraceRadius > 0.f
		? World->SweepSingleByChannel(Hit, Start, End, FQuat::Identity, WD_TRACE_CHANNEL_WEAPON, FCollisionShape::MakeSphere(Bullet.TraceRadius), Params)
		: World->LineTraceSingleByChannel(Hit, Start, End, WD_TRACE_CHANNEL_WEAPON, Params);

	if (WDBallistics::bDrawDebug)
	{
		DrawDebugLine(World, Start, bHit ? Hit.ImpactPoint : End, Bullet.bJudgeHits ? FColor::Yellow : FColor::Cyan, false, 2.f);
	}

	const FVector Reached = bHit ? Hit.Location : End;
	Bullet.Distance += FVector::Dist(Start, Reached);
	Bullet.Location = Reached;
	Bullet.Velocity = NewVelocity;

	AWDTracer* Tracer = Bullet.Tracer.Get();
	if (Tracer)
	{
		// The streak leaves the muzzle and joins the bullet's path over the first stretch
		const float Converge = FMath::Clamp(1.f - Bullet.Distance / AWDTracer::ConvergeDistance, 0.f, 1.f);
		Tracer->PlaceHead(Reached + Bullet.TracerOffset * Converge, Bullet.Velocity.GetSafeNormal(), Bullet.Distance);
	}

	if (bHit)
	{
		HandleHit(Bullet, Hit);
	}

	const bool bFlying = !bHit && !bLastStep;
	if (!bFlying && Tracer)
	{
		Tracer->Destroy();
	}
	return bFlying;
}

void UWDBallistics::HandleHit(const FBullet& Bullet, const FHitResult& Hit)
{
	AWDWeapon* Weapon = Bullet.Weapon.Get();
	if (WDBallistics::bDrawDebug)
	{
		DrawDebugPoint(GetWorld(), Hit.ImpactPoint, 8.f, Hit.GetActor() && Hit.GetActor()->IsA<APawn>() ? FColor::Red : FColor::White, false, 2.f);
		UE_LOGF(LogMultiFPS, Log, "Bullet hit %ls %ls (%ls) after %.0f m", *GetNameSafe(Hit.GetActor()), *GetNameSafe(Hit.GetComponent()),
			*Hit.BoneName.ToString(), Bullet.Distance / 100.f);
	}

	if (Bullet.bCosmetic && Weapon)
	{
		Weapon->PlayImpactEffects(Hit);
	}

	AWDCharacter* Shooter = Bullet.Shooter.Get();
	if (!Bullet.bJudgeHits || !Shooter || !Weapon || !Hit.GetActor())
	{
		return;
	}

	// Bots and a listen server's own player fly their bullets on the server; clients tell it
	if (Shooter->HasAuthority())
	{
		WDWeaponHits::ApplyHit(Shooter, Weapon, Hit);
	}
	else if (AWDPlayerState* ShooterState = Shooter->GetWDPlayerState())
	{
		ShooterState->ServerReportBulletHit(Bullet.ShotId, Bullet.Index, Hit);
	}
}

bool UWDBallistics::RecordShot(AWDCharacter* Shooter, AWDWeapon* Weapon, const FWDShot& Shot)
{
	AWDPlayerState* ShooterState = Shooter ? Shooter->GetWDPlayerState() : nullptr;
	if (!ShooterState || !Weapon)
	{
		return false;
	}

	// The shooter's own machine is a little ahead of the server, more so in a fast vehicle
	const UWDVehicleSeatComponent* Seats = Shooter->GetVehicleSeats();
	const float ShooterSpeed = (Seats ? Seats->GetOwner()->GetVelocity() : Shooter->GetVelocity()).Size();
	const float Rewind = UWDLagCompensation::GetRewindTime(ShooterState->GetPingInMilliseconds() / 1000.f);
	const float Allowed = WDBallistics::OriginTolerance + ShooterSpeed * Rewind;
	const FVector Eye = Shooter->GetFirstPersonCamera()->GetComponentLocation();
	if (FVector::Dist(Eye, Shot.Origin) > Allowed)
	{
		UE_LOGF(LogMultiFPS, Warning, "Ignored a shot by %ls starting %.0f cm from its eye", *ShooterState->GetPlayerName(), FVector::Dist(Eye, Shot.Origin));
		return false;
	}

	PruneRecords();

	FShotRecord& Record = Records.AddDefaulted_GetRef();
	Record.ShooterState = ShooterState;
	Record.Shooter = Shooter;
	Record.Weapon = Weapon;
	Record.Shot = Shot;
	Record.Shot.Directions.SetNum(FMath::Min(Shot.Directions.Num(), FWDShot::MaxBullets));
	Record.Time = GetWorld()->GetTimeSeconds();
	return true;
}

void UWDBallistics::ReportHit(AWDPlayerState* ShooterState, uint32 ShotId, uint8 Bullet, const FHitResult& Hit)
{
	const int32 RecordIndex = Records.IndexOfByPredicate([ShooterState, ShotId](const FShotRecord& Record)
	{
		return Record.ShooterState.Get() == ShooterState && Record.Shot.Id == ShotId;
	});
	if (RecordIndex == INDEX_NONE)
	{
		UE_LOGF(LogMultiFPS, Verbose, "Ignored a hit by %ls for unknown shot %u", *GetNameSafe(ShooterState), ShotId);
		return;
	}

	FShotRecord& Record = Records[RecordIndex];
	if (Bullet >= Record.Shot.Directions.Num())
	{
		return;
	}
	const uint32 BulletBit = 1u << Bullet;
	if (Record.ReportedBullets & BulletBit)
	{
		return;
	}
	Record.ReportedBullets |= BulletBit;

	AWDCharacter* Shooter = Record.Shooter.Get();
	AWDWeapon* Weapon = Record.Weapon.Get();
	if (Shooter && Weapon && Hit.GetActor() && IsHitOnPath(Record, Bullet, Hit) && WDWeaponHits::IsTargetWhereShooterSawIt(Shooter, Hit))
	{
		UE_LOGF(LogMultiFPS, Verbose, "Accepted a hit by %ls on %ls %.0f m away", *ShooterState->GetPlayerName(), *Hit.GetActor()->GetName(),
			FVector::Dist(Record.Shot.Origin, Hit.ImpactPoint) / 100.f);
		WDWeaponHits::ApplyHit(Shooter, Weapon, Hit);
	}

	// Every bullet accounted for
	const int32 NumBullets = Record.Shot.Directions.Num();
	const uint32 AllBullets = NumBullets >= 32 ? MAX_uint32 : (1u << NumBullets) - 1u;
	if (Record.ReportedBullets == AllBullets)
	{
		Records.RemoveAtSwap(RecordIndex);
	}
}

bool UWDBallistics::IsHitOnPath(const FShotRecord& Record, uint8 Bullet, const FHitResult& Hit) const
{
	const AWDWeapon* Weapon = Record.Weapon.Get();
	const UWorld* World = GetWorld();
	const FVector Origin = Record.Shot.Origin;
	const FVector Direction = Record.Shot.Directions[Bullet];
	const FVector Point = Hit.ImpactPoint;

	if (FVector::Dist(Origin, Point) > Weapon->MaxRange + WDBallistics::RangeTolerance)
	{
		return false;
	}

	// The flight time to Point: distance along the shot, less the part of the fall that lies along it
	const bool bHitscan = Weapon->IsHitscan();
	const float GravityZ = bHitscan ? 0.f : World->GetGravityZ();
	const float Speed = bHitscan ? Weapon->MaxRange : Weapon->MuzzleVelocity;
	const FVector Velocity = Direction * Speed;
	float Time = FMath::Max(FVector::DotProduct(Point - Origin, Direction), 0.f) / Speed;
	for (int32 Refine = 0; Refine < 2; ++Refine)
	{
		const FVector Fall(0.f, 0.f, 0.5f * GravityZ * Time * Time);
		Time = FMath::Max(FVector::DotProduct(Point - Origin - Fall, Direction), 0.f) / Speed;
	}

	const FVector Expected = GetPositionAt(Origin, Velocity, GravityZ, Time);
	if (FVector::Dist(Expected, Point) > WDBallistics::PathTolerance + Weapon->TraceRadius)
	{
		UE_LOGF(LogMultiFPS, Verbose, "Ignored a hit %.0f cm off its bullet's path", FVector::Dist(Expected, Point));
		return false;
	}

	// The bullet needs the time to fly there
	if (!bHitscan && World->GetTimeSeconds() - Record.Time + WDBallistics::TimeSlack < Time)
	{
		UE_LOGF(LogMultiFPS, Verbose, "Ignored a hit on %ls %.0f m away reported %.2f s after its shot; the bullet needs %.2f s",
			*GetNameSafe(Hit.GetActor()), FVector::Dist(Origin, Point) / 100.f, World->GetTimeSeconds() - Record.Time, Time);
		return false;
	}

	// And nothing static on the way
	FCollisionQueryParams Params(SCENE_QUERY_STAT(WDBulletPathCheck), true, Record.Shooter.Get());
	Params.AddIgnoredActor(Hit.GetActor());
	const FCollisionObjectQueryParams WorldOnly(FCollisionObjectQueryParams::InitType::AllStaticObjects);
	const int32 Steps = FMath::Clamp(FMath::CeilToInt(Time / WDBallistics::ArcCheckStep), 1, WDBallistics::MaxArcCheckSteps);
	FVector Start = Origin;
	for (int32 Step = 1; Step <= Steps; ++Step)
	{
		const FVector End = Step == Steps ? Point : GetPositionAt(Origin, Velocity, GravityZ, Time * Step / Steps);
		if (World->LineTraceTestByObjectType(Start, End, WorldOnly, Params))
		{
			return false;
		}
		Start = End;
	}
	return true;
}

void UWDBallistics::PruneRecords()
{
	const double Oldest = GetWorld()->GetTimeSeconds() - WDBallistics::RecordLifetime;
	Records.RemoveAllSwap([Oldest](const FShotRecord& Record) { return Record.Time < Oldest || !Record.ShooterState.IsValid(); });
}

FVector UWDBallistics::GetPositionAt(const FVector& Origin, const FVector& Velocity, float GravityZ, float Time)
{
	return Origin + Velocity * Time + FVector(0.f, 0.f, 0.5f * GravityZ * Time * Time);
}

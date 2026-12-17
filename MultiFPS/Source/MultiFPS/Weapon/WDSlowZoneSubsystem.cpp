// Copyright Epic Games, Inc. All Rights Reserved.

#include "Weapon/WDSlowZoneSubsystem.h"
#include "Weapon/WDSlowZone.h"
#include "Character/WDCharacter.h"
#include "Components/CapsuleComponent.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"

namespace WDSlowZoneSteps
{
	// 지역은 몇 초만 있고 병사는 열 명 남짓이라 이 빈도로 훑어도 가볍다
	constexpr float CheckInterval = 0.2f;
	/** 한 병사가 이보다 자주 긁히지 않는다(초). */
	constexpr double RepeatInterval = 0.7;
	/** 이보다 느리면(cm/s, 수평) 서 있는 것으로 본다. */
	constexpr float MinSpeed = 50.f;
}

void UWDSlowZoneSubsystem::Register(AWDSlowZone* Zone)
{
	Zones.AddUnique(Zone);
	UWorld* World = GetWorld();
	if (World && World->GetNetMode() != NM_DedicatedServer && !World->GetTimerManager().IsTimerActive(StepTimer))
	{
		World->GetTimerManager().SetTimer(StepTimer, this, &ThisClass::CheckSteps, WDSlowZoneSteps::CheckInterval, true);
	}
}

void UWDSlowZoneSubsystem::Unregister(AWDSlowZone* Zone)
{
	Zones.Remove(Zone);
}

const AWDSlowZone* UWDSlowZoneSubsystem::FindStrongest(const FVector& Location, FGenericTeamId Team) const
{
	const AWDSlowZone* Strongest = nullptr;
	for (const TWeakObjectPtr<AWDSlowZone>& Zone : Zones)
	{
		if (Zone.IsValid() && Zone->Affects(Location, Team) && (!Strongest || Zone->MoveSpeedScale < Strongest->MoveSpeedScale))
		{
			Strongest = Zone.Get();
		}
	}
	return Strongest;
}

void UWDSlowZoneSubsystem::CheckSteps()
{
	UWorld* World = GetWorld();
	Zones.RemoveAll([](const TWeakObjectPtr<AWDSlowZone>& Zone) { return !Zone.IsValid(); });
	if (!World || Zones.IsEmpty())
	{
		if (World)
		{
			World->GetTimerManager().ClearTimer(StepTimer);
		}
		LastStepTimes.Reset();
		return;
	}
	const double Now = World->GetTimeSeconds();
	for (TActorIterator<AWDCharacter> It(World); It; ++It)
	{
		const AWDCharacter* Soldier = *It;
		if (Soldier->IsDead() || Soldier->GetVelocity().Size2D() < WDSlowZoneSteps::MinSpeed)
		{
			continue;
		}
		const AWDSlowZone* Zone = FindStrongest(Soldier->GetActorLocation(), FGenericTeamId::GetTeamIdentifier(Soldier));
		if (!Zone || !Zone->StepSound)
		{
			continue;
		}
		double& Last = LastStepTimes.FindOrAdd(Soldier, -1.0e9);
		if (Now - Last < WDSlowZoneSteps::RepeatInterval)
		{
			continue;
		}
		Last = Now;
		const FVector Feet = Soldier->GetActorLocation() - FVector(0.f, 0.f, Soldier->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
		UGameplayStatics::PlaySoundAtLocation(World, Zone->StepSound, Feet);
	}
}

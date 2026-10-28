// Copyright Epic Games, Inc. All Rights Reserved.

#include "Weapon/WDSmokeProjectile.h"
#include "Components/SphereComponent.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"
#include "NiagaraComponent.h"
#include "Particles/ParticleSystemComponent.h"
#include "TimerManager.h"
#include "Weapon/WDSmokeSubsystem.h"

namespace WDSmoke
{
	// A late arrival does not hear the pop of a cloud that has been going this long
	constexpr double MaxAgeForPop = 1.0;
	// Removed this long after the cloud ends, for the last particles to die out
	constexpr float LingerAfterCloud = 5.f;
}

AWDSmokeProjectile::AWDSmokeProjectile()
{
	FuseTime = 1.5f;

	SmokeEmitter = CreateDefaultSubobject<UNiagaraComponent>(TEXT("SmokeEmitter"));
	SmokeEmitter->SetupAttachment(Collision);
	SmokeEmitter->SetUsingAbsoluteRotation(true);
	SmokeEmitter->bAutoActivate = false;
}

void AWDSmokeProjectile::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AWDSmokeProjectile, SmokeStartTime);
}

void AWDSmokeProjectile::Detonate()
{
	const AGameStateBase* GameState = GetWorld()->GetGameState();
	SmokeStartTime = GameState ? GameState->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
	StartSmoke();
	SetLifeSpan(CloudDuration + WDSmoke::LingerAfterCloud);
}

void AWDSmokeProjectile::OnRep_SmokeStartTime()
{
	StartSmoke();
}

void AWDSmokeProjectile::StartSmoke()
{
	const double Age = GetCloudAge();
	if (Age < 0.0 || Age >= CloudDuration)
	{
		return;
	}

	if (UWDSmokeSubsystem* Smoke = GetWorld()->GetSubsystem<UWDSmokeSubsystem>())
	{
		Smoke->Register(this);
	}

	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	Trail->Deactivate();
	if (Age < WDSmoke::MaxAgeForPop)
	{
		UGameplayStatics::SpawnEmitterAtLocation(this, DetonationEffect, GetActorLocation());
		UGameplayStatics::PlaySoundAtLocation(this, DetonationSound, GetActorLocation());
	}
	const double EmitTime = CloudDuration - CloudFadeTime;
	if (Age < EmitTime)
	{
		SmokeEmitter->Activate(true);
		GetWorldTimerManager().SetTimer(StopEmittingTimer, this, &ThisClass::StopEmitting, static_cast<float>(EmitTime - Age));
	}
}

void AWDSmokeProjectile::StopEmitting()
{
	SmokeEmitter->Deactivate();
}

void AWDSmokeProjectile::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWDSmokeSubsystem* Smoke = GetWorld()->GetSubsystem<UWDSmokeSubsystem>())
	{
		Smoke->Unregister(this);
	}

	Super::EndPlay(EndPlayReason);
}

double AWDSmokeProjectile::GetCloudAge() const
{
	if (SmokeStartTime < 0.0)
	{
		return -1.0;
	}
	// A client's estimate of the server clock can trail the start a little
	const AGameStateBase* GameState = GetWorld()->GetGameState();
	return FMath::Max((GameState ? GameState->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds()) - SmokeStartTime, 0.0);
}

float AWDSmokeProjectile::GetCloudRadius() const
{
	const double Age = GetCloudAge();
	if (Age < 0.0 || Age >= CloudDuration)
	{
		return 0.f;
	}
	const float Grown = CloudGrowTime > 0.f ? FMath::Min(static_cast<float>(Age) / CloudGrowTime, 1.f) : 1.f;
	const float Left = CloudFadeTime > 0.f ? FMath::Min(static_cast<float>(CloudDuration - Age) / CloudFadeTime, 1.f) : 1.f;
	return CloudRadius * FMath::Min(Grown, Left);
}

FVector AWDSmokeProjectile::GetCloudCentre() const
{
	return GetActorLocation() + FVector(0.f, 0.f, CloudHeight);
}

// Copyright Epic Games, Inc. All Rights Reserved.

#include "Weapon/WDSmokeProjectile.h"
#include "Components/SphereComponent.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerState.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"
#include "NiagaraComponent.h"
#include "Particles/ParticleSystemComponent.h"
#include "TimerManager.h"
#include "Weapon/WDSmokeSubsystem.h"

namespace WDSmoke
{
	// 이 정도 지속된 구름의 터지는 소리는 늦게 온 사람에게 들리지 않는다
	constexpr double MaxAgeForPop = 1.0;
	// 구름이 끝난 뒤 남은 파티클이 사라지도록 이만큼 뒤에 제거한다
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
	DOREPLIFETIME(AWDSmokeProjectile, SourcePlayer);
	DOREPLIFETIME_CONDITION(AWDSmokeProjectile, bPlaced, COND_InitialOnly);
}

void AWDSmokeProjectile::BeginPlay()
{
	Super::BeginPlay();

	// 사용자가 죽거나 되살아나도 같은 플레이어의 연막으로 남는다
	if (HasAuthority() && GetInstigator())
	{
		SourcePlayer = GetInstigator()->GetPlayerState();
	}
}

void AWDSmokeProjectile::PlaceCloud()
{
	if (ProjectileMovement)
	{
		ProjectileMovement->StopMovementImmediately();
	}
	bPlaced = true;
	Detonate();
}

void AWDSmokeProjectile::Detonate()
{
	// PlaceCloud로 이미 폈으면 퓨즈가 다시 터뜨리지 않는다
	if (SmokeStartTime >= 0.0)
	{
		return;
	}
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
		if (bPlaced && PlacedSound && Age < PlacedSoundLead)
		{
			// 떨어지는 소리가 땅에 닿는 순간 터지는 소리
			UGameplayStatics::PlaySoundAtLocation(this, PlacedSound, GetActorLocation());
			GetWorldTimerManager().SetTimer(PopSoundTimer, FTimerDelegate::CreateWeakLambda(this, [this]()
			{
				UGameplayStatics::PlaySoundAtLocation(this, DetonationSound, GetActorLocation());
			}), static_cast<float>(PlacedSoundLead - Age), false);
		}
		else
		{
			UGameplayStatics::PlaySoundAtLocation(this, DetonationSound, GetActorLocation());
		}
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
	if (DissipateSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, DissipateSound, GetActorLocation());
	}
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
	// 클라이언트의 서버 시계 추정값은 시작보다 조금 뒤처질 수 있다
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

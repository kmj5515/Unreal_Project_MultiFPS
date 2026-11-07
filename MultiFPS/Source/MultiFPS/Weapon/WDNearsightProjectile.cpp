// Copyright Epic Games, Inc. All Rights Reserved.

#include "Weapon/WDNearsightProjectile.h"
#include "Character/WDCharacter.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GenericTeamAgentInterface.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "Perception/AISense_Hearing.h"
#include "TimerManager.h"

AWDNearsightProjectile::AWDNearsightProjectile()
{
	FuseTime = 1.2f;
	bDetonateOnImpact = true;
	// 섬광의 번쩍임은 없다(가스만)
	BurstClass = nullptr;
}

void AWDNearsightProjectile::Detonate()
{
	GasOrigin = GetActorLocation();
	GasEndTime = GetWorld()->GetTimeSeconds() + GasTime;
	ApplyGas();
	if (GasTime > 0.f)
	{
		GetWorldTimerManager().SetTimer(GasTimer, this, &ThisClass::ApplyGas, GasInterval, true);
	}

	if (NoiseRange > 0.f)
	{
		UAISense_Hearing::ReportNoiseEvent(GetWorld(), GasOrigin, 1.f, GetInstigator() ? static_cast<AActor*>(GetInstigator()) : this, NoiseRange);
	}
	MulticastDetonated(GasOrigin);
	Retire();
	// 가스가 끝날 때까지 남아 타이머를 돌린다(숨김 · 충돌 없음)
	SetLifeSpan(GasTime + 1.f);
}

void AWDNearsightProjectile::ApplyGas()
{
	if (GetWorld()->GetTimeSeconds() > GasEndTime && GasTime > 0.f)
	{
		GetWorldTimerManager().ClearTimer(GasTimer);
		return;
	}
	const IGenericTeamAgentInterface* Thrower = Cast<IGenericTeamAgentInterface>(GetInstigator());
	const FGenericTeamId ThrowerTeam = Thrower ? Thrower->GetGenericTeamId() : FGenericTeamId::NoTeam;
	FCollisionQueryParams CoverParams(SCENE_QUERY_STAT(WDNearsightCover), false, this);
	const FCollisionObjectQueryParams WorldOnly(FCollisionObjectQueryParams::InitType::AllStaticObjects);
	// 바닥에 닿아 터지므로 조금 위에서 잰다
	const FVector Centre = GasOrigin + FVector(0.f, 0.f, 50.f);

	for (TActorIterator<AWDCharacter> It(GetWorld()); It; ++It)
	{
		AWDCharacter* Character = *It;
		if (Character->IsDead() || (ThrowerTeam != FGenericTeamId::NoTeam && Character->GetGenericTeamId() == ThrowerTeam))
		{
			continue;
		}
		// 머리나 몸통 어느 쪽이든 가스에 닿으면 걸린다
		const FVector Eye = Character->GetPawnViewLocation();
		const FVector Body = Character->GetActorLocation();
		const bool bInside = FVector::Dist(Eye, Centre) <= NearsightRadius || FVector::Dist(Body, Centre) <= NearsightRadius;
		if (bInside && !GetWorld()->LineTraceTestByObjectType(Centre, Body, WorldOnly, CoverParams))
		{
			Character->Nearsight(NearsightTime);
		}
	}
}

void AWDNearsightProjectile::PlayDetonationEffects(const FVector& Origin)
{
	Super::PlayDetonationEffects(Origin);

	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	if (GasEffect)
	{
		GasComponent = UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, GasEffect, Origin, FRotator::ZeroRotator, FVector(GasEffectScale));
	}
	if (GasSound)
	{
		GasAudio = UGameplayStatics::SpawnSoundAtLocation(this, GasSound, Origin);
	}
	if (GasTime > 0.f && (GasComponent.IsValid() || GasAudio.IsValid()))
	{
		GetWorldTimerManager().SetTimer(GasEffectTimer, FTimerDelegate::CreateWeakLambda(this, [this]()
		{
			if (UNiagaraComponent* Component = GasComponent.Get())
			{
				Component->Deactivate();
			}
			if (UAudioComponent* Audio = GasAudio.Get())
			{
				Audio->FadeOut(1.f, 0.f);
			}
		}), GasTime, false);
	}
}

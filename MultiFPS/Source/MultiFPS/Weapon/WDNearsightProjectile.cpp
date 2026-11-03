// Copyright Epic Games, Inc. All Rights Reserved.

#include "Weapon/WDNearsightProjectile.h"
#include "Character/WDCharacter.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GenericTeamAgentInterface.h"
#include "Perception/AISense_Hearing.h"

AWDNearsightProjectile::AWDNearsightProjectile()
{
	FuseTime = 1.2f;
	bDetonateOnImpact = true;
}

void AWDNearsightProjectile::Detonate()
{
	const FVector Origin = GetActorLocation();
	const IGenericTeamAgentInterface* Thrower = Cast<IGenericTeamAgentInterface>(GetInstigator());
	const FGenericTeamId ThrowerTeam = Thrower ? Thrower->GetGenericTeamId() : FGenericTeamId::NoTeam;
	FCollisionQueryParams CoverParams(SCENE_QUERY_STAT(WDNearsightCover), false, this);
	const FCollisionObjectQueryParams WorldOnly(FCollisionObjectQueryParams::InitType::AllStaticObjects);

	for (TActorIterator<AWDCharacter> It(GetWorld()); It; ++It)
	{
		AWDCharacter* Character = *It;
		if (Character->IsDead() || (ThrowerTeam != FGenericTeamId::NoTeam && Character->GetGenericTeamId() == ThrowerTeam))
		{
			continue;
		}
		const FVector Eye = Character->GetPawnViewLocation();
		if (FVector::Dist(Eye, Origin) <= NearsightRadius && !GetWorld()->LineTraceTestByObjectType(Origin, Eye, WorldOnly, CoverParams))
		{
			Character->Nearsight(NearsightTime);
		}
	}

	if (NoiseRange > 0.f)
	{
		UAISense_Hearing::ReportNoiseEvent(GetWorld(), Origin, 1.f, GetInstigator() ? static_cast<AActor*>(GetInstigator()) : this, NoiseRange);
	}
	MulticastDetonated(Origin);
	Retire();
}

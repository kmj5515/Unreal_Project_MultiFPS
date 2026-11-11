// Copyright Epic Games, Inc. All Rights Reserved.

#include "AI/WDNavBlocker.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "NavAreas/NavArea_Null.h"
#include "NavModifierComponent.h"
#include "MultiFPS.h"

AWDNavBlocker::AWDNavBlocker()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	Modifier = CreateDefaultSubobject<UNavModifierComponent>(TEXT("Modifier"));
	Modifier->SetAreaClass(UNavArea_Null::StaticClass());
}

void AWDNavBlocker::Place(UWorld& World, const FVector& Location, float Radius, float LifeSeconds)
{
	for (TActorIterator<AWDNavBlocker> It(&World); It; ++It)
	{
		if (FVector::Dist2D(It->GetActorLocation(), Location) <= Radius * 2.f)
		{
			It->SetLifeSpan(LifeSeconds);
			return;
		}
	}
	// 바닥에서 사람 키만큼 덮는다. 충돌 부품이 없어 FailsafeExtent가 곧 범위다(액터 위치가 가운데)
	const FTransform Where(Location + FVector(0.f, 0.f, 10.f));
	AWDNavBlocker* Blocker = World.SpawnActorDeferred<AWDNavBlocker>(StaticClass(), Where, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Blocker)
	{
		return;
	}
	Blocker->Modifier->FailsafeExtent = FVector(Radius, Radius, 100.f);
	Blocker->FinishSpawning(Where);
	Blocker->SetLifeSpan(LifeSeconds);
	UE_LOGF(LogMultiFPS, Log, "Navigation says %ls is open but a bot got stuck there; blocking it for %.0f s (fix the map there)",
		*Location.ToCompactString(), LifeSeconds);
}

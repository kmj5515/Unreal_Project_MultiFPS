// Copyright Epic Games, Inc. All Rights Reserved.

#include "Weapon/WDSlowZone.h"
#include "Components/DecalComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "Net/UnrealNetwork.h"
#include "NiagaraComponent.h"
#include "Weapon/WDSlowZoneSubsystem.h"

namespace WDSlowZone
{
	// 끝난 뒤 제거가 복제되기 전 클라이언트가 먼저 끝을 판단하도록 조금 더 둔다
	constexpr float LingerAfterEnd = 1.f;
}

AWDSlowZone::AWDSlowZone()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	SetCanBeDamaged(false);

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	Decal = CreateDefaultSubobject<UDecalComponent>(TEXT("Decal"));
	Decal->SetupAttachment(RootComponent);
	// 데칼은 X축으로 투영한다: 아래를 향하게
	Decal->SetRelativeRotation(FRotator(-90.f, 0.f, 0.f));

	Effect = CreateDefaultSubobject<UNiagaraComponent>(TEXT("Effect"));
	Effect->SetupAttachment(RootComponent);
}

void AWDSlowZone::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME_CONDITION(AWDSlowZone, SourceTeam, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(AWDSlowZone, EndTime, COND_InitialOnly);
}

void AWDSlowZone::PostInitializeComponents()
{
	Super::PostInitializeComponents();

	// 투영 깊이는 위아래 모두 덮도록
	Decal->DecalSize = FVector(Height + MaxStepDown, Radius, Radius);
}

void AWDSlowZone::BeginPlay()
{
	Super::BeginPlay();

	if (HasAuthority())
	{
		EndTime = GetServerTime() + Duration;
		SetLifeSpan(Duration + WDSlowZone::LingerAfterEnd);
		ScheduleFadeOut();
	}

	if (UWDSlowZoneSubsystem* Zones = GetWorld()->GetSubsystem<UWDSlowZoneSubsystem>())
	{
		Zones->Register(this);
	}
}

void AWDSlowZone::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWDSlowZoneSubsystem* Zones = GetWorld()->GetSubsystem<UWDSlowZoneSubsystem>())
	{
		Zones->Unregister(this);
	}

	Super::EndPlay(EndPlayReason);
}

void AWDSlowZone::OnRep_EndTime()
{
	ScheduleFadeOut();
}

void AWDSlowZone::ScheduleFadeOut()
{
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	const float Left = static_cast<float>(EndTime - GetServerTime());
	Decal->SetFadeOut(FMath::Max(Left - FadeOutTime, 0.f), FMath::Min(FadeOutTime, FMath::Max(Left, 0.01f)), false);
}

bool AWDSlowZone::Affects(const FVector& Location, FGenericTeamId Team) const
{
	if (EndTime <= 0.0 || GetServerTime() >= EndTime)
	{
		return false;
	}
	if (!bAffectsAllies && Team == FGenericTeamId(SourceTeam) && Team != FGenericTeamId::NoTeam)
	{
		return false;
	}
	const FVector Floor = GetActorLocation();
	const double Up = Location.Z - Floor.Z;
	return Up >= -MaxStepDown && Up <= Height && FVector::DistSquared2D(Location, Floor) <= FMath::Square(Radius);
}

double AWDSlowZone::GetServerTime() const
{
	const AGameStateBase* GameState = GetWorld()->GetGameState();
	return GameState ? GameState->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
}

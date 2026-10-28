// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/WDControlZone.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Game/WDGameState.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NavigationSystem.h"
#include "Net/UnrealNetwork.h"

namespace WDControlZoneStyle
{
	const FLinearColor Neutral(0.8f, 0.8f, 0.8f);
	const FLinearColor Friendly(0.1f, 0.45f, 1.f);
	const FLinearColor Enemy(1.f, 0.15f, 0.1f);
	const FLinearColor Contested(1.f, 0.75f, 0.1f);

	// The engine cylinder is 100 across and 100 tall, centred on its pivot
	constexpr float CylinderSize = 100.f;
	constexpr float PadThickness = 4.f;
	constexpr float PoleHeight = 600.f;
	constexpr float PoleWidth = 15.f;
}

AWDControlZone::AWDControlZone()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	bAlwaysRelevant = true;
	SetNetUpdateFrequency(10.f);
#if WITH_EDITORONLY_DATA
	// The HUD, markers and map screen need every zone wherever the player is
	SetIsSpatiallyLoaded(false);
#endif

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	// The Blueprint subclass sets the meshes and their material
	const auto MakeMesh = [&](const TCHAR* Name)
	{
		UStaticMeshComponent* Mesh = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Mesh->SetupAttachment(RootComponent);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCastShadow(false);
		Mesh->SetHiddenInGame(true);
		return Mesh;
	};
	PadMesh = MakeMesh(TEXT("Pad"));
	PoleMesh = MakeMesh(TEXT("Pole"));

	// A letter; each placed zone names itself
	ZoneName = FText::AsCultureInvariant(TEXT("A"));
}

void AWDControlZone::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AWDControlZone, bActive);
	DOREPLIFETIME(AWDControlZone, TeamOccupants);
}

void AWDControlZone::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	// Sized here so the editor shows Radius as it changes
	using namespace WDControlZoneStyle;
	PadMesh->SetRelativeLocation(FVector(0.f, 0.f, PadThickness * 0.5f));
	PadMesh->SetRelativeScale3D(FVector(Radius * 2.f / CylinderSize, Radius * 2.f / CylinderSize, PadThickness / CylinderSize));
	PoleMesh->SetRelativeLocation(FVector(0.f, 0.f, PoleHeight * 0.5f));
	PoleMesh->SetRelativeScale3D(FVector(PoleWidth / CylinderSize, PoleWidth / CylinderSize, PoleHeight / CylinderSize));
}

void AWDControlZone::PostInitializeComponents()
{
	Super::PostInitializeComponents();

	if (GetNetMode() != NM_DedicatedServer)
	{
		ZoneMaterial = PadMesh->CreateDynamicMaterialInstance(0);
		PoleMesh->SetMaterial(0, ZoneMaterial);
	}
	UpdateVisuals();
}

void AWDControlZone::BeginPlay()
{
	Super::BeginPlay();

	// Colours are for a local player; a dedicated server has none
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	UWorld* World = GetWorld();
	if (AGameStateBase* GameState = World->GetGameState())
	{
		BindGameState(GameState);
	}
	else
	{
		GameStateSetHandle = World->GameStateSetEvent.AddUObject(this, &ThisClass::BindGameState);
	}
}

void AWDControlZone::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UNavigationSystemV1::UnregisterNavigationInvoker(*this);
	GetWorld()->GameStateSetEvent.Remove(GameStateSetHandle);
	if (AWDGameState* GameState = BoundGameState.Get())
	{
		GameState->OnLocalTeamChanged.RemoveAll(this);
	}

	Super::EndPlay(EndPlayReason);
}

void AWDControlZone::BindGameState(AGameStateBase* GameState)
{
	GetWorld()->GameStateSetEvent.Remove(GameStateSetHandle);

	AWDGameState* WDGameState = Cast<AWDGameState>(GameState);
	if (!WDGameState || BoundGameState.Get() == WDGameState)
	{
		return;
	}
	BoundGameState = WDGameState;
	WDGameState->OnLocalTeamChanged.AddUObject(this, &ThisClass::HandleLocalTeamChanged);
	UpdateVisuals();
}

void AWDControlZone::HandleLocalTeamChanged(AWDGameState* GameState)
{
	UpdateVisuals();
}

void AWDControlZone::SetActive(bool bNewActive)
{
	if (bActive == bNewActive)
	{
		return;
	}
	bActive = bNewActive;
	UpdateVisuals();
	UpdateNavigationInvoker();
	if (!bActive)
	{
		SetTeamOccupants(TArray<int32>());
	}
}

void AWDControlZone::UpdateNavigationInvoker()
{
	if (!HasAuthority())
	{
		return;
	}
	if (bActive)
	{
		const float GenerationRadius = Radius + NavigationMargin;
		UNavigationSystemV1::RegisterNavigationInvoker(*this, GenerationRadius, GenerationRadius * 1.25f);
	}
	else
	{
		UNavigationSystemV1::UnregisterNavigationInvoker(*this);
	}
}

bool AWDControlZone::IsInside(const FVector& Location) const
{
	const FVector Center = GetActorLocation();
	return FVector::DistSquared2D(Location, Center) <= FMath::Square(Radius) && FMath::Abs(Location.Z - Center.Z) <= HalfHeight;
}

void AWDControlZone::SetTeamOccupants(const TArray<int32>& Counts)
{
	if (TeamOccupants == Counts)
	{
		return;
	}
	TeamOccupants = Counts;
	OnRep_TeamOccupants();
}

int32 AWDControlZone::GetLeadingTeam(bool& bOutContested) const
{
	bOutContested = false;
	int32 LeadingTeam = INDEX_NONE;
	int32 LeadingCount = 0;
	for (int32 Team = 0; Team < TeamOccupants.Num(); ++Team)
	{
		if (TeamOccupants[Team] > LeadingCount)
		{
			LeadingTeam = Team;
			LeadingCount = TeamOccupants[Team];
			bOutContested = false;
		}
		else if (TeamOccupants[Team] > 0 && TeamOccupants[Team] == LeadingCount)
		{
			bOutContested = true;
		}
	}
	return bOutContested ? INDEX_NONE : LeadingTeam;
}

bool AWDControlZone::IsSpawnableFor(int32 Team) const
{
	bool bContested = false;
	return bActive && Team != INDEX_NONE && GetLeadingTeam(bContested) == Team;
}

void AWDControlZone::OnRep_Active()
{
	UpdateVisuals();
}

void AWDControlZone::OnRep_TeamOccupants()
{
	UpdateVisuals();
	OnOccupantsChanged.Broadcast(this);
}

void AWDControlZone::UpdateVisuals()
{
	PadMesh->SetHiddenInGame(!bActive);
	PoleMesh->SetHiddenInGame(!bActive);
	if (!bActive || !ZoneMaterial)
	{
		return;
	}

	const AWDGameState* GameState = BoundGameState.Get();
	const int32 LocalTeam = GameState ? GameState->GetLocalTeam() : INDEX_NONE;

	bool bContested;
	const int32 LeadingTeam = GetLeadingTeam(bContested);
	FLinearColor Color = WDControlZoneStyle::Neutral;
	if (bContested)
	{
		Color = WDControlZoneStyle::Contested;
	}
	else if (LeadingTeam != INDEX_NONE)
	{
		Color = LeadingTeam == LocalTeam ? WDControlZoneStyle::Friendly : WDControlZoneStyle::Enemy;
	}
	ZoneMaterial->SetVectorParameterValue(TEXT("Color"), Color);
}

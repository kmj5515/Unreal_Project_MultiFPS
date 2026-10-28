// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/WDDestructible.h"
#include "AbilitySystem/WDAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Field/FieldSystemObjects.h"
#include "GameFramework/GameStateBase.h"
#include "GeometryCollection/GeometryCollectionComponent.h"
#include "GeometryCollection/GeometryCollectionObject.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"
#include "Particles/ParticleSystem.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"
#include "MultiFPS.h"

namespace WDDestructible
{
	const FName CollisionProfile(TEXT("Destructible"));

	/** Past this many breaks the next one destroys the object, which keeps the replicated list short. */
	constexpr int32 MaxBreaks = 16;

	/** Far above any piece's strength: whatever the field reaches comes off. */
	constexpr float BreakingStrain = 1.e9f;

	/** The damage effects only need somewhere to land; Health on the actor is what counts. */
	constexpr float ReceiverHealth = 1.e9f;

	/** Loose pieces are pushed once the solver has broken them off. */
	constexpr float PushDelay = 0.1f;

	/** A break older than this when it arrives happened before this machine saw the object. */
	constexpr float LateBreakAge = 2.f;
}

AWDDestructible::AWDDestructible()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	// Placed in the level, so whole objects never need to replicate
	NetDormancy = DORM_Initial;

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetMobility(EComponentMobility::Static);
	Mesh->SetCollisionProfileName(WDDestructible::CollisionProfile);
	RootComponent = Mesh;

	AbilitySystem = CreateDefaultSubobject<UAbilitySystemComponent>(TEXT("AbilitySystem"));
	// Damage is applied and handled on the server only
	AbilitySystem->SetIsReplicated(false);
	DamageReceiver = CreateDefaultSubobject<UWDAttributeSet>(TEXT("DamageReceiver"));
}

void AWDDestructible::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AWDDestructible, Breaks);
}

void AWDDestructible::BeginPlay()
{
	Super::BeginPlay();

	if (HasAuthority())
	{
		Health = MaxHealth;
		// MaxHealth first, since Health is clamped to it
		AbilitySystem->SetNumericAttributeBase(UWDAttributeSet::GetMaxHealthAttribute(), WDDestructible::ReceiverHealth);
		AbilitySystem->SetNumericAttributeBase(UWDAttributeSet::GetHealthAttribute(), WDDestructible::ReceiverHealth);
		DamageReceiver->OnDamageReceived.AddUObject(this, &ThisClass::HandleDamage);
	}
}

UAbilitySystemComponent* AWDDestructible::GetAbilitySystemComponent() const
{
	return AbilitySystem;
}

FVector AWDDestructible::GetAimPoint() const
{
	return Mesh->Bounds.Origin;
}

void AWDDestructible::HandleDamage(const FGameplayEffectContextHandle& Context, float Damage)
{
	if (IsDestroyed() || Damage < MinDamage)
	{
		return;
	}

	FWDDestructionBreak Break;
	Break.Location = GetAimPoint();
	Break.PushOrigin = Break.Location;
	Break.Push = HitPush;
	if (const FHitResult* Hit = Context.GetHitResult())
	{
		Break.Location = Hit->ImpactPoint;
		// Away from the shooter
		Break.PushOrigin = Hit->ImpactPoint + Hit->ImpactNormal * 50.f;
	}
	else if (Context.HasOrigin())
	{
		// The pieces nearest the blast come off; all fly away from it
		Break.PushOrigin = Context.GetOrigin();
		Break.Push = ExplosionPush;
		UPrimitiveComponent* Solid = PiecesComponent ? static_cast<UPrimitiveComponent*>(PiecesComponent) : Mesh.Get();
		FVector ClosestPoint;
		Break.Location = Solid->GetClosestPointOnCollision(Context.GetOrigin(), ClosestPoint) >= 0.f ? ClosestPoint : Break.Location;
	}

	Health -= Damage;
	if (Health <= 0.f)
	{
		Break.Radius = 0.f;
		AddBreak(Break);
	}
	else if (bBreaksInPlace)
	{
		Break.Radius = FMath::Clamp(Damage * HoleRadiusPerDamage, HoleRadiusRange.X, HoleRadiusRange.Y);
		AddBreak(Break);
	}
}

void AWDDestructible::AddBreak(const FWDDestructionBreak& Break)
{
	FWDDestructionBreak& Added = Breaks.Add_GetRef(Break);
	Added.Time = GetServerTime();
	if (Breaks.Num() >= WDDestructible::MaxBreaks)
	{
		Added.Radius = 0.f;
	}
	FlushNetDormancy();

	if (Added.IsFull())
	{
		SetCanBeDamaged(false);
		// Gone from far away too, and for good once its pieces are
		UWorldPartitionDestructibleInHLODSupportLibrary::DestroyInHLOD(this);
		SetLifeSpan(DestroyedLifeSpan);
	}
	UE_LOGF(LogMultiFPS, Log, "%ls %ls at %ls (%.0f health left)", *GetName(), Added.IsFull() ? TEXT("destroyed") : TEXT("broke"),
		*Added.Location.ToCompactString(), FMath::Max(Health, 0.f));

	ApplyNewBreaks();
}

void AWDDestructible::OnRep_Breaks()
{
	ApplyNewBreaks();
}

void AWDDestructible::ApplyNewBreaks()
{
	const float ServerTime = GetServerTime();
	auto IsLate = [ServerTime](const FWDDestructionBreak& Break) { return ServerTime - Break.Time > WDDestructible::LateBreakAge; };

	// Already gone before this machine saw it: nothing to watch fall
	if (AppliedBreaks == 0 && IsDestroyed() && IsLate(Breaks.Last()))
	{
		Mesh->SetVisibility(false);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		AppliedBreaks = Breaks.Num();
		return;
	}

	for (; AppliedBreaks < Breaks.Num(); ++AppliedBreaks)
	{
		ApplyBreak(Breaks[AppliedBreaks], !IsLate(Breaks[AppliedBreaks]));
	}
}

void AWDDestructible::ApplyBreak(const FWDDestructionBreak& Break, bool bEffects)
{
	if (UGeometryCollectionComponent* PiecesNow = GetOrCreatePiecesComponent())
	{
		if (Break.IsFull())
		{
			PiecesNow->CrumbleActiveClusters();
		}
		else
		{
			URadialFalloff* Area = NewObject<URadialFalloff>(this);
			Area->SetRadialFalloff(WDDestructible::BreakingStrain, 0.f, 1.f, 0.f, Break.Radius, Break.Location, EFieldFalloffType::Field_FallOff_None);
			PiecesNow->ApplyPhysicsField(true, EGeometryCollectionPhysicsTypeEnum::Chaos_ExternalClusterStrain, nullptr, Area);
		}

		if (Break.Push > 0.f)
		{
			const float PushRadius = Break.IsFull() ? Mesh->Bounds.SphereRadius * 2.f + FVector::Dist(Break.PushOrigin, GetAimPoint()) : Break.Radius * 2.f;
			FTimerHandle Handle;
			GetWorldTimerManager().SetTimer(Handle, FTimerDelegate::CreateUObject(this, &ThisClass::PushLoosePieces, FVector(Break.PushOrigin), Break.Push, PushRadius),
				WDDestructible::PushDelay, false);
		}
	}
	else if (Break.IsFull())
	{
		Mesh->SetVisibility(false);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}

	if (bEffects && GetNetMode() != NM_DedicatedServer)
	{
		if (BreakEffect)
		{
			UGameplayStatics::SpawnEmitterAtLocation(this, BreakEffect, Break.Location);
		}
		if (BreakSound)
		{
			UGameplayStatics::PlaySoundAtLocation(this, BreakSound, Break.Location);
		}
	}
}

UGeometryCollectionComponent* AWDDestructible::GetOrCreatePiecesComponent()
{
	if (PiecesComponent || !Pieces)
	{
		return PiecesComponent;
	}

	// Every machine simulates its own pieces: the loose ones are only for show, and fade by the asset's removal settings
	PiecesComponent = NewObject<UGeometryCollectionComponent>(this, TEXT("Pieces"));
	PiecesComponent->SetMobility(EComponentMobility::Movable);
	PiecesComponent->SetupAttachment(Mesh);
	PiecesComponent->SetRestCollection(Pieces);
	PiecesComponent->ObjectType = EObjectStateTypeEnum::Chaos_Object_Dynamic;
	PiecesComponent->BodyInstance.bSimulatePhysics = true;
	PiecesComponent->SetCollisionProfileName(WDDestructible::CollisionProfile);
	// Only the replicated breaks break it, the same on every machine; falling pieces knocking off more would differ
	PiecesComponent->SetEnableDamageFromCollision(false);
	PiecesComponent->RegisterComponent();
	AddInstanceComponent(PiecesComponent);

	Mesh->SetVisibility(false);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	return PiecesComponent;
}

float AWDDestructible::GetServerTime() const
{
	const AGameStateBase* GameState = GetWorld()->GetGameState();
	return GameState ? static_cast<float>(GameState->GetServerWorldTimeSeconds()) : GetWorld()->GetTimeSeconds();
}

void AWDDestructible::PushLoosePieces(FVector Location, float Speed, float Radius)
{
	if (PiecesComponent)
	{
		PiecesComponent->AddRadialImpulse(Location, Radius, Speed, RIF_Linear, true);
	}
}

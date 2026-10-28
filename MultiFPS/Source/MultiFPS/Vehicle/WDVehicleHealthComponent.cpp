// Copyright Epic Games, Inc. All Rights Reserved.

#include "Vehicle/WDVehicleHealthComponent.h"
#include "AbilitySystem/WDAttributeSet.h"
#include "AbilitySystem/WDDamageEffect.h"
#include "AbilitySystemGlobals.h"
#include "Character/WDCharacter.h"
#include "Engine/World.h"
#include "Game/WDGameMode.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"
#include "Particles/ParticleSystem.h"
#include "Particles/ParticleSystemComponent.h"
#include "Player/WDPlayerController.h"
#include "Player/WDPlayerState.h"
#include "Sound/SoundBase.h"
#include "Vehicle/WDVehicleSeatComponent.h"
#include "Weapon/WDExplosion.h"
#include "World/WDDestructible.h"
#include "MultiFPS.h"

namespace WDVehicleHealth
{
	/** One collision makes several hit events; only the first in this window counts. */
	constexpr float ImpactDamageInterval = 0.3f;

	constexpr float ExplosionBlastSpeed = 600.f;
	constexpr float ExplosionBlastFullSpeedMass = 150.f;
	constexpr float ExplosionViewShakeRadiusScale = 3.f;
}

UWDVehicleHealthComponent::UWDVehicleHealthComponent()
{
	SetIsReplicatedByDefault(true);
	// Only Health matters to other machines, and it replicates through the attribute set
	SetReplicationMode(EGameplayEffectReplicationMode::Minimal);
}

void UWDVehicleHealthComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(UWDVehicleHealthComponent, bWrecked);
}

void UWDVehicleHealthComponent::BeginPlay()
{
	Super::BeginPlay();

	for (UAttributeSet* AttributeSet : GetSpawnedAttributes())
	{
		if (UWDAttributeSet* WDAttributeSet = Cast<UWDAttributeSet>(AttributeSet))
		{
			HealthSet = WDAttributeSet;
			break;
		}
	}
	UWDAttributeSet* Attributes = HealthSet.Get();
	if (!Attributes)
	{
		UE_LOGF(LogMultiFPS, Warning, "%ls has no UWDAttributeSet; it cannot be damaged", *GetNameSafe(GetOwner()));
		return;
	}

	AActor* Owner = GetOwner();
	if (Owner->HasAuthority())
	{
		// MaxHealth first, since Health is clamped to it
		SetNumericAttributeBase(UWDAttributeSet::GetMaxHealthAttribute(), MaxHealth);
		SetNumericAttributeBase(UWDAttributeSet::GetHealthAttribute(), MaxHealth);
		HomeTransform = Owner->GetActorTransform();

		Attributes->OnDamaged.AddUObject(this, &ThisClass::HandleDamaged);
		Attributes->OnOutOfHealth.AddUObject(this, &ThisClass::HandleOutOfHealth);

		if (UPrimitiveComponent* Root = Cast<UPrimitiveComponent>(Owner->GetRootComponent()))
		{
			Root->SetNotifyRigidBodyCollision(true);
			Root->OnComponentHit.AddDynamic(this, &ThisClass::OnOwnerHit);
		}
	}

	if (GetNetMode() != NM_DedicatedServer)
	{
		GetGameplayAttributeValueChangeDelegate(UWDAttributeSet::GetHealthAttribute()).AddUObject(this, &ThisClass::OnHealthChanged);
		UpdateDamageEffects();
	}
}

void UWDVehicleHealthComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWDAttributeSet* Attributes = HealthSet.Get())
	{
		Attributes->OnDamaged.RemoveAll(this);
		Attributes->OnOutOfHealth.RemoveAll(this);
	}

	Super::EndPlay(EndPlayReason);
}

float UWDVehicleHealthComponent::GetHealth() const
{
	const UWDAttributeSet* Attributes = HealthSet.Get();
	return Attributes ? Attributes->GetHealth() : 0.f;
}

float UWDVehicleHealthComponent::GetMaxHealth() const
{
	const UWDAttributeSet* Attributes = HealthSet.Get();
	return Attributes ? Attributes->GetMaxHealth() : 0.f;
}

void UWDVehicleHealthComponent::HandleDamaged(AActor* DamageInstigator, AActor* DamageCauser, float Damage)
{
	if (bWrecked)
	{
		return;
	}

	AActor* Owner = GetOwner();
	const AWDPlayerState* AttackerState = Cast<AWDPlayerState>(DamageInstigator);
	UWDVehicleSeatComponent* Seats = GetSeats();

	// Everyone aboard sees where it came from; not for the vehicle's own crashes
	if (Seats && DamageCauser != Owner)
	{
		for (int32 SeatIndex = 0; SeatIndex < Seats->GetNumSeats(); ++SeatIndex)
		{
			const AWDCharacter* Occupant = Seats->GetOccupant(SeatIndex);
			const AWDPlayerState* OccupantState = Occupant ? Occupant->GetWDPlayerState() : nullptr;
			if (AWDPlayerController* OccupantController = OccupantState ? Cast<AWDPlayerController>(OccupantState->GetPlayerController()) : nullptr)
			{
				OccupantController->ClientReceivedDamage(DamageCauser ? DamageCauser->GetActorLocation() : Owner->GetActorLocation(), Damage);
			}
		}
	}

	if (AWDPlayerController* AttackerController = AttackerState ? Cast<AWDPlayerController>(AttackerState->GetPlayerController()) : nullptr)
	{
		AttackerController->ClientConfirmedHit(GetHealth() <= 0.f);
	}

	UE_LOGF(LogMultiFPS, Verbose, "%ls took %.0f from %ls, health now %.0f", *Owner->GetName(), Damage, *GetNameSafe(DamageInstigator), GetHealth());
}

void UWDVehicleHealthComponent::HandleOutOfHealth(AActor* DamageInstigator, AActor* DamageCauser)
{
	if (!bWrecked)
	{
		Wreck(DamageInstigator);
	}
}

void UWDVehicleHealthComponent::Wreck(AActor* DamageInstigator)
{
	AActor* Owner = GetOwner();
	bWrecked = true;
	Owner->SetCanBeDamaged(false);
	OnRep_Wrecked();

	UE_LOGF(LogMultiFPS, Log, "%ls wrecked by %ls", *Owner->GetName(), *GetNameSafe(DamageInstigator));

	// The destroyer gets the kills; a crash or an unknown cause leaves them to the vehicle, so they count as suicides
	AWDPlayerState* DestroyerState = Cast<AWDPlayerState>(DamageInstigator);

	// Whose it was, before the occupants die and leave it
	const FGenericTeamId VehicleTeam = FGenericTeamId::GetTeamIdentifier(Owner);
	UAbilitySystemComponent* Source = DestroyerState ? DestroyerState->GetAbilitySystemComponent() : nullptr;
	if (!Source)
	{
		Source = this;
	}

	// The destroyer's own side is spared, as by their other weapons; a crash spares nobody
	const FGenericTeamId DestroyerTeam = DestroyerState ? DestroyerState->GetGenericTeamId() : FGenericTeamId::NoTeam;
	const FVector Origin = Owner->GetActorLocation();
	TArray<const AActor*, TInlineAllocator<8>> IgnoredActors = { Owner };
	TArray<AWDCharacter*> Ejected;

	if (UWDVehicleSeatComponent* Seats = GetSeats())
	{
		// Locked first: nobody gets in, and those thrown out are not counted as delivered
		Seats->SetLocked(true);

		TArray<AWDCharacter*> Occupants;
		for (int32 SeatIndex = 0; SeatIndex < Seats->GetNumSeats(); ++SeatIndex)
		{
			if (AWDCharacter* Occupant = Seats->GetOccupant(SeatIndex))
			{
				Occupants.Add(Occupant);
			}
		}

		for (AWDCharacter* Occupant : Occupants)
		{
			// Thrown clear and hurt instead of caught in the blast; out of the seat first, where a hit is no longer fatal
			Seats->ExitSeat(Occupant);
			IgnoredActors.Add(Occupant);
			Ejected.Add(Occupant);

			// The wreck's way along the ground only: a crash that wrecks it has already stopped or bounced it up or down
			const FVector WreckVelocity = Owner->GetVelocity();
			const FVector Away = (Occupant->GetActorLocation() - Origin).GetSafeNormal2D();
			FVector Eject = FVector(WreckVelocity.X, WreckVelocity.Y, 0.f) + Away * OccupantEjectSpeed;
			Eject.Z = OccupantEjectLift;
			Occupant->LaunchCharacter(Eject, true, true);

			UAbilitySystemComponent* Target = Occupant->GetAbilitySystemComponent();
			const bool bSpared = DestroyerTeam != FGenericTeamId::NoTeam && DestroyerTeam == Occupant->GetGenericTeamId();
			if (!Target || Occupant->IsDead() || bSpared || OccupantWreckDamage <= 0.f)
			{
				continue;
			}

			FGameplayEffectContextHandle Context = Source->MakeEffectContext();
			Context.AddInstigator(Source->GetOwnerActor(), Owner);
			FGameplayEffectSpecHandle Spec = Source->MakeOutgoingSpec(UWDGameplayEffect_Damage::StaticClass(), 1.f, Context);
			Spec.Data->SetSetByCallerMagnitude(UWDGameplayEffect_Damage::DamageDataName, -OccupantWreckDamage);
			Source->ApplyGameplayEffectSpecToTarget(*Spec.Data, Target);
		}
	}

	WDExplosion::ApplyDamage(GetWorld(), Origin, GetExplosionParams(), Source, Owner, DestroyerTeam, nullptr, IgnoredActors);
	MulticastExploded(Origin, Ejected);

	// The blast throws the wreck up and turns it over
	if (UPrimitiveComponent* Root = Cast<UPrimitiveComponent>(Owner->GetRootComponent()); Root && Root->IsSimulatingPhysics())
	{
		Root->AddImpulse(FVector::UpVector * WreckLaunchSpeed, NAME_None, true);
		Root->AddAngularImpulseInDegrees(FMath::VRand() * WreckSpinSpeed, NAME_None, true);
	}

	Owner->SetLifeSpan(WreckLifeSpan);

	if (AWDGameMode* GameMode = GetWorld()->GetAuthGameMode<AWDGameMode>())
	{
		GameMode->VehicleDestroyed(Owner, HomeTransform, DestroyerState, VehicleTeam);
	}
}

void UWDVehicleHealthComponent::OnRep_Wrecked()
{
	UpdateDamageEffects();
}

void UWDVehicleHealthComponent::MulticastExploded_Implementation(FVector_NetQuantize Origin, const TArray<AWDCharacter*>& Ejected)
{
	const FWDExplosionParams Params = GetExplosionParams();
	// The wreck gets its own push on the server
	const TArray<const AActor*, TInlineAllocator<8>> Unpushed(Ejected);
	WDExplosion::PushPhysicsBodies(GetWorld(), Origin, Params, GetOwner(), Unpushed);

	if (GetNetMode() != NM_DedicatedServer)
	{
		UGameplayStatics::SpawnEmitterAtLocation(this, ExplosionEffect, Origin, FRotator::ZeroRotator, FVector(2.f));
		UGameplayStatics::PlaySoundAtLocation(this, ExplosionSound, Origin);
		WDExplosion::ShakeLocalViews(GetWorld(), Origin, Params);
	}
}

void UWDVehicleHealthComponent::OnOwnerHit(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit)
{
	// Characters do not stop a vehicle, so bumping into one is not a crash
	if (bWrecked || !HitComponent || Cast<APawn>(OtherActor))
	{
		return;
	}

	const float Now = GetWorld()->GetTimeSeconds();
	if (Now - LastImpactDamageTime < WDVehicleHealth::ImpactDamageInterval)
	{
		return;
	}

	const float SpeedChange = NormalImpulse.Size() / FMath::Max(HitComponent->GetMass(), 1.f);
	AActor* Owner = GetOwner();

	// Crates, fences and walls give way instead of hurting the vehicle
	if (AWDDestructible* Destructible = Cast<AWDDestructible>(OtherActor))
	{
		if (!Destructible->IsDestroyed() && SpeedChange > 0.f)
		{
			LastImpactDamageTime = Now;
			FGameplayEffectContextHandle Context = MakeEffectContext();
			Context.AddInstigator(Owner, Owner);
			Context.AddHitResult(Hit);
			FGameplayEffectSpecHandle Spec = MakeOutgoingSpec(UWDGameplayEffect_Damage::StaticClass(), 1.f, Context);
			Spec.Data->SetSetByCallerMagnitude(UWDGameplayEffect_Damage::DamageDataName, -SpeedChange * RamDamagePerSpeed);
			ApplyGameplayEffectSpecToTarget(*Spec.Data, Destructible->GetAbilitySystemComponent());
		}
		return;
	}

	const float Damage = (SpeedChange - ImpactDamageMinSpeed) * ImpactDamagePerSpeed;
	if (Damage <= 0.f)
	{
		return;
	}
	LastImpactDamageTime = Now;

	FGameplayEffectContextHandle Context = MakeEffectContext();
	Context.AddInstigator(Owner, Owner);
	FGameplayEffectSpecHandle Spec = MakeOutgoingSpec(UWDGameplayEffect_Damage::StaticClass(), 1.f, Context);
	Spec.Data->SetSetByCallerMagnitude(UWDGameplayEffect_Damage::DamageDataName, -Damage);
	ApplyGameplayEffectSpecToSelf(*Spec.Data);

	UE_LOGF(LogMultiFPS, Log, "%ls crashed into %ls at %.0f cm/s for %.0f", *Owner->GetName(), *GetNameSafe(OtherActor), SpeedChange, Damage);
}

void UWDVehicleHealthComponent::OnHealthChanged(const FOnAttributeChangeData& Data)
{
	UpdateDamageEffects();
}

void UWDVehicleHealthComponent::UpdateDamageEffects()
{
	if (GetNetMode() == NM_DedicatedServer || !HealthSet.IsValid())
	{
		return;
	}

	const float Max = GetMaxHealth();
	const float Fraction = Max > 0.f ? GetHealth() / Max : 1.f;
	const bool bSmoke = bWrecked || Fraction <= SmokeHealthFraction;
	const bool bFire = bWrecked || Fraction <= FireHealthFraction;

	if (bSmoke && !SmokeComponent)
	{
		SmokeComponent = SpawnDamageEffect(SmokeEffect);
	}
	// The wreck burns harder than a damaged vehicle
	UParticleSystem* Fire = bWrecked && WreckFireEffect ? WreckFireEffect.Get() : FireEffect.Get();
	if (FireComponent && FireComponent->Template != Fire)
	{
		FireComponent->DestroyComponent();
		FireComponent = nullptr;
	}
	if (bFire && !FireComponent)
	{
		FireComponent = SpawnDamageEffect(Fire);
	}

	// Healed back above the thresholds
	if (!bSmoke && SmokeComponent)
	{
		SmokeComponent->DestroyComponent();
		SmokeComponent = nullptr;
	}
	if (!bFire && FireComponent)
	{
		FireComponent->DestroyComponent();
		FireComponent = nullptr;
	}
}

UParticleSystemComponent* UWDVehicleHealthComponent::SpawnDamageEffect(UParticleSystem* Effect) const
{
	USceneComponent* Root = GetOwner()->GetRootComponent();
	if (!Effect || !Root)
	{
		return nullptr;
	}

	// World-space rotation so the smoke keeps rising when the wreck rolls over
	UParticleSystemComponent* Component = UGameplayStatics::SpawnEmitterAttached(Effect, Root, NAME_None, DamageEffectOffset, FRotator::ZeroRotator,
		EAttachLocation::KeepRelativeOffset, false);
	if (Component)
	{
		Component->SetUsingAbsoluteRotation(true);
	}
	return Component;
}

FWDExplosionParams UWDVehicleHealthComponent::GetExplosionParams() const
{
	FWDExplosionParams Params;
	Params.Damage = ExplosionDamage;
	Params.Radius = ExplosionRadius;
	Params.MinDamageFraction = ExplosionMinDamageFraction;
	Params.BlastSpeed = WDVehicleHealth::ExplosionBlastSpeed;
	Params.BlastFullSpeedMass = WDVehicleHealth::ExplosionBlastFullSpeedMass;
	Params.ViewShakeRadiusScale = WDVehicleHealth::ExplosionViewShakeRadiusScale;
	return Params;
}

UWDVehicleSeatComponent* UWDVehicleHealthComponent::GetSeats() const
{
	return GetOwner()->FindComponentByClass<UWDVehicleSeatComponent>();
}

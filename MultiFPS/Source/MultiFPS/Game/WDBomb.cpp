// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/WDBomb.h"
#include "Character/WDCharacter.h"
#include "Components/AudioComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Game/WDBombSite.h"
#include "Game/WDGameMode.h"
#include "Game/WDGameState.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"
#include "Particles/ParticleSystem.h"
#include "Player/WDPlayerState.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"
#include "Weapon/WDBombWeapon.h"
#include "Weapon/WDEquipmentComponent.h"
#include "Weapon/WDExplosion.h"

#define LOCTEXT_NAMESPACE "WDBomb"

AWDBomb::AWDBomb()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	// Everyone follows the round's bomb, wherever it is
	bAlwaysRelevant = true;
	SetReplicatingMovement(true);

	PickupArea = CreateDefaultSubobject<USphereComponent>(TEXT("PickupArea"));
	PickupArea->InitSphereRadius(60.f);
	PickupArea->SetCollisionProfileName(UCollisionProfile::CustomCollisionProfileName);
	PickupArea->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PickupArea->SetCollisionResponseToAllChannels(ECR_Ignore);
	PickupArea->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	PickupArea->OnComponentBeginOverlap.AddDynamic(this, &ThisClass::OnPickupOverlap);
	RootComponent = PickupArea;

	// A stand-in shape until the bomb has a model of its own
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(PickupArea);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetRelativeScale3D(FVector(0.3f, 0.3f, 0.15f));
	Mesh->SetRelativeLocation(FVector(0.f, 0.f, 7.5f));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (Cylinder.Succeeded())
	{
		Mesh->SetStaticMesh(Cylinder.Object);
	}

	BlinkLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("BlinkLight"));
	BlinkLight->SetupAttachment(Mesh);
	BlinkLight->SetRelativeLocation(FVector(0.f, 0.f, 60.f));
	BlinkLight->SetLightColor(FLinearColor(1.f, 0.05f, 0.02f));
	BlinkLight->SetIntensity(8000.f);
	BlinkLight->SetAttenuationRadius(350.f);
	BlinkLight->SetCastShadows(false);
	BlinkLight->SetVisibility(false);

	// Heard across a site and the ways into it, fading with distance
	BeepAudio = CreateDefaultSubobject<UAudioComponent>(TEXT("BeepAudio"));
	BeepAudio->SetupAttachment(PickupArea);
	BeepAudio->bAutoActivate = false;
	BeepAudio->bOverrideAttenuation = true;
	BeepAudio->AttenuationOverrides.bAttenuate = true;
	BeepAudio->AttenuationOverrides.bSpatialize = true;
	BeepAudio->AttenuationOverrides.AttenuationShapeExtents = FVector(1500.f, 0.f, 0.f);
	BeepAudio->AttenuationOverrides.FalloffDistance = 4500.f;
	static ConstructorHelpers::FObjectFinder<USoundBase> BeepSound(TEXT("/Game/Audio/Bomb/S_BombBeep.S_BombBeep"));
	if (BeepSound.Succeeded())
	{
		BeepAudio->SetSound(BeepSound.Object);
	}

	static ConstructorHelpers::FObjectFinder<UParticleSystem> Blast(TEXT("/Game/MilitaryWeapSilver/FX/P_RocketLauncher_Explosion_01.P_RocketLauncher_Explosion_01"));
	if (Blast.Succeeded())
	{
		DetonationEffect = Blast.Object;
	}
	static ConstructorHelpers::FObjectFinder<USoundBase> BlastSound(TEXT("/Game/MilitaryWeapSilver/Sound/RocketLauncher/Cues/RocketLauncher_Explosion_Cue.RocketLauncher_Explosion_Cue"));
	if (BlastSound.Succeeded())
	{
		DetonationSound = BlastSound.Object;
	}

	DisplayName = LOCTEXT("Bomb", "Bomb");
	CarriedWeaponClass = AWDBombWeapon::StaticClass();
}

void AWDBomb::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// A new round's bomb replaces this one; the carrier keeps only that one
	if (HasAuthority())
	{
		ReleaseCarrier();
	}
	Super::EndPlay(EndPlayReason);
}

void AWDBomb::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AWDBomb, State);
	DOREPLIFETIME(AWDBomb, Carrier);
	DOREPLIFETIME(AWDBomb, Site);
	DOREPLIFETIME(AWDBomb, ActionCharacter);
	DOREPLIFETIME(AWDBomb, ActionStartTime);
	DOREPLIFETIME(AWDBomb, ActionEndTime);
	DOREPLIFETIME(AWDBomb, DetonateTime);
}

float AWDBomb::GetActionProgress() const
{
	const double Duration = ActionEndTime - ActionStartTime;
	if (!ActionCharacter || Duration <= 0.0)
	{
		return 0.f;
	}
	return FMath::Clamp(static_cast<float>((GetServerTime() - ActionStartTime) / Duration), 0.f, 1.f);
}

void AWDBomb::GiveTo(AWDCharacter& Character)
{
	CancelAction();
	ReleaseCarrier();
	State = EWDBombState::Carried;
	Carrier = &Character;
	Character.OnDestroyed.AddDynamic(this, &ThisClass::OnCarrierDestroyed);

	PickupArea->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetActorHiddenInGame(true);
	AttachToActor(&Character, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
	Character.GetEquipment()->GiveWeapon(CarriedWeaponClass, false);
	NotifyChanged();
}

bool AWDBomb::StartPlant(AWDCharacter& Character)
{
	if (!CanPlant(Character))
	{
		return false;
	}
	BeginAction(Character, PlantTime);
	return true;
}

bool AWDBomb::StartDefuse(AWDCharacter& Character)
{
	if (!CanDefuse(Character))
	{
		return false;
	}
	BeginAction(Character, DefuseTime, bDefuseCheckpointReached ? DefuseCheckpoint : 0.f);
	return true;
}

bool AWDBomb::StartAction(AWDCharacter& Character)
{
	return StartPlant(Character) || StartDefuse(Character);
}

void AWDBomb::BeginAction(AWDCharacter& Character, float Duration, float StartFraction)
{
	// Started as if it had begun earlier, so the progress reads on from StartFraction
	const double Now = GetServerTime();
	const float Remaining = Duration * (1.f - StartFraction);
	ActionCharacter = &Character;
	ActionStartTime = Now - Duration * StartFraction;
	ActionEndTime = Now + Remaining;
	GetWorldTimerManager().SetTimer(ActionTimer, this, &ThisClass::CompleteAction, FMath::Max(Remaining, KINDA_SMALL_NUMBER), false);
	NotifyChanged();
}

void AWDBomb::StopAction(const AWDCharacter& Character)
{
	if (ActionCharacter == &Character)
	{
		CancelAction();
	}
}

void AWDBomb::HandleCharacterDied(const AWDCharacter& Character)
{
	StopAction(Character);
	if (State == EWDBombState::Carried && Carrier == &Character)
	{
		Drop(Character.GetActorLocation());
	}
}

bool AWDBomb::DropFrom(AWDCharacter& Character)
{
	if (State != EWDBombState::Carried || Carrier != &Character || ActionCharacter == &Character)
	{
		return false;
	}
	Drop(Character.FindDropSpot(true) + FVector(0.f, 0.f, 50.f));
	return true;
}

void AWDBomb::Freeze()
{
	CancelAction();
	GetWorldTimerManager().ClearTimer(FuseTimer);
}

bool AWDBomb::CanPlant(const AWDCharacter& Character) const
{
	return State == EWDBombState::Carried && Carrier == &Character && !ActionCharacter && CanAct(Character, true)
		&& AWDBombSite::FindAt(GetWorld(), Character.GetActorLocation());
}

bool AWDBomb::CanDefuse(const AWDCharacter& Character) const
{
	return State == EWDBombState::Planted && !ActionCharacter && CanAct(Character, false)
		&& FVector::Dist(Character.GetActorLocation(), GetActorLocation()) <= DefuseRange;
}

bool AWDBomb::CanAct(const AWDCharacter& Character, bool bAttacker) const
{
	const AWDGameState* WDGameState = GetWorld()->GetGameState<AWDGameState>();
	const AWDPlayerState* WDPlayerState = Character.GetPlayerState<AWDPlayerState>();
	if (!WDGameState || !WDPlayerState || !WDGameState->IsMatchInProgress() || WDGameState->GetRound().Phase != EWDRoundPhase::Combat)
	{
		return false;
	}
	const UCharacterMovementComponent* Movement = Character.GetCharacterMovement();
	return !Character.IsDead() && Movement && Movement->IsMovingOnGround()
		&& WDGameState->IsAttacking(WDPlayerState->GetTeamIndex()) == bAttacker;
}

void AWDBomb::CompleteAction()
{
	AWDCharacter* Character = ActionCharacter;
	ActionCharacter = nullptr;
	if (!Character || Character->IsDead())
	{
		NotifyChanged();
		return;
	}
	if (State == EWDBombState::Carried)
	{
		if (AWDBombSite* PlantSite = AWDBombSite::FindAt(GetWorld(), Character->GetActorLocation()))
		{
			Plant(*Character, *PlantSite);
			return;
		}
	}
	else if (State == EWDBombState::Planted)
	{
		Defuse(*Character);
		return;
	}
	NotifyChanged();
}

void AWDBomb::CancelAction()
{
	GetWorldTimerManager().ClearTimer(ActionTimer);
	if (ActionCharacter)
	{
		if (State == EWDBombState::Planted && DefuseCheckpoint > 0.f && GetActionProgress() >= DefuseCheckpoint)
		{
			bDefuseCheckpointReached = true;
		}
		ActionCharacter = nullptr;
		NotifyChanged();
	}
}

void AWDBomb::Plant(AWDCharacter& InPlanter, AWDBombSite& PlantSite)
{
	ReleaseCarrier();
	State = EWDBombState::Planted;
	Site = &PlantSite;
	Planter = &InPlanter;
	SetActorLocationAndRotation(FindGround(InPlanter.GetActorLocation(), &InPlanter), FRotator(0.f, InPlanter.GetActorRotation().Yaw, 0.f));
	SetActorHiddenInGame(false);

	DetonateTime = GetServerTime() + FuseTime;
	GetWorldTimerManager().SetTimer(FuseTimer, this, &ThisClass::Detonate, FuseTime, false);
	NotifyChanged();

	if (AWDGameMode* GameMode = GetWorld()->GetAuthGameMode<AWDGameMode>())
	{
		GameMode->HandleBombPlanted(*this, InPlanter);
	}
}

void AWDBomb::Defuse(AWDCharacter& Defuser)
{
	GetWorldTimerManager().ClearTimer(FuseTimer);
	State = EWDBombState::Defused;
	NotifyChanged();

	if (AWDGameMode* GameMode = GetWorld()->GetAuthGameMode<AWDGameMode>())
	{
		GameMode->HandleBombDefused(*this, Defuser);
	}
}

void AWDBomb::Detonate()
{
	CancelAction();
	State = EWDBombState::Detonated;
	NotifyChanged();

	// The round is decided first, so the blast's deaths cannot decide it another way
	if (AWDGameMode* GameMode = GetWorld()->GetAuthGameMode<AWDGameMode>())
	{
		GameMode->HandleBombDetonated(*this);
	}

	const FVector Origin = GetActorLocation();
	FWDExplosionParams Params;
	Params.Damage = ExplosionDamage;
	Params.Radius = ExplosionRadius;
	Params.MinDamageFraction = MinDamageFraction;
	Params.bFriendlyFire = true;
	if (UAbilitySystemComponent* Source = Planter.IsValid() ? Planter->GetAbilitySystemComponent() : nullptr)
	{
		WDExplosion::ApplyDamage(GetWorld(), Origin, Params, Source, this, FGenericTeamId::NoTeam, nullptr);
	}
	MulticastDetonated(Origin);
	SetActorHiddenInGame(true);
}

void AWDBomb::MulticastDetonated_Implementation(FVector_NetQuantize Origin)
{
	FWDExplosionParams Params;
	Params.Radius = ExplosionRadius;
	WDExplosion::PushPhysicsBodies(GetWorld(), Origin, Params, this);
	if (GetNetMode() != NM_DedicatedServer)
	{
		WDExplosion::ShakeLocalViews(GetWorld(), Origin, Params);
		UGameplayStatics::SpawnEmitterAtLocation(this, DetonationEffect, Origin, FRotator::ZeroRotator, FVector(DetonationEffectScale));
		UGameplayStatics::PlaySoundAtLocation(this, DetonationSound, Origin);
	}
}

void AWDBomb::Drop(const FVector& Location)
{
	const AActor* Dropper = Carrier;
	LastDropper = Dropper;
	DropTime = GetWorld()->GetTimeSeconds();
	ReleaseCarrier();
	State = EWDBombState::Dropped;
	SetActorLocationAndRotation(FindGround(Location, Dropper), FRotator::ZeroRotator);
	SetActorHiddenInGame(false);
	PickupArea->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	NotifyChanged();
}

void AWDBomb::ReleaseCarrier()
{
	if (Carrier)
	{
		Carrier->OnDestroyed.RemoveDynamic(this, &ThisClass::OnCarrierDestroyed);
		Carrier->GetEquipment()->RemoveWeapon(EWDWeaponSlot::Bomb);
		Carrier = nullptr;
	}
	DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
}

FVector AWDBomb::FindGround(const FVector& Location, const AActor* Ignored) const
{
	FCollisionQueryParams Params(SCENE_QUERY_STAT(WDBombGround), false, this);
	if (Ignored)
	{
		Params.AddIgnoredActor(Ignored);
	}
	FHitResult Hit;
	if (GetWorld()->LineTraceSingleByChannel(Hit, Location, Location - FVector(0.f, 0.f, 10000.f), ECC_Visibility, Params))
	{
		return Hit.ImpactPoint;
	}
	return Location;
}

double AWDBomb::GetServerTime() const
{
	const AGameStateBase* GameState = GetWorld()->GetGameState();
	return GameState ? GameState->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
}

void AWDBomb::NotifyChanged()
{
	OnRep_Changed();
}

void AWDBomb::UpdateWarning()
{
	const bool bWarn = State == EWDBombState::Planted && GetNetMode() != NM_DedicatedServer;
	if (!bWarn)
	{
		GetWorldTimerManager().ClearTimer(BeepTimer);
		EndBlink();
	}
	else if (!GetWorldTimerManager().IsTimerActive(BeepTimer))
	{
		Beep();
	}
}

void AWDBomb::Beep()
{
	if (State != EWDBombState::Planted)
	{
		return;
	}

	BeepAudio->Play();
	BlinkLight->SetVisibility(true);
	GetWorldTimerManager().SetTimer(BlinkTimer, this, &ThisClass::EndBlink, FMath::Max(BlinkTime, KINDA_SMALL_NUMBER), false);

	// Quicker as the fuse burns down, and quickest once a defuse could no longer finish in time
	const float Remaining = static_cast<float>(DetonateTime - GetServerTime());
	const float Interval = Remaining <= DefuseTime
		? LastBeepInterval
		: FMath::GetMappedRangeValueClamped(FVector2D(FuseTime, DefuseTime), BeepInterval, Remaining);
	GetWorldTimerManager().SetTimer(BeepTimer, this, &ThisClass::Beep, FMath::Max(Interval, 0.05f), false);
}

void AWDBomb::EndBlink()
{
	BlinkLight->SetVisibility(false);
}

void AWDBomb::OnRep_Changed()
{
	UpdateWarning();

	AWDGameState* WDGameState = GetWorld()->GetGameState<AWDGameState>();
	if (WDGameState && WDGameState->GetBomb() == this)
	{
		WDGameState->OnBombChanged.Broadcast(WDGameState);
	}
}

void AWDBomb::OnPickupOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp,
	int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	AWDCharacter* Character = Cast<AWDCharacter>(OtherActor);
	constexpr double DropperGrace = 1.5;
	const bool bJustDropped = Character == LastDropper.Get() && GetWorld()->GetTimeSeconds() - DropTime < DropperGrace;
	if (HasAuthority() && State == EWDBombState::Dropped && Character && !bJustDropped && CanAct(*Character, true))
	{
		GiveTo(*Character);
	}
}

void AWDBomb::OnCarrierDestroyed(AActor* DestroyedActor)
{
	if (State == EWDBombState::Carried && DestroyedActor && DestroyedActor == Carrier)
	{
		Drop(DestroyedActor->GetActorLocation());
	}
}

#undef LOCTEXT_NAMESPACE

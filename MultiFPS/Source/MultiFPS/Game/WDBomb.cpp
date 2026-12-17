// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/WDBomb.h"
#include "Character/WDCharacter.h"
#include "Components/AudioComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Game/WDAssetPreloadSubsystem.h"
#include "Game/WDBombBlast.h"
#include "Game/WDBombSite.h"
#include "Game/WDGameMode.h"
#include "Game/WDGameState.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"
#include "Player/WDPlayerState.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"
#include "Weapon/WDBombWeapon.h"
#include "Weapon/WDEquipmentComponent.h"
#include "Weapon/WDExplosion.h"
#include "WDPingSubsystem.h"

#define LOCTEXT_NAMESPACE "WDBomb"

AWDBomb::AWDBomb()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	// 폭탄이 어디 있든 모두가 본다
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

	// 폭파 장약 모델(SourceArt/Bomb): 밑면 가운데가 원점이라 바닥에 그대로 놓인다
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(PickupArea);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> ChargeMesh(TEXT("/Game/Blueprints/Game/SM_DemolitionCharge.SM_DemolitionCharge"));
	if (ChargeMesh.Succeeded())
	{
		Mesh->SetStaticMesh(ChargeMesh.Object);
	}

	BlinkLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("BlinkLight"));
	BlinkLight->SetupAttachment(Mesh);
	// 손잡이 위 표시등 바로 위(cm)
	BlinkLight->SetRelativeLocation(FVector(0.f, 0.f, 20.f));
	BlinkLight->SetLightColor(FLinearColor(1.f, 0.05f, 0.02f));
	BlinkLight->SetIntensity(8000.f);
	BlinkLight->SetAttenuationRadius(350.f);
	BlinkLight->SetCastShadows(false);
	BlinkLight->SetVisibility(false);

	// 지점과 그 진입로 전체에서 들리고 거리에 따라 작아진다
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

	// 설치 · 해체 소리는 지점 근처에서만(비프음보다 가깝게): 소리로 상대의 설치 · 해체를 알아챈다
	ActionAudio = CreateDefaultSubobject<UAudioComponent>(TEXT("ActionAudio"));
	ActionAudio->SetupAttachment(PickupArea);
	ActionAudio->bAutoActivate = false;
	ActionAudio->bOverrideAttenuation = true;
	ActionAudio->AttenuationOverrides.bAttenuate = true;
	ActionAudio->AttenuationOverrides.bSpatialize = true;
	ActionAudio->AttenuationOverrides.AttenuationShapeExtents = FVector(600.f, 0.f, 0.f);
	ActionAudio->AttenuationOverrides.FalloffDistance = 2400.f;
	static ConstructorHelpers::FObjectFinder<USoundBase> PlantLoop(TEXT("/Game/Audio/Bomb/S_Bomb_Plant_Loop.S_Bomb_Plant_Loop"));
	if (PlantLoop.Succeeded())
	{
		PlantSound = PlantLoop.Object;
	}
	static ConstructorHelpers::FObjectFinder<USoundBase> DefuseLoop(TEXT("/Game/Audio/Bomb/S_Bomb_Defuse_Loop.S_Bomb_Defuse_Loop"));
	if (DefuseLoop.Succeeded())
	{
		DefuseSound = DefuseLoop.Object;
	}
	static ConstructorHelpers::FObjectFinder<USoundBase> PlantDone(TEXT("/Game/Audio/Bomb/S_Bomb_PlantDone.S_Bomb_PlantDone"));
	if (PlantDone.Succeeded())
	{
		PlantedSound = PlantDone.Object;
	}
	static ConstructorHelpers::FObjectFinder<USoundBase> Pickup(TEXT("/Game/Audio/Bomb/S_Bomb_Pickup.S_Bomb_Pickup"));
	if (Pickup.Succeeded())
	{
		PickupSound = Pickup.Object;
	}
	static ConstructorHelpers::FObjectFinder<USoundBase> Dropped(TEXT("/Game/Audio/Bomb/S_Bomb_Drop.S_Bomb_Drop"));
	if (Dropped.Succeeded())
	{
		DropSound = Dropped.Object;
	}

	BlastClass = AWDBombBlast::StaticClass();

	DisplayName = LOCTEXT("Bomb", "Bomb");
	CarriedWeaponClass = AWDBombWeapon::StaticClass();
}

EWDPingKind AWDBomb::GetPingKind(FGenericTeamId PingerTeam) const
{
	return Carrier ? EWDPingKind::Location : EWDPingKind::Objective;
}

void AWDBomb::BeginPlay()
{
	Super::BeginPlay();

	// 줍는 순간 HUD가 폭탄 칸 아이콘을 쓴다. 다음 라운드 폭탄이 새 액터여도 월드가 붙잡고 있다
	TArray<FSoftObjectPath> Paths;
	UWDAssetPreloadSubsystem::AddWeaponAssets(CarriedWeaponClass, Paths);
	UWDAssetPreloadSubsystem::Preload(this, MoveTemp(Paths));

	UWDPingSubsystem* Pings = GetWorld()->GetSubsystem<UWDPingSubsystem>();
	if (HasAuthority() && Pings)
	{
		Pings->RegisterSnapTarget(this);
	}
}

void AWDBomb::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWDPingSubsystem* Pings = GetWorld()->GetSubsystem<UWDPingSubsystem>())
	{
		Pings->UnregisterSnapTarget(this);
	}
	// 새 라운드의 폭탄이 이 폭탄을 대체한다. 든 사람은 새 것만 가진다
	if (HasAuthority())
	{
		ReleaseCarrier();
	}
	if (AWDCharacter* Shown = ShownActionCharacter.Get())
	{
		Shown->SetBombAction(EWDBombAction::None);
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
	// 더 일찍 시작한 것처럼 잡아 진행도가 StartFraction부터 이어지게 한다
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
		&& (WDGameState->IsPractice() || WDGameState->IsAttacking(WDPlayerState->GetTeamIndex()) == bAttacker);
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
	const FTransform PlantTransform = FindPlantTransform(InPlanter);
	SetActorLocationAndRotation(PlantTransform.GetLocation(), PlantTransform.GetRotation());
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

	// 라운드 결정이 먼저다. 폭발로 죽은 사람이 결과를 바꾸지 못하게 한다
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
		if (AWDBombBlast* Blast = BlastClass ? GetWorld()->SpawnActor<AWDBombBlast>(BlastClass, Origin, FRotator::ZeroRotator) : nullptr)
		{
			Blast->Detonate(ExplosionRadius);
		}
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

FTransform AWDBomb::FindPlantTransform(const AWDCharacter& InPlanter) const
{
	return FTransform(FRotator(0.f, InPlanter.GetActorRotation().Yaw, 0.f), FindGround(FindPlantSpot(InPlanter), &InPlanter));
}

FVector AWDBomb::FindPlantSpot(const AWDCharacter& InPlanter) const
{
	// 무릎 꿇은 손이 놓는 자리(몸 앞 PlantForward)에 둔다. 벽 앞이면 벽에서 조금 띄워, 발밑이 아니라 손 앞에 생기게
	const FVector Start = InPlanter.GetActorLocation();
	const FVector Forward = FRotator(0.f, InPlanter.GetActorRotation().Yaw, 0.f).Vector();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(WDBombPlantSpot), false, this);
	Params.AddIgnoredActor(&InPlanter);
	constexpr float WallGap = 15.f;
	FHitResult Hit;
	const float Distance = GetWorld()->LineTraceSingleByChannel(Hit, Start, Start + Forward * (PlantForward + WallGap), ECC_Visibility, Params)
		? FMath::Max(Hit.Distance - WallGap, 0.f) : PlantForward;
	return Start + Forward * Distance;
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

void AWDBomb::UpdateActionCharacter()
{
	// 설치는 든 폭탄으로, 해체는 놓인 폭탄에 한다. 설치가 끝나 Planted가 되는 순간엔 ActionCharacter가 이미 비어 있다
	const EWDBombAction Action = !ActionCharacter ? EWDBombAction::None
		: State == EWDBombState::Planted ? EWDBombAction::Defuse : EWDBombAction::Plant;
	AWDCharacter* Previous = ShownActionCharacter.Get();
	if (Previous && Previous != ActionCharacter)
	{
		Previous->SetBombAction(EWDBombAction::None);
	}
	ShownActionCharacter = ActionCharacter;
	if (ActionCharacter)
	{
		ActionCharacter->SetBombAction(Action);
	}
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

	// 도화선이 탈수록 빨라지고, 해체가 더 이상 끝날 수 없게 되면 가장 빠르다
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

void AWDBomb::UpdateActionSound()
{
	USoundBase* Wanted = nullptr;
	if (ActionCharacter && GetNetMode() != NM_DedicatedServer)
	{
		Wanted = State == EWDBombState::Planted ? DefuseSound : PlantSound;
	}
	if (!Wanted)
	{
		ActionAudio->Stop();
		return;
	}
	if (ActionAudio->GetSound() != Wanted || !ActionAudio->IsPlaying())
	{
		ActionAudio->SetSound(Wanted);
		ActionAudio->Play();
	}
}

void AWDBomb::OnRep_Changed()
{
	UpdateWarning();
	UpdateActionSound();
	UpdateActionCharacter();
	PlayStateSounds();

	AWDGameState* WDGameState = GetWorld()->GetGameState<AWDGameState>();
	if (WDGameState && WDGameState->GetBomb() == this)
	{
		WDGameState->OnBombChanged.Broadcast(WDGameState);
	}
}

void AWDBomb::PlayStateSounds()
{
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	const EWDBombState Previous = ShownState;
	const bool bAnnounce = bSeenState && Previous != State;
	bSeenState = true;
	ShownState = State;
	if (!bAnnounce)
	{
		return;
	}
	USoundBase* Sound = nullptr;
	FVector Where = GetActorLocation();
	if (State == EWDBombState::Planted)
	{
		Sound = PlantedSound;
	}
	else if (State == EWDBombState::Dropped && Previous == EWDBombState::Carried)
	{
		Sound = DropSound;
	}
	else if (State == EWDBombState::Carried && Previous == EWDBombState::Dropped)
	{
		Sound = PickupSound;
		if (Carrier)
		{
			Where = Carrier->GetActorLocation();
		}
	}
	if (Sound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, Sound, Where);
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

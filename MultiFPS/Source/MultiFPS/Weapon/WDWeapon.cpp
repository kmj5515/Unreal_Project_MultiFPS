// Copyright Epic Games, Inc. All Rights Reserved.

#include "Weapon/WDWeapon.h"
#include "Character/WDCharacter.h"
#include "Character/WDFirstPersonAnimComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Particles/ParticleSystemComponent.h"
#include "Net/UnrealNetwork.h"
#include "GameFramework/GameStateBase.h"
#include "Player/WDPlayerState.h"
#include "TimerManager.h"
#include "Weapon/WDEquipmentComponent.h"
#include "Weapon/WDShellCasing.h"
#include "Weapon/WDWeaponAbilities.h"

namespace WDWeapon
{
	// Bullets that arrive at the server closer together than this fraction of the fire interval are rejected
	constexpr float ServerFireIntervalTolerance = 0.5f;
}

AWDWeapon::AWDWeapon()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	SetCanBeDamaged(false);

	FireAbility = UWDGameplayAbility_FireWeapon::StaticClass();

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	// Weapon meshes point along +Y with the grip at the origin; turned so the barrel points along +X
	const FRotator MeshRotation(0.f, -90.f, 0.f);

	FirstPersonMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("FirstPersonMesh"));
	FirstPersonMesh->SetupAttachment(RootComponent);
	FirstPersonMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FirstPersonMesh->SetOnlyOwnerSee(true);
	FirstPersonMesh->CastShadow = false;
	// Held low and to the right of the view
	FirstPersonMesh->SetRelativeLocationAndRotation(FVector(20.f, 10.f, -26.f), MeshRotation);

	ThirdPersonMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("ThirdPersonMesh"));
	ThirdPersonMesh->SetupAttachment(RootComponent);
	ThirdPersonMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ThirdPersonMesh->SetOwnerNoSee(true);
	ThirdPersonMesh->SetRelativeRotation(MeshRotation);
}

void AWDWeapon::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME_CONDITION(AWDWeapon, Ammo, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(AWDWeapon, ReserveAmmo, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(AWDWeapon, RefundPrice, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(AWDWeapon, RechargeEndTime, COND_OwnerOnly);
}

void AWDWeapon::SetPurchase(int32 Price, TSubclassOf<AWDWeapon> Replaced)
{
	RefundPrice = FMath::Max(Price, 0);
	ReplacedClass = RefundPrice > 0 ? Replaced : nullptr;
	OnRep_RefundPrice();
}

void AWDWeapon::OnRep_RefundPrice()
{
	if (const AWDCharacter* Character = Cast<AWDCharacter>(GetOwner()))
	{
		Character->GetEquipment()->OnWeaponsChanged.Broadcast();
	}
}

void AWDWeapon::BeginPlay()
{
	Super::BeginPlay();

	if (HasAuthority())
	{
		Ammo = MagazineSize;
		ReserveAmmo = StartingReserveAmmo;
	}
}

void AWDWeapon::AttachToCharacter(AWDCharacter* Character)
{
	AttachToComponent(Character->GetFirstPersonRig(), FAttachmentTransformRules::SnapToTargetNotIncludingScale);

	// Other players see it in the body's right hand. The hand socket is set up for meshes that face +Y with the grip
	// at the origin, as these do.
	ThirdPersonMesh->AttachToComponent(Character->GetMesh(), FAttachmentTransformRules::SnapToTargetNotIncludingScale, TEXT("Weapon"));
}

void AWDWeapon::SetEquipped(bool bEquipped)
{
	const bool bWasEquipped = FirstPersonMesh->IsVisible();
	FirstPersonMesh->SetVisibility(bEquipped, true);
	ThirdPersonMesh->SetVisibility(bEquipped, true);
	if (bEquipped && !bWasEquipped)
	{
		LastEquipTime = GetWorld()->GetTimeSeconds();
	}

	if (bEquipped && !bWasEquipped && EquipSound && GetNetMode() != NM_DedicatedServer)
	{
		UGameplayStatics::SpawnSoundAttached(EquipSound, GetVisibleMesh());
	}
}

float AWDWeapon::GetDamageAtRange(float Distance) const
{
	const float Falloff = DamageFalloffEnd > DamageFalloffStart
		? FMath::Clamp((Distance - DamageFalloffStart) / (DamageFalloffEnd - DamageFalloffStart), 0.f, 1.f)
		: (Distance > DamageFalloffStart ? 1.f : 0.f);
	return Damage * FMath::Lerp(1.f, MinRangeDamageScale, Falloff);
}

float AWDWeapon::GetPenetrationDamageScale(float Thickness) const
{
	if (Thickness <= 0.f)
	{
		return 1.f;
	}
	if (Thickness > PenetrationDepth)
	{
		return 0.f;
	}
	return FMath::Lerp(1.f, PenetratedDamageScale, Thickness / PenetrationDepth);
}

bool AWDWeapon::CanFire(double Now, bool bServerCheck) const
{
	if (bUsesAmmo && Ammo <= 0)
	{
		return false;
	}

	const float RequiredInterval = GetFireInterval() * (bServerCheck ? WDWeapon::ServerFireIntervalTolerance : 1.f);
	return LastFireTime < 0.0 || Now - LastFireTime >= RequiredInterval;
}

void AWDWeapon::RecordShot(double Now)
{
	SpreadBloomAtLastShot = FMath::Min(GetSpreadBloom(Now) + SpreadPerShot, MaxSpreadBloom);
	SprayShotIndex = LastFireTime >= 0.0 && Now - LastFireTime <= SprayResetTime ? SprayShotIndex + 1 : 0;
	LastFireTime = Now;
	if (bUsesAmmo)
	{
		Ammo = FMath::Max(Ammo - 1, 0);
	}
	if (HasAuthority())
	{
		// Using the ultimate spends the points that charged it
		const APawn* OwnerPawn = Slot == EWDWeaponSlot::Ultimate ? Cast<APawn>(GetOwner()) : nullptr;
		if (AWDPlayerState* OwnerState = OwnerPawn ? OwnerPawn->GetPlayerState<AWDPlayerState>() : nullptr)
		{
			OwnerState->SetUltimatePoints(0);
		}
		UpdateRecharge();
	}
	OnAmmoChanged.Broadcast(this);
}

void AWDWeapon::SetAmmo(int32 NewAmmo)
{
	Ammo = FMath::Clamp(NewAmmo, 0, MagazineSize);
	if (HasAuthority())
	{
		UpdateRecharge();
	}
	OnAmmoChanged.Broadcast(this);
}

void AWDWeapon::SetRecharge(float Time, int32 UpTo)
{
	RechargeTime = Time;
	RechargeUpTo = FMath::Min(UpTo, MagazineSize);
	UpdateRecharge();
}

void AWDWeapon::UpdateRecharge()
{
	FTimerManager& Timers = GetWorldTimerManager();
	if (RechargeTime <= 0.f || Ammo >= RechargeUpTo)
	{
		Timers.ClearTimer(RechargeTimer);
		RechargeEndTime = 0.0;
		return;
	}
	if (!Timers.IsTimerActive(RechargeTimer))
	{
		Timers.SetTimer(RechargeTimer, this, &ThisClass::FinishRecharge, RechargeTime, false);
		const AGameStateBase* GameState = GetWorld()->GetGameState();
		RechargeEndTime = (GameState ? GameState->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds()) + RechargeTime;
	}
}

void AWDWeapon::FinishRecharge()
{
	// Sets the next one going when still short
	SetAmmo(Ammo + 1);
}

void AWDWeapon::SetReserveAmmo(int32 NewReserveAmmo)
{
	ReserveAmmo = FMath::Max(NewReserveAmmo, 0);
	OnAmmoChanged.Broadcast(this);
}

void AWDWeapon::Reload()
{
	const int32 Loaded = FMath::Min(MagazineSize - Ammo, ReserveAmmo);
	Ammo += Loaded;
	ReserveAmmo -= Loaded;
	OnAmmoChanged.Broadcast(this);
}

float AWDWeapon::GetCurrentSpreadAngle() const
{
	// Spread tightens as the sight comes up
	const AWDCharacter* Character = Cast<AWDCharacter>(GetOwner());
	const UWDFirstPersonAnimComponent* FirstPersonAnim = Character ? Character->GetFirstPersonAnim() : nullptr;
	const float AimAlpha = FirstPersonAnim ? FirstPersonAnim->GetAimAlpha() : (Character && Character->IsAiming() ? 1.f : 0.f);
	float Spread = SpreadAngle + GetSpreadBloom(GetWorld()->GetTimeSeconds());

	// Running and jumping throw shots wide; standing, walking and crouching keep them tight
	if (const UCharacterMovementComponent* Movement = Character ? Character->GetCharacterMovement() : nullptr)
	{
		if (Movement->IsFalling())
		{
			Spread += AirSpreadAngle;
		}
		else
		{
			const float MoveRange = FMath::Max(Movement->MaxWalkSpeed - AccurateMoveSpeed, 1.f);
			Spread += MovingSpreadAngle * FMath::Clamp((Movement->Velocity.Size2D() - AccurateMoveSpeed) / MoveRange, 0.f, 1.f);
			if (Character->bIsCrouched)
			{
				Spread *= CrouchSpreadMultiplier;
			}
		}
	}
	return Spread * FMath::Lerp(1.f, AimSpreadMultiplier, AimAlpha);
}

FVector2D AWDWeapon::GetSprayKick(int32 ShotIndex) const
{
	if (!RecoilPattern.IsEmpty())
	{
		return RecoilPattern[FMath::Clamp(ShotIndex, 0, RecoilPattern.Num() - 1)];
	}
	if (ShotIndex < RecoilClimbShots)
	{
		return FVector2D(RecoilAimPitch, 0.f);
	}

	// Then right, back across to the left and back, a little higher each shot
	const float SwayPhase = static_cast<float>(ShotIndex - RecoilClimbShots) / RecoilSwayShots;
	return FVector2D(RecoilAimPitch * RecoilSwayPitchScale, RecoilAimYaw * FMath::Cos(SwayPhase * UE_TWO_PI));
}

float AWDWeapon::GetSpreadBloom(double Now) const
{
	if (LastFireTime < 0.0)
	{
		return 0.f;
	}
	return FMath::Max(SpreadBloomAtLastShot - SpreadRecoveryRate * static_cast<float>(Now - LastFireTime), 0.f);
}

void AWDWeapon::PlayFireEffects()
{
	LastFireEffectTime = GetWorld()->GetTimeSeconds();
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	USkeletalMeshComponent* Mesh = GetVisibleMesh();
	if (FireAnimation)
	{
		Mesh->PlayAnimation(FireAnimation, false);
	}

	const bool bHasMuzzle = Mesh->DoesSocketExist(MuzzleSocket);
	const FName AttachSocket = bHasMuzzle ? MuzzleSocket : NAME_None;
	if (UParticleSystemComponent* Flash = MuzzleFlash ? UGameplayStatics::SpawnEmitterAttached(MuzzleFlash, Mesh, AttachSocket) : nullptr)
	{
		for (const FName& Emitter : HiddenMuzzleEmitters)
		{
			Flash->SetEmitterEnable(Emitter, false);
		}
	}
	if (FireSound)
	{
		UGameplayStatics::SpawnSoundAttached(FireSound, Mesh, AttachSocket);
	}
	EjectShell(Mesh);
}

void AWDWeapon::PlayImpactEffects(const FHitResult& Hit) const
{
	if (GetNetMode() == NM_DedicatedServer || !Hit.bBlockingHit)
	{
		return;
	}

	// Anything but a character counts as a surface
	const bool bHitCharacter = Hit.GetActor() && Hit.GetActor()->IsA<AWDCharacter>();
	if (UParticleSystem* Effect = bHitCharacter ? ImpactPawnEffect : ImpactEffect)
	{
		UGameplayStatics::SpawnEmitterAtLocation(this, Effect, Hit.ImpactPoint, FRotationMatrix::MakeFromZ(Hit.ImpactNormal).Rotator());
	}
	if (USoundBase* ImpactSound = bHitCharacter ? ImpactPawnSound : ImpactSurfaceSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, ImpactSound, Hit.ImpactPoint);
	}
}

FVector AWDWeapon::GetMuzzleLocation() const
{
	const USkeletalMeshComponent* Mesh = GetVisibleMesh();
	return Mesh->GetSocketLocation(Mesh->DoesSocketExist(MuzzleSocket) ? MuzzleSocket : NAME_None);
}

void AWDWeapon::PlayReloadEffects()
{
	LastReloadEffectTime = GetWorld()->GetTimeSeconds();
	OnReloadStarted.Broadcast(this);
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	USkeletalMeshComponent* Mesh = GetVisibleMesh();
	if (ReloadAnimation)
	{
		Mesh->PlayAnimation(ReloadAnimation, false);
	}
	if (ReloadSound)
	{
		UGameplayStatics::SpawnSoundAttached(ReloadSound, Mesh);
	}
}

void AWDWeapon::MulticastFired_Implementation(const FWDShot& Shot)
{
	if (IsHeldByLocalPlayer())
	{
		return;
	}

	PlayFireEffects();
	if (UWDShotEffects* ShotEffects = GetWorld()->GetSubsystem<UWDShotEffects>())
	{
		ShotEffects->PlayShot(Cast<AWDCharacter>(GetOwner()), this, Shot);
	}
}

void AWDWeapon::MulticastReloaded_Implementation()
{
	if (!IsHeldByLocalPlayer())
	{
		PlayReloadEffects();
	}
}

void AWDWeapon::OnRep_Ammo()
{
	OnAmmoChanged.Broadcast(this);
}

void AWDWeapon::EjectShell(USkeletalMeshComponent* Mesh) const
{
	if (!ShellMesh || !Mesh->DoesSocketExist(ShellEjectSocket))
	{
		return;
	}

	// Leaves along the barrel, so the casing's length follows the weapon
	const FTransform Socket = Mesh->GetSocketTransform(ShellEjectSocket);
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AWDShellCasing* Shell = GetWorld()->SpawnActor<AWDShellCasing>(Socket.GetLocation(), Socket.Rotator(), Params);
	if (!Shell)
	{
		return;
	}

	const FVector Direction = FMath::VRandCone(Socket.TransformVectorNoScale(ShellEjectDirection.GetSafeNormal()), FMath::DegreesToRadians(15.f));
	const FVector HolderVelocity = GetOwner() ? GetOwner()->GetVelocity() : FVector::ZeroVector;
	const FVector Velocity = HolderVelocity + Direction * ShellEjectSpeed * FMath::FRandRange(0.8f, 1.2f);
	// Tumbles end over end, mostly about the weapon's up axis
	const FVector Spin = Socket.TransformVectorNoScale(FVector(FMath::FRandRange(-180.f, 180.f), FMath::FRandRange(-180.f, 180.f), FMath::FRandRange(720.f, 1440.f)));
	Shell->Eject(ShellMesh, Velocity, Spin);
}

USkeletalMeshComponent* AWDWeapon::GetVisibleMesh() const
{
	return IsHeldByLocalPlayer() ? FirstPersonMesh : ThirdPersonMesh;
}

bool AWDWeapon::IsHeldByLocalPlayer() const
{
	const APawn* Holder = Cast<APawn>(GetOwner());
	return Holder && Holder->IsLocallyControlled() && Holder->IsPlayerControlled();
}

// Copyright Epic Games, Inc. All Rights Reserved.

#include "Weapon/WDWeapon.h"
#include "AbilitySystemComponent.h"
#include "AnimationRuntime.h"
#include "Audio/WDVoiceComponent.h"
#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "Character/WDCharacter.h"
#include "Character/WDFirstPersonAnimComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkeletalMeshSocket.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Particles/ParticleSystemComponent.h"
#include "Net/UnrealNetwork.h"
#include "GameFramework/GameStateBase.h"
#include "Game/WDGameState.h"
#include "UObject/ConstructorHelpers.h"
#include "Player/WDPlayerState.h"
#include "TimerManager.h"
#include "Weapon/WDEquipmentComponent.h"
#include "Weapon/WDShellCasing.h"
#include "Weapon/WDWeaponAbilities.h"

namespace WDWeapon
{
	// 발사 간격의 이 비율보다 촘촘하게 서버에 도착한 탄은 거부한다
	constexpr float ServerFireIntervalTolerance = 0.5f;
}

AWDWeapon::AWDWeapon()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	SetCanBeDamaged(false);

	FireAbility = UWDGameplayAbility_FireWeapon::StaticClass();

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	// 무기 메시는 +Y를 향하고 그립이 원점에 있다. 총열이 +X를 향하도록 돌린다
	const FRotator MeshRotation(0.f, -90.f, 0.f);

	FirstPersonMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("FirstPersonMesh"));
	FirstPersonMesh->SetupAttachment(RootComponent);
	FirstPersonMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FirstPersonMesh->SetOnlyOwnerSee(true);
	FirstPersonMesh->CastShadow = false;
	// 시점의 오른쪽 아래에 든다
	FirstPersonMesh->SetRelativeLocationAndRotation(FVector(20.f, 10.f, -26.f), MeshRotation);

	ThirdPersonMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("ThirdPersonMesh"));
	ThirdPersonMesh->SetupAttachment(RootComponent);
	ThirdPersonMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ThirdPersonMesh->SetOwnerNoSee(true);
	ThirdPersonMesh->SetRelativeRotation(MeshRotation);

	// 모든 무기 · 능력 공통 기본값(SourceArt/Sounds/make_sounds.py)
	static ConstructorHelpers::FObjectFinder<USoundBase> DryFire(TEXT("/Game/Audio/Weapons/S_Weapon_DryFire.S_Weapon_DryFire"));
	if (DryFire.Succeeded())
	{
		DryFireSound = DryFire.Object;
	}
	static ConstructorHelpers::FObjectFinder<USoundBase> Ready(TEXT("/Game/Audio/UI/S_Ability_Ready.S_Ability_Ready"));
	if (Ready.Succeeded())
	{
		RechargeReadySound = Ready.Object;
	}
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

	if (UStaticMeshComponent* Held = GetFirstPersonHeldMesh())
	{
		HeldMeshRestTransform = Held->GetRelativeTransform();
		// 손을 펴는 포즈는 대개 쥔 것이 없는 모양이라 숨긴다
		if (FirstPersonHands.bOpenHands && !bShowHeldMeshInOpenHands)
		{
			Held->SetHiddenInGame(true);
		}
	}
}

void AWDWeapon::AttachToCharacter(AWDCharacter* Character)
{
	AttachToComponent(Character->GetFirstPersonRig(), FAttachmentTransformRules::SnapToTargetNotIncludingScale);

	// 다른 플레이어는 몸의 오른손에 든 모습을 본다. 손 소켓은 +Y가 앞인 그립 공간이라
	// 소켓에 붙여 상대 변환이 초기화된 뒤 Grip의 역변환을 넣어 손잡이가 소켓에 오게 한다.
	ThirdPersonMesh->AttachToComponent(Character->GetMesh(), FAttachmentTransformRules::SnapToTargetNotIncludingScale, TEXT("Weapon"));
	ThirdPersonMesh->SetRelativeTransform(Grip.Inverse());
}

FTransform AWDWeapon::GetLeftHandGrip(const USkeletalMeshComponent& Mesh) const
{
	static const FName LeftHandGripSocketName(TEXT("LeftHandGrip"));
	const USkeletalMesh* Asset = Mesh.GetSkeletalMeshAsset();
	const USkeletalMeshSocket* Socket = Asset ? Asset->FindSocket(LeftHandGripSocketName) : nullptr;
	if (!Socket)
	{
		return FTransform(LeftHandGripLocation);
	}

	// 소켓은 본 기준이라, 기준 자세의 본 변환으로 메시 공간에 옮긴 뒤 그립 공간으로 바꾼다
	const FReferenceSkeleton& RefSkeleton = Asset->GetRefSkeleton();
	const int32 BoneIndex = RefSkeleton.FindBoneIndex(Socket->BoneName);
	const FTransform Bone = BoneIndex == INDEX_NONE ? FTransform::Identity : FAnimationRuntime::GetComponentSpaceTransformRefPose(RefSkeleton, BoneIndex);
	const FTransform& MeshGrip = &Mesh == FirstPersonMesh.Get() ? GetFirstPersonGrip() : Grip;
	return Socket->GetSocketLocalTransform() * Bone * MeshGrip.Inverse();
}

FVector AWDWeapon::GetSightLocation() const
{
	static const FName SightSocketName(TEXT("Sight"));
	const USkeletalMesh* Asset = FirstPersonMesh ? FirstPersonMesh->GetSkeletalMeshAsset() : nullptr;
	const USkeletalMeshSocket* Socket = Asset ? Asset->FindSocket(SightSocketName) : nullptr;
	if (!Socket)
	{
		return SightLocation;
	}

	// 무기 루트가 리그 원점에 붙으므로 메시의 상대 변환까지 곱하면 리그 기준이 된다
	const FReferenceSkeleton& RefSkeleton = Asset->GetRefSkeleton();
	const int32 BoneIndex = RefSkeleton.FindBoneIndex(Socket->BoneName);
	const FTransform Bone = BoneIndex == INDEX_NONE ? FTransform::Identity : FAnimationRuntime::GetComponentSpaceTransformRefPose(RefSkeleton, BoneIndex);
	return (Socket->GetSocketLocalTransform() * Bone * FirstPersonMesh->GetRelativeTransform()).GetLocation();
}

void AWDWeapon::SetEquipped(bool bEquipped)
{
	const bool bWasEquipped = bMeshesEquipped && FirstPersonMesh->IsVisible();
	bMeshesEquipped = bEquipped;
	ApplyMeshVisibility();
	PlaceHeldMesh(bEquipped);
	RefreshMeshTicks();
	if (bEquipped && !bWasEquipped)
	{
		LastEquipTime = GetWorld()->GetTimeSeconds();
	}

	if (bEquipped && !bWasEquipped && EquipSound && GetNetMode() != NM_DedicatedServer)
	{
		UGameplayStatics::SpawnSoundAttached(EquipSound, GetVisibleMesh());
	}
}

void AWDWeapon::PlaceHeldMesh(bool bEquipped)
{
	UStaticMeshComponent* Held = GetFirstPersonHeldMesh();
	if (!Held || !FirstPersonHands.bOpenHands || !bShowHeldMeshInOpenHands)
	{
		return;
	}
	// 손은 팔 메시 공간에 놓이므로(FWDFirstPersonHandPose) 메시도 팔 메시에 붙인다
	const AWDCharacter* Holder = Cast<AWDCharacter>(GetOwner());
	USkeletalMeshComponent* Arms = Holder ? Holder->GetFirstPersonMesh() : nullptr;
	if (bEquipped && Arms)
	{
		const FVector Between(0.f, FirstPersonHands.RightHandLocation.Y, FirstPersonHands.RightHandLocation.Z);
		Held->AttachToComponent(Arms, FAttachmentTransformRules::KeepRelativeTransform);
		Held->SetRelativeTransform(FTransform(OpenHandsHeldRotation, Between + OpenHandsHeldOffset, FVector(OpenHandsHeldScale)));
		Held->SetVisibility(!bHiddenForAction);
	}
	else if (Held->GetAttachParent() != FirstPersonMesh)
	{
		Held->AttachToComponent(FirstPersonMesh, FAttachmentTransformRules::KeepRelativeTransform);
		Held->SetRelativeTransform(HeldMeshRestTransform);
		Held->SetVisibility(FirstPersonMesh->IsVisible());
	}
}

void AWDWeapon::SetHiddenForAction(bool bHide)
{
	bHiddenForAction = bHide;
	ApplyMeshVisibility();
}

void AWDWeapon::HandleBombActionChanged(EWDBombAction Action)
{
	SetHiddenForAction(Action == EWDBombAction::Defuse);
}

void AWDWeapon::ApplyMeshVisibility()
{
	const bool bVisible = bMeshesEquipped && !bHiddenForAction;
	FirstPersonMesh->SetVisibility(bVisible, true);
	// 두 손 사이에 받쳐 든 메시는 무기 메시 밑을 벗어나 있어 따로 맞춘다
	if (UStaticMeshComponent* Held = GetFirstPersonHeldMesh(); Held && Held->GetAttachParent() != FirstPersonMesh)
	{
		Held->SetVisibility(bVisible);
	}
	ThirdPersonMesh->SetVisibility(bVisible, true);
}

bool AWDWeapon::HandleAltInput(AWDCharacter& User)
{
	UAbilitySystemComponent* AbilitySystem = User.GetAbilitySystemComponent();
	if (!AltFireAbility || !AbilitySystem)
	{
		return false;
	}
	AbilitySystem->TryActivateAbilityByClass(AltFireAbility);
	return true;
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

	const float RequiredInterval = LastShotInterval * (bServerCheck ? WDWeapon::ServerFireIntervalTolerance : 1.f);
	return LastFireTime < 0.0 || Now - LastFireTime >= RequiredInterval;
}

bool AWDWeapon::IsCyclingBolt(double Now) const
{
	return HasBoltAction() && LastAttack == EWDAttack::Primary && LastFireTime >= 0.0 && (!bUsesAmmo || Ammo > 0)
		&& Now - LastFireTime < BoltStartDelay + BoltCycleTime;
}

float AWDWeapon::GetBoltHandAlpha(double Now) const
{
	if (!HasBoltAction() || LastAttack != EWDAttack::Primary || LastFireEffectTime < 0.0 || (bUsesAmmo && Ammo <= 0))
	{
		return 0.f;
	}
	const float Progress = static_cast<float>(Now - LastFireEffectTime - BoltStartDelay) / BoltCycleTime;
	if (Progress <= 0.f || Progress >= 1.f)
	{
		return 0.f;
	}
	const float Reach = FMath::SmoothStep(0.f, BoltReachFraction, Progress);
	const float Release = 1.f - FMath::SmoothStep(1.f - BoltReleaseFraction, 1.f, Progress);
	return FMath::Min(Reach, Release);
}

float AWDWeapon::GetReloadHandTarget(const USkeletalMeshComponent& Mesh, double Now, FVector& OutGripLocation) const
{
	// 재장전 길이 중 손이 탄창으로 가고(앞) 손잡이 덮개로 돌아오는(뒤) 비율
	constexpr float ReachFraction = 0.1f;
	constexpr float ReleaseFraction = 0.15f;
	if (MagazineBone.IsNone() || !ReloadAnimation || LastReloadEffectTime < 0.0 || LastReloadDuration <= 0.f)
	{
		return 0.f;
	}
	const float Progress = static_cast<float>(Now - LastReloadEffectTime) / LastReloadDuration;
	if (Progress <= 0.f || Progress >= 1.f)
	{
		return 0.f;
	}
	const USkeletalMesh* Asset = Mesh.GetSkeletalMeshAsset();
	const int32 BoneIndex = Asset ? Asset->GetRefSkeleton().FindBoneIndex(MagazineBone) : INDEX_NONE;
	if (BoneIndex == INDEX_NONE)
	{
		return 0.f;
	}

	const FTransform& MeshGrip = &Mesh == FirstPersonMesh.Get() ? GetFirstPersonGrip() : Grip;
	if (bMagazineHidden && MagazineMesh.Get() == &Mesh)
	{
		const FTransform Rest = FAnimationRuntime::GetComponentSpaceTransformRefPose(Asset->GetRefSkeleton(), BoneIndex);
		OutGripLocation = MeshGrip.InverseTransformPosition(Rest.GetLocation()) + MagazineHandOffset - FVector(0.f, 0.f, MagazineFetchDrop);
	}
	else
	{
		OutGripLocation = MeshGrip.InverseTransformPosition(Mesh.GetSocketTransform(MagazineBone, RTS_Component).GetLocation()) + MagazineHandOffset;
	}
	return FMath::SmoothStep(0.f, ReachFraction, Progress) * (1.f - FMath::SmoothStep(1.f - ReleaseFraction, 1.f, Progress));
}

void AWDWeapon::MeasureMagazineToggles()
{
	bMagazineTimesMeasured = true;
	MagazineToggleTimes.Reset();
	const USkeleton* Skeleton = ReloadAnimation ? ReloadAnimation->GetSkeleton() : nullptr;
	const int32 BoneIndex = Skeleton && !MagazineBone.IsNone() ? Skeleton->GetReferenceSkeleton().FindBoneIndex(MagazineBone) : INDEX_NONE;
	if (BoneIndex == INDEX_NONE)
	{
		return;
	}

	// 30분의 1초 간격으로 뼈 위치를 첫 프레임과 비교한다. 애니메이션마다 한 번이라 비용은 무시할 만하다
	constexpr double SampleInterval = 1.0 / 30.0;
	const double Length = ReloadAnimation->GetPlayLength();
	const auto SampleLocation = [this, BoneIndex](double Time)
	{
		FTransform Bone;
		ReloadAnimation->GetBoneTransform(Bone, FSkeletonPoseBoneIndex(BoneIndex), FAnimExtractContext(Time), false);
		return Bone.GetLocation();
	};
	const FVector Rest = SampleLocation(0.0);
	bool bWasFar = false;
	for (double Time = SampleInterval; Time < Length; Time += SampleInterval)
	{
		const bool bFar = FVector::Dist(SampleLocation(Time), Rest) > MagazineHideDistance;
		if (bFar != bWasFar)
		{
			MagazineToggleTimes.Add(static_cast<float>(Time));
			bWasFar = bFar;
		}
	}
	if (bWasFar)
	{
		MagazineToggleTimes.Add(static_cast<float>(Length));
	}
}

void AWDWeapon::ScheduleMagazineToggle()
{
	if (!MagazineToggleTimes.IsValidIndex(NextMagazineToggle) || LastReloadDuration <= 0.f)
	{
		return;
	}
	// 애니메이션은 ReloadTime / LastReloadDuration 배속으로 돈다(PlayReloadEffects)
	const float Rate = ReloadTime / LastReloadDuration;
	const float Elapsed = static_cast<float>(GetWorld()->GetTimeSeconds() - LastReloadEffectTime);
	const float Delay = MagazineToggleTimes[NextMagazineToggle] / Rate - Elapsed;
	GetWorldTimerManager().SetTimer(MagazineToggleTimer, this, &ThisClass::HandleMagazineToggle, FMath::Max(Delay, 0.001f), false);
}

void AWDWeapon::HandleMagazineToggle()
{
	// 짝수 번째는 멀어지는 순간, 홀수 번째는 돌아오는 순간
	SetMagazineHidden(NextMagazineToggle % 2 == 0);
	++NextMagazineToggle;
	ScheduleMagazineToggle();
}

void AWDWeapon::SetMagazineHidden(bool bHide)
{
	bMagazineHidden = bHide;
	if (USkeletalMeshComponent* Mesh = MagazineMesh.Get())
	{
		if (bHide)
		{
			Mesh->HideBoneByName(MagazineBone, PBO_None);
		}
		else
		{
			Mesh->UnHideBoneByName(MagazineBone);
		}
	}
}

void AWDWeapon::RecordShot(double Now, EWDAttack Attack)
{
	LastAttack = Attack;
	LastShotInterval = Attack == EWDAttack::Alt ? AltAttack.Recovery : GetFireInterval();
	if (Attack == EWDAttack::Primary && HasBoltAction())
	{
		LastShotInterval = FMath::Max(LastShotInterval, BoltStartDelay + BoltCycleTime);
	}
	SpreadBloomAtLastShot = FMath::Min(GetSpreadBloom(Now) + SpreadPerShot, MaxSpreadBloom);
	SprayShotIndex = LastFireTime >= 0.0 && Now - LastFireTime <= SprayResetTime ? SprayShotIndex + 1 : 0;
	LastFireTime = Now;
	if (bUsesAmmo)
	{
		Ammo = FMath::Max(Ammo - 1, 0);
	}
	if (HasAuthority())
	{
		// 궁극기를 쓰면 그것을 충전한 포인트를 소모한다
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
	// 아직 부족하면 다음 충전을 시작한다
	SetAmmo(Ammo + 1);
	// 리슨 서버 · 스탠드얼론의 로컬 플레이어는 OnRep_Ammo를 받지 않는다
	if (IsHeldByLocalPlayer())
	{
		PlayRechargeReady();
	}
}

void AWDWeapon::PlayRechargeReady() const
{
	const AWDGameState* WDGameState = GetWorld()->GetGameState<AWDGameState>();
	if (!RechargeReadySound || GetNetMode() == NM_DedicatedServer || (WDGameState && WDGameState->GetRound().Phase == EWDRoundPhase::Buy))
	{
		return;
	}
	UGameplayStatics::PlaySound2D(this, RechargeReadySound);
}

void AWDWeapon::PlayDryFire() const
{
	if (DryFireSound && WDWeaponSlots::IsArmament(Slot) && IsHeldByLocalPlayer())
	{
		UGameplayStatics::SpawnSoundAttached(DryFireSound, GetVisibleMesh());
	}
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

float AWDWeapon::GetAimFieldOfView(float BaseFieldOfView) const
{
	if (!HasScope())
	{
		return AimFOV;
	}
	const float HalfTangent = FMath::Tan(FMath::DegreesToRadians(BaseFieldOfView * 0.5f)) / ScopeZoom;
	return FMath::RadiansToDegrees(2.f * FMath::Atan(HalfTangent));
}

float AWDWeapon::GetCurrentSpreadAngle() const
{
	// 조준기를 들수록 산포가 줄어든다
	const AWDCharacter* Character = Cast<AWDCharacter>(GetOwner());
	const UWDFirstPersonAnimComponent* FirstPersonAnim = Character ? Character->GetFirstPersonAnim() : nullptr;
	const float AimAlpha = FirstPersonAnim ? FirstPersonAnim->GetAimAlpha() : (Character && Character->IsAiming() ? 1.f : 0.f);
	float Spread = SpreadAngle + GetSpreadBloom(GetWorld()->GetTimeSeconds());

	// 달리기와 점프는 탄이 크게 퍼지고, 서기 · 걷기 · 앉기는 모인다
	if (const UCharacterMovementComponent* Movement = Character ? Character->GetCharacterMovement() : nullptr)
	{
		if (Movement->IsFalling())
		{
			Spread += AirSpreadAngle;
		}
		else
		{
			// 무거운 무기는 제 최고 속도에서 산포가 가득 찬다
			const float MoveRange = FMath::Max(Movement->MaxWalkSpeed * HeldMoveSpeedScale - AccurateMoveSpeed, 1.f);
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

	// 그다음 오른쪽, 다시 왼쪽으로 가로질러 돌아오며 발마다 조금씩 올라간다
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

void AWDWeapon::PlayFireEffects(EWDAttack Attack)
{
	LastFireEffectTime = GetWorld()->GetTimeSeconds();
	LastAttack = Attack;
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	USkeletalMeshComponent* Mesh = GetVisibleMesh();
	// 마지막 탄이면 노리쇠 대신 재장전한다(사수 머신만 탄 수를 안다)
	const bool bSkipBolt = HasBoltAction() && bUsesAmmo && Ammo <= 0 && IsHeldByLocalPlayer();
	if (FireAnimation && !bSkipBolt)
	{
		Mesh->PlayAnimation(FireAnimation, false);
		Mesh->SetPlayRate(1.f);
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

	// 캐릭터가 아닌 것은 모두 표면으로 본다
	AWDCharacter* HitCharacter = Cast<AWDCharacter>(Hit.GetActor());
	const bool bHitCharacter = HitCharacter != nullptr;
	if (HitCharacter)
	{
		// 피 효과와 같은 판정으로 움찔해 둘이 어긋나 보이지 않는다
		HitCharacter->PlayHitReact(Hit.TraceEnd - Hit.TraceStart, Hit.BoneName);
	}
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

float AWDWeapon::GetReloadTime() const
{
	const AWDCharacter* Character = Cast<AWDCharacter>(GetOwner());
	return ReloadTime * (Character ? Character->GetReloadTimeScale() : 1.f);
}

void AWDWeapon::PlayReloadEffects()
{
	LastReloadEffectTime = GetWorld()->GetTimeSeconds();
	LastReloadDuration = GetReloadTime();
	OnReloadStarted.Broadcast(this);
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	USkeletalMeshComponent* Mesh = GetVisibleMesh();
	if (ReloadAnimation)
	{
		Mesh->PlayAnimation(ReloadAnimation, false);
		Mesh->SetPlayRate(LastReloadDuration > 0.f ? ReloadTime / LastReloadDuration : 1.f);

		// 이전 재장전이 끊겼어도 탄창이 숨은 채 남지 않게 먼저 되돌리고, 이번 재생 시각에 맞춰 다시 예약한다
		GetWorldTimerManager().ClearTimer(MagazineToggleTimer);
		SetMagazineHidden(false);
		if (!bMagazineTimesMeasured)
		{
			MeasureMagazineToggles();
		}
		MagazineMesh = Mesh;
		NextMagazineToggle = 0;
		ScheduleMagazineToggle();
	}
	if (ReloadSound)
	{
		UGameplayStatics::SpawnSoundAttached(ReloadSound, Mesh);
	}
}

void AWDWeapon::MulticastFired_Implementation(const FWDShot& Shot)
{
	if (HasAuthority())
	{
		AWDCharacter* Shooter = Cast<AWDCharacter>(GetOwner());
		if (UWDHighlightRecorder* Recorder = Shooter ? GetWorld()->GetSubsystem<UWDHighlightRecorder>() : nullptr)
		{
			Recorder->RecordShot(*Shooter, *this, Shot);
		}
	}
	// 서버에서 한 번: 사격 · 투척 · 장치 사용이 모두 여기를 지나므로 능력 대사를 여기서 건다
	if (HasAuthority() && WDWeaponSlots::IsAbility(Slot))
	{
		const AWDCharacter* Character = Cast<AWDCharacter>(GetOwner());
		const AWDPlayerState* OwnerState = Character ? Character->GetPlayerState<AWDPlayerState>() : nullptr;
		if (UWDVoiceComponent* Voice = OwnerState ? OwnerState->GetVoice() : nullptr)
		{
			Voice->HandleAbilityUsed(*this);
		}
	}

	if (IsHeldByLocalPlayer())
	{
		return;
	}

	PlayFireEffects(Shot.Attack);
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
	// 충전이 거의 끝날 무렵 탄이 늘었으면 충전이 찬 것(구매는 충전 중이 아니거나 끝나기 한참 전)
	const AGameStateBase* GameStateBase = GetWorld()->GetGameState();
	const double Now = GameStateBase ? GameStateBase->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
	constexpr double ReadyTolerance = 1.0;
	if (Ammo > LastRepAmmo && LastRepRechargeEndTime > 0.0 && Now >= LastRepRechargeEndTime - ReadyTolerance && IsHeldByLocalPlayer())
	{
		PlayRechargeReady();
	}
	LastRepAmmo = Ammo;
	LastRepRechargeEndTime = RechargeEndTime;
	OnAmmoChanged.Broadcast(this);
}

void AWDWeapon::EjectShell(USkeletalMeshComponent* Mesh) const
{
	if (!ShellMesh || !Mesh->DoesSocketExist(ShellEjectSocket))
	{
		return;
	}

	// 총열 방향으로 나가므로 탄피 길이가 무기를 따른다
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
	// 앞뒤로 구르며, 주로 무기의 위쪽 축을 중심으로 돈다
	const FVector Spin = Socket.TransformVectorNoScale(FVector(FMath::FRandRange(-180.f, 180.f), FMath::FRandRange(-180.f, 180.f), FMath::FRandRange(720.f, 1440.f)));
	Shell->Eject(ShellMesh, Velocity, Spin);
}

USkeletalMeshComponent* AWDWeapon::GetVisibleMesh() const
{
	return IsHeldByLocalPlayer() ? FirstPersonMesh : ThirdPersonMesh;
}

void AWDWeapon::RefreshMeshTicks()
{
	// 숨겨도 기본(AlwaysTickPose)은 포즈를 계속 계산한다. 병사마다 무기 액터가 여러 개(칼 · 권총 · 주무기 · 장치 · 폭탄)라
	// 넣어 둔 무기 · 봇의 1인칭 메시가 게임 스레드의 스켈레탈 메시 틱 대부분이었다.
	// 3인칭은 화면 밖에서도 노리쇠 · 재장전 소리(애니메이션 노티파이)가 나야 해서 "그려질 때만"으로 바꾸지 않는다
	ThirdPersonMesh->SetComponentTickEnabled(bMeshesEquipped);
	FirstPersonMesh->SetComponentTickEnabled(bMeshesEquipped && (bAlwaysTickFirstPerson || IsHeldByLocalPlayer()));
}

void AWDWeapon::OnRep_Owner()
{
	Super::OnRep_Owner();
	RefreshMeshTicks();
}

bool AWDWeapon::IsHeldByLocalPlayer() const
{
	const APawn* Holder = Cast<APawn>(GetOwner());
	if (const AWDCharacter* Puppet = Cast<AWDCharacter>(Holder); Puppet && Puppet->IsPuppetFirstPerson())
	{
		// 1인칭으로 보는 모형(하이라이트)도 1인칭 메시에서 연출한다
		return true;
	}
	return Holder && Holder->IsLocallyControlled() && Holder->IsPlayerControlled();
}

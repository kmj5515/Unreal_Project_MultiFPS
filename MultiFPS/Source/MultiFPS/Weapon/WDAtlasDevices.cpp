// Copyright Epic Games, Inc. All Rights Reserved.

#include "Weapon/WDAtlasDevices.h"
#include "Camera/CameraComponent.h"
#include "Character/WDCharacter.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerState.h"
#include "Kismet/GameplayStatics.h"
#include "Weapon/WDFogZone.h"
#include "Weapon/WDSmokeProjectile.h"
#include "Weapon/WDSmokeSubsystem.h"
#include "MultiFPS.h"

namespace WDAtlas
{
	/** 연막 · 지도 지점 아래 바닥을 찾을 때 위아래로 훑는 거리. */
	constexpr float GroundSearch = 3000.f;

	bool FindGround(const UWorld& World, const FVector& Above, float Down, const AActor* Ignored, FVector& OutGround)
	{
		FHitResult Ground;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(WDAtlasGround), false, Ignored);
		if (!World.LineTraceSingleByChannel(Ground, Above, Above - FVector(0.f, 0.f, Down), ECC_Visibility, Params))
		{
			return false;
		}
		OutGround = Ground.Location;
		return true;
	}
}

// ---- 안개 걸음

AWDFogStepDevice::AWDFogStepDevice()
{
	Slot = EWDWeaponSlot::Ability1;
	CastTime = 1.f;
	CastMoveSpeedScale = 0.f;
	UseRecoveryTime = 0.3f;
}

AWDSmokeProjectile* AWDFogStepDevice::FindDestination(const AWDCharacter& User) const
{
	const UWDSmokeSubsystem* Smoke = GetWorld()->GetSubsystem<UWDSmokeSubsystem>();
	const APlayerState* Source = User.GetPlayerState();
	const AWDSmokeProjectile* Here = Smoke && Source ? Smoke->FindCloud(User.GetActorLocation(), Source) : nullptr;
	if (!Here)
	{
		return nullptr;
	}

	FRotator AimRotation = User.GetBaseAimRotation();
	AimRotation.Pitch = FRotator::NormalizeAxis(AimRotation.Pitch);
	const FVector Aim = AimRotation.Vector();
	const FVector Eye = User.GetFirstPersonCamera()->GetComponentLocation();
	float BestCos = FMath::Cos(FMath::DegreesToRadians(TargetConeAngle));
	AWDSmokeProjectile* Best = nullptr;
	for (const TWeakObjectPtr<AWDSmokeProjectile>& Entry : Smoke->GetClouds())
	{
		AWDSmokeProjectile* Cloud = Entry.Get();
		if (!Cloud || Cloud == Here || Cloud->GetSourcePlayer() != Source || Cloud->GetCloudRadius() <= 0.f)
		{
			continue;
		}
		const FVector ToCloud = Cloud->GetCloudCentre() - Eye;
		const float Cos = FVector::DotProduct(Aim, ToCloud.GetSafeNormal());
		if (Cos < BestCos || ToCloud.Size() > Range)
		{
			continue;
		}
		// 벽 너머 연막으로는 못 간다. 연기 자체는 막지 않는다
		FHitResult Blocked;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(WDFogStepAim), false, &User);
		Params.AddIgnoredActor(Cloud);
		if (!GetWorld()->LineTraceSingleByChannel(Blocked, Eye, Cloud->GetCloudCentre(), ECC_Visibility, Params))
		{
			Best = Cloud;
			BestCos = Cos;
		}
	}
	return Best;
}

bool AWDFogStepDevice::FindLanding(const AWDCharacter& User, const AWDSmokeProjectile& Cloud, FVector& OutLocation) const
{
	FVector Ground;
	if (!WDAtlas::FindGround(*GetWorld(), Cloud.GetCloudCentre() + FVector(0.f, 0.f, 100.f), WDAtlas::GroundSearch, &User, Ground))
	{
		return false;
	}
	OutLocation = Ground + FVector(0.f, 0.f, User.GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 5.f);
	return true;
}

bool AWDFogStepDevice::CanUse(const AWDCharacter& User) const
{
	return FindDestination(User) != nullptr;
}

void AWDFogStepDevice::BeginCast(AWDCharacter& User)
{
	CastDestination = FindDestination(User);
	// 시전 시작부터 양쪽 자리에서 보이고 들린다
	if (HasAuthority() && CastDestination.IsValid())
	{
		MulticastStepEffects(User.GetActorLocation(), CastDestination->GetActorLocation());
	}
}

bool AWDFogStepDevice::CanFinishCast(const AWDCharacter& User, bool bAlternate) const
{
	const AWDSmokeProjectile* Cloud = CastDestination.Get();
	return Cloud && Cloud->GetCloudRadius() > 0.f;
}

void AWDFogStepDevice::Use(AWDCharacter& User, bool bAuthority)
{
	AWDSmokeProjectile* Cloud = CastDestination.IsValid() ? CastDestination.Get() : FindDestination(User);
	CastDestination.Reset();
	FVector Landing;
	if (!bAuthority || !Cloud || !FindLanding(User, *Cloud, Landing))
	{
		return;
	}
	const FVector From = User.GetActorLocation();
	// 서버만 옮긴다. 소유 클라이언트는 다음 이동 보정으로 따라온다
	if (User.TeleportTo(Landing, User.GetActorRotation()))
	{
		MulticastStepEffects(From, Landing);
		UE_LOGF(LogMultiFPS, Log, "%ls fog-stepped %.0f m", *User.GetName(), FVector::Dist(From, Landing) / 100.f);
	}
}

void AWDFogStepDevice::MulticastStepEffects_Implementation(FVector_NetQuantize From, FVector_NetQuantize To)
{
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	for (const FVector& Where : { FVector(From), FVector(To) })
	{
		UGameplayStatics::SpawnEmitterAtLocation(this, StepEffect, Where);
		UGameplayStatics::PlaySoundAtLocation(this, StepSound, Where);
	}
}

// ---- 안개 구체

bool AWDFogOrbDevice::UseAtMapTarget(AWDCharacter& User, const FVector2D& Target)
{
	if (!HasAuthority() || !SmokeClass || GetAmmo() <= 0 || !User.CanUseWeapons())
	{
		return false;
	}
	const FVector UserLocation = User.GetActorLocation();
	if (MapRange > 0.f && FVector2D::Distance(FVector2D(UserLocation), Target) > MapRange)
	{
		return false;
	}
	// 지도에는 높이가 없다. 사용자 높이 둘레에서 위에서 아래로 첫 바닥
	FVector Ground;
	if (!WDAtlas::FindGround(*GetWorld(), FVector(Target, UserLocation.Z + WDAtlas::GroundSearch), WDAtlas::GroundSearch * 2.f, &User, Ground))
	{
		return false;
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.Owner = &User;
	SpawnParams.Instigator = &User;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AWDSmokeProjectile* Smoke = GetWorld()->SpawnActor<AWDSmokeProjectile>(SmokeClass, Ground + FVector(0.f, 0.f, 10.f), FRotator::ZeroRotator, SpawnParams);
	if (!Smoke)
	{
		return false;
	}
	Smoke->PlaceCloud();
	SetAmmo(GetAmmo() - 1);
	UE_LOGF(LogMultiFPS, Log, "%ls placed a fog orb at %ls", *User.GetName(), *Ground.ToCompactString());
	return true;
}

// ---- 짙은 안개

bool AWDFogZoneDevice::GetPlacement(const AWDCharacter& User, FVector& OutLocation) const
{
	// 조준점(벽이면 벽 앞) 아래 바닥. 위를 겨눠도 눈높이로 내려 지붕 위에 깔리지 않게 한다
	FVector Aim = TraceAim(User, PlaceRange);
	Aim.Z = FMath::Min(Aim.Z, User.GetPawnViewLocation().Z);
	return WDAtlas::FindGround(*GetWorld(), Aim, PlaceRange, &User, OutLocation);
}

bool AWDFogZoneDevice::CanUse(const AWDCharacter& User) const
{
	FVector Location;
	return ZoneClass && GetPlacement(User, Location);
}

void AWDFogZoneDevice::Use(AWDCharacter& User, bool bAuthority)
{
	FVector Location;
	if (!bAuthority || !ZoneClass || !GetPlacement(User, Location))
	{
		return;
	}
	FActorSpawnParameters SpawnParams;
	SpawnParams.Owner = &User;
	SpawnParams.Instigator = &User;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (AWDFogZone* Zone = GetWorld()->SpawnActor<AWDFogZone>(ZoneClass, Location, FRotator::ZeroRotator, SpawnParams))
	{
		Zone->Init(User.GetGenericTeamId().GetId());
		UE_LOGF(LogMultiFPS, Log, "%ls spread dense fog at %ls", *User.GetName(), *Location.ToCompactString());
	}
}

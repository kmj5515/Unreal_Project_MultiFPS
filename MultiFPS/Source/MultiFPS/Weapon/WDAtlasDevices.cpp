// Copyright Epic Games, Inc. All Rights Reserved.

#include "Weapon/WDAtlasDevices.h"
#include "Character/WDCharacter.h"
#include "Engine/World.h"
#include "Weapon/WDFogZone.h"
#include "Weapon/WDSmokeProjectile.h"
#include "MultiFPS.h"

namespace WDAtlas
{
	/** 지도 지점 아래 바닥을 찾을 때 위아래로 훑는 거리. */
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

// ---- 연막 잠행

AWDSmokeStealthDevice::AWDSmokeStealthDevice()
{
	Slot = EWDWeaponSlot::Ability1;
	UseRecoveryTime = 0.2f;
	bUseAtOnce = true;
}

void AWDSmokeStealthDevice::Use(AWDCharacter& User, bool bAuthority)
{
	// 양쪽에서 시작해 소유 클라이언트의 이동이 서버와 맞는다. 서버 값이 복제되면 그것으로 맞춰진다
	User.StartSmokeStealth(Duration, MoveSpeedScale);
	UE_LOGF(LogMultiFPS, Verbose, "%ls smoke stealth for %.1fs", *User.GetName(), Duration);
}

// ---- 연막 투하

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
	UE_LOGF(LogMultiFPS, Log, "%ls dropped smoke at %ls", *User.GetName(), *Ground.ToCompactString());
	return true;
}

// ---- 전파 방해기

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
		UE_LOGF(LogMultiFPS, Log, "%ls placed a jammer at %ls", *User.GetName(), *Location.ToCompactString());
	}
}

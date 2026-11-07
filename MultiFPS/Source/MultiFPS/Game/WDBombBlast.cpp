// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/WDBombBlast.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Particles/ParticleSystem.h"
#include "Player/WDFlashEffectComponent.h"
#include "Player/WDPlayerController.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

namespace WDBombBlast
{
	// 바닥에 놓인 폭탄 자리에서 빛을 이만큼 올린다(바닥에 붙으면 땅만 비추고 그림자가 길게 뻗음)
	constexpr float LightHeight = 150.f;
	// 엔진 Sphere 지름
	constexpr float SphereSize = 100.f;
	constexpr float GlowRiseTime = 0.05f;
	const FName FadeParameter(TEXT("Fade"));
}

AWDBombBlast::AWDBombBlast()
{
	// 섬광탄과 달리 화면을 하얗게 덮지 않고 주변을 주황으로 물들일 만큼(10m에서 섬광탄 3m보다 어둡게).
	// 빛 판(FlareMaterial)은 기본으로 안 씀: 섬광탄 빛줄기가 군용 폭발답지 않고 불덩이 파티클이 밝은 중심을 이미 그린다
	PeakIntensity = 300000.f;
	LightRadius = 6000.f;
	DecayTime = 0.15f;
	Lifetime = 3.f;
	FlareSize = 900.f;
	FlareForward = 300.f;
	FlareTint = FLinearColor(1.f, 0.55f, 0.22f);
	FlareIntensity = 3.f;
	Light->SetLightColor(FLinearColor(1.f, 0.6f, 0.3f));
	Light->SetSourceRadius(100.f);
	// 연기 · 불꽃 파티클(빛 받는 반투명)까지 비추면 불덩이가 하얗게 날아간다. 벽 · 바닥만 물들인다
	Light->bAffectTranslucentLighting = false;

	Shockwave = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Shockwave"));
	Shockwave->SetupAttachment(Light);
	Shockwave->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Shockwave->SetCastShadow(false);
	Shockwave->SetVisibility(false);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	if (Sphere.Succeeded())
	{
		Shockwave->SetStaticMesh(Sphere.Object);
	}

	// 같은 팩(Realistic Starter VFX Vol2)의 큰 폭발 셋 중 불덩이(B) · 흙먼지와 파편(A) · 남는 연기
	static ConstructorHelpers::FObjectFinder<UParticleSystem> Fireball(TEXT("/Game/Realistic_Starter_VFX_Pack_Vol2/Particles/Explosion/P_Explosion_Big_B.P_Explosion_Big_B"));
	static ConstructorHelpers::FObjectFinder<UParticleSystem> Debris(TEXT("/Game/Realistic_Starter_VFX_Pack_Vol2/Particles/Explosion/P_Explosion_Big_A.P_Explosion_Big_A"));
	static ConstructorHelpers::FObjectFinder<UParticleSystem> Smoke(TEXT("/Game/Realistic_Starter_VFX_Pack_Vol2/Particles/Explosion/P_Explosion_Smoke.P_Explosion_Smoke"));
	for (UParticleSystem* Effect : { Fireball.Object, Debris.Object, Smoke.Object })
	{
		if (Effect)
		{
			Effects.Add(Effect);
		}
	}

	static ConstructorHelpers::FObjectFinder<USoundBase> Bang(TEXT("/Game/MilitaryWeapSilver/Sound/RocketLauncher/Cues/RocketLauncher_Explosion_Cue.RocketLauncher_Explosion_Cue"));
	// 합성음(SourceArt/Sounds/make_sounds.py): 낮은 울림 · 파편
	static ConstructorHelpers::FObjectFinder<USoundBase> Rumble(TEXT("/Game/Audio/Bomb/S_Bomb_Explosion.S_Bomb_Explosion"));
	for (USoundBase* Sound : { Bang.Object, Rumble.Object })
	{
		if (Sound)
		{
			Sounds.Add(Sound);
		}
	}

	// SourceArt/FX/build_bomb_fx.py
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Wave(TEXT("/Game/Materials/Bomb/M_BombShockwave.M_BombShockwave"));
	ShockwaveMaterial = Wave.Object;
}

void AWDBombBlast::Detonate(float Radius)
{
	const FVector Origin = GetActorLocation();
	for (UParticleSystem* Effect : Effects)
	{
		UGameplayStatics::SpawnEmitterAtLocation(this, Effect, Origin, FRotator::ZeroRotator, FVector(EffectScale));
	}
	for (USoundBase* Sound : Sounds)
	{
		UGameplayStatics::PlaySoundAtLocation(this, Sound, Origin);
	}
	DeafenLocalPlayers(Radius);

	SetActorLocation(Origin + FVector(0.f, 0.f, WDBombBlast::LightHeight));
	ShockwaveRadius = Radius * ShockwaveRadiusScale;
	if (ShockwaveMaterial && ShockwaveRadius > 0.f)
	{
		ShockwaveInstance = Shockwave->CreateDynamicMaterialInstance(0, ShockwaveMaterial);
		ShockwaveInstance->SetScalarParameterValue(TEXT("Opacity"), ShockwaveOpacity);
		ShockwaveInstance->SetScalarParameterValue(TEXT("Glow"), ShockwaveGlow);
		ShockwaveInstance->SetScalarParameterValue(TEXT("Distortion"), ShockwaveDistortion);
		Shockwave->SetVisibility(true);
	}
	Init(FlareMaterial);
}

void AWDBombBlast::DeafenLocalPlayers(float Radius) const
{
	const float Range = Radius * DeafenRadiusScale;
	if (Range <= 0.f)
	{
		return;
	}
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		const AWDPlayerController* Controller = Cast<AWDPlayerController>(It->Get());
		if (!Controller || !Controller->IsLocalController() || !Controller->PlayerCameraManager || !Controller->GetFlashEffect())
		{
			continue;
		}
		// 죽어서 관전 중이어도 보고 있는 자리 기준
		const float Strength = 1.f - FVector::Dist(Controller->PlayerCameraManager->GetCameraLocation(), GetActorLocation()) / Range;
		if (Strength > 0.f)
		{
			Controller->GetFlashEffect()->Deafen(DeafenTime * Strength, Strength);
		}
	}
}

float AWDBombBlast::GetLightEnvelope() const
{
	const float Glow = GlowFraction * Flicker * FMath::Min(Age / WDBombBlast::GlowRiseTime, 1.f) * FMath::Exp(-Age / GlowTime);
	const float Burst = GetEnvelope();
	return Burst + Glow * (1.f - Burst);
}

void AWDBombBlast::Tick(float DeltaSeconds)
{
	Flicker = FMath::FRandRange(0.75f, 1.f);
	Super::Tick(DeltaSeconds);
	if (IsActorBeingDestroyed() || !ShockwaveInstance)
	{
		return;
	}
	const float Progress = FMath::Min(Age / ShockwaveTime, 1.f);
	if (Progress >= 1.f)
	{
		Shockwave->SetVisibility(false);
		ShockwaveInstance = nullptr;
		return;
	}
	// 처음에 빠르고 끝에서 느려지는 퍼짐
	const float Radius = ShockwaveRadius * (1.f - FMath::Pow(1.f - Progress, 3.f));
	Shockwave->SetWorldScale3D(FVector(FMath::Max(Radius, 1.f) * 2.f / WDBombBlast::SphereSize));
	ShockwaveInstance->SetScalarParameterValue(WDBombBlast::FadeParameter, FMath::Pow(1.f - Progress, 1.5f));
}

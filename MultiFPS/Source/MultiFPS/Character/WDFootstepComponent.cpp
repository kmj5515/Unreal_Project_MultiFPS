// Copyright Epic Games, Inc. All Rights Reserved.

#include "Character/WDFootstepComponent.h"
#include "Character/WDCharacter.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "Perception/AISense_Hearing.h"
#include "TimerManager.h"
#include "Weapon/WDFogZone.h"
#include "MultiFPS.h"

namespace WDFootsteps
{
	/** 이보다 빠르게 착지하면 이전 이동과 상관없이 한 걸음이다. */
	constexpr float AudibleLandingSpeed = 300.f;
	/** 발밑 표면을 찾을 때 발에서 아래로 재는 거리(cm). 계단 · 경사 끝에서도 닿게 넉넉히. */
	constexpr float SurfaceProbeDepth = 40.f;
	const FName NoiseTag(TEXT("Footstep"));
}

UWDFootstepComponent::UWDFootstepComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UWDFootstepComponent::BeginPlay()
{
	Super::BeginPlay();

	Character = Cast<ACharacter>(GetOwner());
	if (ACharacter* Owner = Character.Get())
	{
		Owner->LandedDelegate.AddUniqueDynamic(this, &ThisClass::HandleLanded);
		GetWorld()->GetTimerManager().SetTimer(SampleTimer, this, &ThisClass::Sample, SampleInterval, true, FMath::FRand() * SampleInterval);
	}
}

void UWDFootstepComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (ACharacter* Owner = Character.Get())
	{
		Owner->LandedDelegate.RemoveDynamic(this, &ThisClass::HandleLanded);
	}
	GetWorld()->GetTimerManager().ClearTimer(SampleTimer);
	Super::EndPlay(EndPlayReason);
}

void UWDFootstepComponent::Sample()
{
	const AWDCharacter* Soldier = Cast<AWDCharacter>(Character.Get());
	const UCharacterMovementComponent* Movement = Soldier ? Soldier->GetCharacterMovement() : nullptr;
	if (!Movement || Soldier->IsDead() || !Movement->IsMovingOnGround())
	{
		Stride = 0.f;
		return;
	}

	// 걷기와 웅크림은 AudibleSpeed 아래이며, 그 속도로 줄이면 보폭을 처음부터 다시 센다
	const float Speed = Soldier->GetVelocity().Size2D();
	if (Speed < AudibleSpeed)
	{
		Stride = 0.f;
		return;
	}
	Stride += Speed * SampleInterval;
	if (Stride >= StrideLength)
	{
		Stride = FMath::Fmod(Stride, StrideLength);
		Step();
	}
}

void UWDFootstepComponent::HandleLanded(const FHitResult& Hit)
{
	// 여기서는 아직 낙하 속도다
	const AWDCharacter* Soldier = Cast<AWDCharacter>(Character.Get());
	if (Soldier && !Soldier->IsDead() && -Soldier->GetVelocity().Z >= WDFootsteps::AudibleLandingSpeed)
	{
		Stride = 0.f;
		Step();
	}
}

void UWDFootstepComponent::Step()
{
	ACharacter* Owner = Character.Get();
	const AWDCharacter* Soldier = Cast<AWDCharacter>(Owner);
	// 연막 잠행 중에는 소리도 봇 청각 소음도 없다
	if (!Owner || (Soldier && Soldier->IsSmokeStealthed()))
	{
		return;
	}
	const FVector Feet = Owner->GetActorLocation() - FVector(0.f, 0.f, Owner->GetSimpleCollisionHalfHeight());
	UE_LOGF(LogMultiFPS, Verbose, "%ls step at %.0f cm/s", *Owner->GetName(), Owner->GetVelocity().Size2D());

	if (Owner->HasAuthority() && NoiseRange > 0.f)
	{
		UAISense_Hearing::ReportNoiseEvent(GetWorld(), Feet, 1.f, Owner, NoiseRange, WDFootsteps::NoiseTag);
	}

	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	// 적의 짙은 안개 안에 있는 로컬 플레이어는 남의 발소리를 못 듣는다
	if (!Owner->IsLocallyControlled())
	{
		const APlayerController* LocalPlayer = GetWorld()->GetFirstPlayerController();
		if (LocalPlayer && UWDFogZoneSubsystem::IsPawnFogged(LocalPlayer->GetPawn()))
		{
			return;
		}
	}
	const TArray<TObjectPtr<USoundBase>>& Choices = FindSounds(Feet);
	if (Choices.IsEmpty())
	{
		return;
	}
	int32 Pick = FMath::RandRange(0, Choices.Num() - 1);
	if (Pick == LastSound && Choices.Num() > 1)
	{
		Pick = (Pick + 1) % Choices.Num();
	}
	LastSound = Pick;
	if (USoundBase* Sound = Choices[Pick])
	{
		const float Scale = Owner->IsLocallyControlled() ? OwnVolume : 1.f;
		UGameplayStatics::PlaySoundAtLocation(this, Sound, Feet, FRotator::ZeroRotator, Scale, FMath::FRandRange(0.92f, 1.08f), 0.f, Attenuation);
	}
}

const TArray<TObjectPtr<USoundBase>>& UWDFootstepComponent::FindSounds(const FVector& Feet) const
{
	if (SurfaceSounds.IsEmpty())
	{
		return Sounds;
	}
	// 탄과 같은 복합 충돌: 메시 구역마다 재질이 달라도 밟은 곳의 것을 쓴다
	FCollisionQueryParams Params(SCENE_QUERY_STAT(WDFootstepSurface), true, GetOwner());
	Params.bReturnPhysicalMaterial = true;
	FHitResult Hit;
	if (!GetWorld()->LineTraceSingleByChannel(Hit, Feet + FVector(0.f, 0.f, 10.f), Feet - FVector(0.f, 0.f, WDFootsteps::SurfaceProbeDepth), ECC_Visibility, Params))
	{
		return Sounds;
	}
	const EPhysicalSurface Surface = UPhysicalMaterial::DetermineSurfaceType(Hit.PhysMaterial.Get());
	const FWDFootstepSounds* Found = SurfaceSounds.Find(Surface);
	UE_LOGF(LogMultiFPS, Verbose, "%ls step on SurfaceType%d (%ls)", *GetNameSafe(GetOwner()), static_cast<int32>(Surface), Found ? TEXT("surface sounds") : TEXT("default sounds"));
	return Found && !Found->Sounds.IsEmpty() ? Found->Sounds : Sounds;
}

#if WITH_EDITOR
void UWDFootstepComponent::SetSurfaceSounds(int32 SurfaceIndex, const TArray<USoundBase*>& InSounds)
{
	if (SurfaceIndex >= 0 && SurfaceIndex < SurfaceType_Max)
	{
		Modify();
		SurfaceSounds.FindOrAdd(static_cast<EPhysicalSurface>(SurfaceIndex)).Sounds = TArray<TObjectPtr<USoundBase>>(InSounds);
	}
}
#endif

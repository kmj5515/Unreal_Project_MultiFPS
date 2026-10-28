// Copyright Epic Games, Inc. All Rights Reserved.

#include "Character/WDFootstepComponent.h"
#include "Character/WDCharacter.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Perception/AISense_Hearing.h"
#include "TimerManager.h"
#include "MultiFPS.h"

namespace WDFootsteps
{
	/** Landing faster than this is a step, however the character moved before. */
	constexpr float AudibleLandingSpeed = 300.f;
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

	// Walking and crouching stay under AudibleSpeed, and the stride starts over when slowing down to them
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
	// Still the falling speed here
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
	if (!Owner)
	{
		return;
	}
	const FVector Feet = Owner->GetActorLocation() - FVector(0.f, 0.f, Owner->GetSimpleCollisionHalfHeight());
	UE_LOGF(LogMultiFPS, Verbose, "%ls step at %.0f cm/s", *Owner->GetName(), Owner->GetVelocity().Size2D());

	if (Owner->HasAuthority() && NoiseRange > 0.f)
	{
		UAISense_Hearing::ReportNoiseEvent(GetWorld(), Feet, 1.f, Owner, NoiseRange, WDFootsteps::NoiseTag);
	}

	if (GetNetMode() == NM_DedicatedServer || Sounds.IsEmpty())
	{
		return;
	}
	int32 Pick = FMath::RandRange(0, Sounds.Num() - 1);
	if (Pick == LastSound && Sounds.Num() > 1)
	{
		Pick = (Pick + 1) % Sounds.Num();
	}
	LastSound = Pick;
	if (USoundBase* Sound = Sounds[Pick])
	{
		const float Scale = Owner->IsLocallyControlled() ? OwnVolume : 1.f;
		UGameplayStatics::PlaySoundAtLocation(this, Sound, Feet, FRotator::ZeroRotator, Scale, FMath::FRandRange(0.92f, 1.08f), 0.f, Attenuation);
	}
}

// Copyright Epic Games, Inc. All Rights Reserved.

#include "Character/WDFootstepComponent.h"
#include "Character/WDCharacter.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Perception/AISense_Hearing.h"
#include "TimerManager.h"
#include "Weapon/WDFogZone.h"
#include "MultiFPS.h"

namespace WDFootsteps
{
	/** 이보다 빠르게 착지하면 이전 이동과 상관없이 한 걸음이다. */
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

	if (GetNetMode() == NM_DedicatedServer || Sounds.IsEmpty())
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

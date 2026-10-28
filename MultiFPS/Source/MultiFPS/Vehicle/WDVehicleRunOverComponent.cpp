// Copyright Epic Games, Inc. All Rights Reserved.

#include "Vehicle/WDVehicleRunOverComponent.h"
#include "AbilitySystem/WDDamageEffect.h"
#include "AbilitySystemGlobals.h"
#include "Character/WDCharacter.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerState.h"
#include "GenericTeamAgentInterface.h"
#include "TimerManager.h"
#include "Vehicle/WDVehicleHealthComponent.h"
#include "Vehicle/WDVehicleInterface.h"
#include "Vehicle/WDVehicleSeatComponent.h"
#include "MultiFPS.h"

UWDVehicleRunOverComponent::UWDVehicleRunOverComponent()
{
	PrimaryComponentTick.bCanEverTick = false;

	// Only a sensor: characters pass through it, so walking up to and standing on the vehicle meet its real body
	SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	SetCollisionObjectType(ECC_WorldDynamic);
	SetCollisionResponseToAllChannels(ECR_Ignore);
	SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	SetGenerateOverlapEvents(true);
	SetCanEverAffectNavigation(false);
	bHiddenInGame = true;
}

void UWDVehicleRunOverComponent::BeginPlay()
{
	Super::BeginPlay();

	if (UPrimitiveComponent* Body = GetBody())
	{
		// Fit around the body as it is, in its own space
		const FBox BodyBox = Body->CalcBounds(FTransform::Identity).GetBox();
		SetRelativeLocation(BodyBox.GetCenter());
		SetBoxExtent(BodyBox.GetExtent() + FVector(SensorMargin));
	}

	OnComponentBeginOverlap.AddDynamic(this, &ThisClass::OnSensorBeginOverlap);
	OnComponentEndOverlap.AddDynamic(this, &ThisClass::OnSensorEndOverlap);
}

void UWDVehicleRunOverComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorld()->GetTimerManager().ClearTimer(CheckTimer);
	Super::EndPlay(EndPlayReason);
}

UPrimitiveComponent* UWDVehicleRunOverComponent::GetBody() const
{
	return Cast<UPrimitiveComponent>(GetAttachParent());
}

bool UWDVehicleRunOverComponent::HandlesCharacter(const AWDCharacter* Character) const
{
	return Character && (GetOwner()->HasAuthority() || Character->IsLocallyControlled());
}

void UWDVehicleRunOverComponent::OnSensorBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	AWDCharacter* Character = Cast<AWDCharacter>(OtherActor);
	if (!HandlesCharacter(Character) || OtherComp != Character->GetCapsuleComponent()
		|| Nearby.ContainsByPredicate([Character](const FNearbyCharacter& Entry) { return Entry.Character == Character; }))
	{
		return;
	}

	FNearbyCharacter& Entry = Nearby.AddDefaulted_GetRef();
	Entry.Character = Character;
	CheckCharacter(Character, Entry.LastHitTime);

	if (!CheckTimer.IsValid())
	{
		GetWorld()->GetTimerManager().SetTimer(CheckTimer, this, &ThisClass::CheckNearby, CheckInterval, true);
	}
}

void UWDVehicleRunOverComponent::OnSensorEndOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex)
{
	const AWDCharacter* Character = Cast<AWDCharacter>(OtherActor);
	if (!Character || OtherComp != Character->GetCapsuleComponent())
	{
		return;
	}

	Nearby.RemoveAll([Character](const FNearbyCharacter& Entry) { return Entry.Character == Character; });
	if (Nearby.IsEmpty())
	{
		GetWorld()->GetTimerManager().ClearTimer(CheckTimer);
	}
}

void UWDVehicleRunOverComponent::CheckNearby()
{
	Nearby.RemoveAll([](const FNearbyCharacter& Entry) { return !Entry.Character.IsValid(); });
	for (FNearbyCharacter& Entry : Nearby)
	{
		CheckCharacter(Entry.Character.Get(), Entry.LastHitTime);
	}
	if (Nearby.IsEmpty())
	{
		GetWorld()->GetTimerManager().ClearTimer(CheckTimer);
	}
}

void UWDVehicleRunOverComponent::CheckCharacter(AWDCharacter* Character, float& LastHitTime)
{
	UPrimitiveComponent* Body = GetBody();
	const float Now = GetWorld()->GetTimeSeconds();
	if (!Body || Character->IsDead() || Character->GetVehicleSeats() || Now - LastHitTime < HitCooldown)
	{
		return;
	}
	// Riding on the roof or the back
	if (const UPrimitiveComponent* Base = Cast<UPrimitiveComponent>(Character->GetMovementBaseObject()); Base && Base->GetOwner() == GetOwner())
	{
		return;
	}

	const UCapsuleComponent* Capsule = Character->GetCapsuleComponent();
	const FVector Center = Capsule->GetComponentLocation();
	FVector ClosestPoint;
	const float CenterDistance = Body->GetClosestPointOnCollision(Center, ClosestPoint);
	if (CenterDistance < 0.f)
	{
		return;
	}
	if (CenterDistance - Capsule->GetScaledCapsuleRadius() > ContactDistance)
	{
		return;
	}

	// Inside the body already (a fast hit between checks): away from its middle instead
	FVector Away = CenterDistance > KINDA_SMALL_NUMBER ? (Center - ClosestPoint) / CenterDistance : (Center - Body->Bounds.Origin).GetSafeNormal();
	const FVector BodyVelocity = Body->GetPhysicsLinearVelocityAtPoint(ClosestPoint);
	const float ClosingSpeed = FVector::DotProduct(BodyVelocity - Character->GetVelocity(), Away);
	if (ClosingSpeed < MinClosingSpeed)
	{
		return;
	}
	LastHitTime = Now;

	// Carried along with the vehicle and thrown off to the side it hit
	const FVector Away2D = Away.GetSafeNormal2D();
	FVector Launch = FVector(BodyVelocity.X, BodyVelocity.Y, 0.f) * PushSpeedScale;
	const float AwaySpeed = FVector::DotProduct(Launch, Away2D);
	if (AwaySpeed < MinPushSpeed)
	{
		Launch += Away2D * (MinPushSpeed - AwaySpeed);
	}
	Launch.Z = PushLift + ClosingSpeed * LiftPerClosingSpeed;
	Character->LaunchCharacter(Launch, true, true);

	if (GetOwner()->HasAuthority())
	{
		DamageCharacter(Character, ClosingSpeed);
	}
}

void UWDVehicleRunOverComponent::DamageCharacter(AWDCharacter* Character, float ClosingSpeed) const
{
	const float Damage = (ClosingSpeed - DamageMinSpeed) * DamagePerSpeed;
	const IWDVehicleInterface* Vehicle = Cast<IWDVehicleInterface>(GetOwner());
	UWDVehicleHealthComponent* Source = Vehicle ? Vehicle->GetVehicleHealth() : nullptr;
	UAbilitySystemComponent* Target = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Character);
	if (Damage <= 0.f || !Source || !Target)
	{
		return;
	}

	// The vehicle's team is that of those aboard: its own side is only pushed
	const FGenericTeamId VehicleTeam = FGenericTeamId::GetTeamIdentifier(GetOwner());
	if (VehicleTeam != FGenericTeamId::NoTeam && VehicleTeam == FGenericTeamId::GetTeamIdentifier(Character))
	{
		return;
	}

	// The driver gets the kill
	const AWDCharacter* Driver = Vehicle->GetVehicleSeats() ? Vehicle->GetVehicleSeats()->GetDriver() : nullptr;
	AActor* DamageInstigator = Driver && Driver->GetPlayerState() ? static_cast<AActor*>(Driver->GetPlayerState()) : GetOwner();

	FGameplayEffectContextHandle Context = Source->MakeEffectContext();
	Context.AddInstigator(DamageInstigator, GetOwner());
	FGameplayEffectSpecHandle Spec = Source->MakeOutgoingSpec(UWDGameplayEffect_Damage::StaticClass(), 1.f, Context);
	Spec.Data->SetSetByCallerMagnitude(UWDGameplayEffect_Damage::DamageDataName, -Damage);
	Source->ApplyGameplayEffectSpecToTarget(*Spec.Data, Target);

	UE_LOGF(LogMultiFPS, Log, "%ls ran into %ls at %.0f cm/s for %.0f", *GetOwner()->GetName(), *Character->GetName(), ClosingSpeed, Damage);
}

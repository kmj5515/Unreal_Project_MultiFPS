// Copyright Epic Games, Inc. All Rights Reserved.

#include "Character/WDSurgeCueComponent.h"
#include "Character/WDAuraPart.h"
#include "Character/WDCharacter.h"
#include "Components/StaticMeshComponent.h"
#include "TimerManager.h"

UWDSurgeCueComponent::UWDSurgeCueComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UWDSurgeCueComponent::BeginPlay()
{
	Super::BeginPlay();

	AWDCharacter* Character = Cast<AWDCharacter>(GetOwner());
	if (!Character || GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	Character->OnSurgeChanged.AddUObject(this, &ThisClass::HandleStateChanged);
	Character->OnDied.AddUObject(this, &ThisClass::HandleStateChanged);
	Refresh();
}

void UWDSurgeCueComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (AWDCharacter* Character = Cast<AWDCharacter>(GetOwner()))
	{
		Character->OnSurgeChanged.RemoveAll(this);
		Character->OnDied.RemoveAll(this);
	}
	GetWorld()->GetTimerManager().ClearTimer(EndTimer);
	Super::EndPlay(EndPlayReason);
}

void UWDSurgeCueComponent::HandleStateChanged(AWDCharacter* Character)
{
	Refresh();
}

void UWDSurgeCueComponent::Refresh()
{
	AWDCharacter* Character = Cast<AWDCharacter>(GetOwner());
	const float Left = Character ? Character->GetSurgeTimeLeft() : 0.f;
	const bool bShow = Left > 0.f;
	if (bShow && !MotesComponent && Character)
	{
		MotesComponent = WDAura::CreatePart(*Character, TEXT("SurgeMotes"), MotesMesh, MotesMaterial);
		if (MotesComponent)
		{
			MotesComponent->SetOwnerNoSee(true);
			// 정점이 재질에서 움직이므로 경계를 넓힌다
			MotesComponent->SetBoundsScale(1.3f);
		}
	}
	if (MotesComponent)
	{
		MotesComponent->SetVisibility(bShow);
	}
	if (bShow)
	{
		// 늘어나면 OnSurgeChanged가 다시 걸어 끝 시각을 맞춘다
		GetWorld()->GetTimerManager().SetTimer(EndTimer, this, &ThisClass::Refresh, Left + 0.05f, false);
	}
	else
	{
		GetWorld()->GetTimerManager().ClearTimer(EndTimer);
	}
}

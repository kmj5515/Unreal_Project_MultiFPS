// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/WDHitFeedbackComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Kismet/GameplayStatics.h"
#include "Player/WDPlayerController.h"
#include "Sound/SoundBase.h"
#include "MultiFPS.h"

UWDHitFeedbackComponent::UWDHitFeedbackComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UWDHitFeedbackComponent::BeginPlay()
{
	Super::BeginPlay();

	AWDPlayerController* Controller = Cast<AWDPlayerController>(GetOwner());
	if (!Controller || !Controller->IsLocalController())
	{
		return;
	}
	HitHandle = Controller->OnHitConfirmed.AddUObject(this, &ThisClass::HandleHitConfirmed);

	TArray<FSoftObjectPath> Paths;
	for (const TSoftObjectPtr<USoundBase>* Sound : { &BodyHitSound, &HeadHitSound, &KillSound, &HeadKillSound })
	{
		if (!Sound->IsNull())
		{
			Paths.Add(Sound->ToSoftObjectPath());
		}
	}
	if (!Paths.IsEmpty())
	{
		SoundsHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(MoveTemp(Paths));
	}
}

void UWDHitFeedbackComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (AWDPlayerController* Controller = Cast<AWDPlayerController>(GetOwner()))
	{
		Controller->OnHitConfirmed.Remove(HitHandle);
	}
	if (SoundsHandle)
	{
		SoundsHandle->CancelHandle();
		SoundsHandle.Reset();
	}
	Super::EndPlay(EndPlayReason);
}

void UWDHitFeedbackComponent::HandleHitConfirmed(bool bKilled, bool bHeadshot)
{
	const TSoftObjectPtr<USoundBase>& Sound = bKilled ? (bHeadshot ? HeadKillSound : KillSound) : (bHeadshot ? HeadHitSound : BodyHitSound);
	UE_LOGF(LogMultiFPS, Verbose, "Hit confirmed%ls%ls, sound %ls", bHeadshot ? TEXT(" (head)") : TEXT(""), bKilled ? TEXT(" (kill)") : TEXT(""),
		Sound.Get() ? TEXT("ready") : TEXT("not loaded"));
	if (!bKilled && !bHeadshot)
	{
		const double Now = GetWorld()->GetTimeSeconds();
		if (LastBodyTime >= 0.0 && Now - LastBodyTime < MinBodyInterval)
		{
			return;
		}
		LastBodyTime = Now;
	}
	// 아직 읽는 중이면 이번 소리는 건너뛴다: 늦게 나는 맞힘 소리는 없느니만 못하다
	if (USoundBase* Loaded = Sound.Get())
	{
		UGameplayStatics::PlaySound2D(this, Loaded);
	}
}

// Copyright Epic Games, Inc. All Rights Reserved.

#include "AI/WDTacticalSpot.h"
#include "Components/ArrowComponent.h"
#include "Components/BillboardComponent.h"
#include "EngineUtils.h"
#include "Game/WDBombSite.h"
#include "UObject/ConstructorHelpers.h"

namespace WDTacticalSpot
{
	// cm. 겨눌 점까지의 거리. 방향만 쓰이지만 너무 가까우면 봇이 발밑을 본다
	constexpr float WatchDistance = 1000.f;
}

AWDTacticalSpot::AWDTacticalSpot()
{
	PrimaryActorTick.bCanEverTick = false;
	bNetLoadOnClient = false;
	SetHidden(true);
	SetCanBeDamaged(false);

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

#if WITH_EDITORONLY_DATA
	Arrow = CreateEditorOnlyDefaultSubobject<UArrowComponent>(TEXT("Arrow"));
	if (Arrow)
	{
		Arrow->SetupAttachment(RootComponent);
		// 눈높이에서 겨누는 방향을 보여 준다
		Arrow->SetRelativeLocation(FVector(0.f, 0.f, 150.f));
		Arrow->ArrowSize = 1.5f;
		Arrow->ArrowLength = 100.f;
		Arrow->bIsScreenSizeScaled = false;
	}
	Sprite = CreateEditorOnlyDefaultSubobject<UBillboardComponent>(TEXT("Sprite"));
	if (Sprite)
	{
		static ConstructorHelpers::FObjectFinderOptional<UTexture2D> Icon(TEXT("/Engine/EditorResources/S_TargetPoint"));
		Sprite->SetupAttachment(RootComponent);
		Sprite->SetRelativeLocation(FVector(0.f, 0.f, 90.f));
		Sprite->Sprite = Icon.Get();
		Sprite->bIsScreenSizeScaled = true;
	}
#endif
}

#if WITH_EDITOR
void AWDTacticalSpot::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	if (Arrow)
	{
		// 종류를 색으로 구분: 수비 파랑, 설치 뒤 빨강, 진입 대기 초록
		Arrow->SetArrowColor(Kind == EWDTacticalSpotKind::Defend ? FLinearColor(0.1f, 0.4f, 1.f)
			: Kind == EWDTacticalSpotKind::PostPlant ? FLinearColor(1.f, 0.15f, 0.1f) : FLinearColor(0.2f, 0.9f, 0.2f));
	}
}
#endif

AWDBombSite* AWDTacticalSpot::GetSite() const
{
	if (Site)
	{
		return Site;
	}
	AWDBombSite* Nearest = nullptr;
	for (AWDBombSite* Candidate : AWDBombSite::GetAll(GetWorld()))
	{
		if (!Nearest || FVector::DistSquared(Candidate->GetActorLocation(), GetActorLocation()) < FVector::DistSquared(Nearest->GetActorLocation(), GetActorLocation()))
		{
			Nearest = Candidate;
		}
	}
	return Nearest;
}

FVector AWDTacticalSpot::GetWatchPoint() const
{
	return GetActorLocation() + GetActorForwardVector().GetSafeNormal2D() * WDTacticalSpot::WatchDistance;
}

TArray<AWDTacticalSpot*> AWDTacticalSpot::GetAll(const UWorld* World, EWDTacticalSpotKind InKind, const AWDBombSite* InSite)
{
	TArray<AWDTacticalSpot*> Spots;
	for (TActorIterator<AWDTacticalSpot> It(World); World && It; ++It)
	{
		if (It->Kind == InKind && It->GetSite() == InSite)
		{
			Spots.Add(*It);
		}
	}
	return Spots;
}

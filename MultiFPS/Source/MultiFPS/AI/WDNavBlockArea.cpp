// Copyright Epic Games, Inc. All Rights Reserved.

#include "AI/WDNavBlockArea.h"
#include "Components/BoxComponent.h"
#include "NavAreas/NavArea_Null.h"
#include "NavModifierComponent.h"

AWDNavBlockArea::AWDNavBlockArea()
{
	PrimaryActorTick.bCanEverTick = false;
	SetHidden(true);
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	Modifier = CreateDefaultSubobject<UNavModifierComponent>(TEXT("Modifier"));
	Modifier->SetAreaClass(UNavArea_Null::StaticClass());
	Modifier->FailsafeExtent = Extent;

#if WITH_EDITORONLY_DATA
	Preview = CreateEditorOnlyDefaultSubobject<UBoxComponent>(TEXT("Preview"));
	if (Preview)
	{
		Preview->SetupAttachment(RootComponent);
		Preview->SetBoxExtent(Extent);
		Preview->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Preview->SetCanEverAffectNavigation(false);
		Preview->ShapeColor = FColor(255, 120, 0);
		Preview->bIsEditorOnly = true;
	}
#endif
}

void AWDNavBlockArea::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	SetExtent(Extent);
}

void AWDNavBlockArea::SetExtent(const FVector& NewExtent)
{
	Extent = NewExtent;
	Modifier->FailsafeExtent = Extent;
#if WITH_EDITORONLY_DATA
	if (Preview)
	{
		Preview->SetBoxExtent(Extent);
	}
#endif
	// 범위가 바뀌면 캐시된 경계를 다시 계산하고 내비메시를 고친다
	Modifier->RefreshNavigationModifiers();
}

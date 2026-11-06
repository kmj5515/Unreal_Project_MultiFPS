// Copyright Epic Games, Inc. All Rights Reserved.

#include "Character/WDAuraPart.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Character.h"
#include "Materials/MaterialInterface.h"

UStaticMeshComponent* WDAura::CreatePart(AActor& Owner, const TCHAR* Name, UStaticMesh* Mesh, UMaterialInterface* Material)
{
	if (!Mesh || !Material)
	{
		return nullptr;
	}
	UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(&Owner, Name);
	Part->SetStaticMesh(Mesh);
	Part->SetMaterial(0, Material);
	Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Part->SetCastShadow(false);
	// 캡슐 가운데는 웅크리면 내려간다. 숨긴 리더 몸이어도 자식은 따로 그려진다
	const ACharacter* Character = Cast<ACharacter>(&Owner);
	USceneComponent* Parent = Character && Character->GetMesh() ? Character->GetMesh() : Owner.GetRootComponent();
	Part->SetupAttachment(Parent);
	Part->SetUsingAbsoluteRotation(true);
	Part->SetUsingAbsoluteScale(true);
	Part->RegisterComponent();
	return Part;
}

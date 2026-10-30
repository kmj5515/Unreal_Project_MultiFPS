// Copyright Epic Games, Inc. All Rights Reserved.

#include "Weapon/WDTracer.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"

namespace WDTracer
{
	/** 멀리서도 보이도록 늘이고 굵게 한다. */
	const FVector MeshScale(6.f, 4.f, 4.f);
}

AWDTracer::AWDTracer()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = false;
	SetCanBeDamaged(false);
	// 탄이 보고하지 않아도 사라진다
	InitialLifeSpan = 3.f;

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetRelativeScale3D(WDTracer::MeshScale);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetGenerateOverlapEvents(false);
	Mesh->CastShadow = false;
	Mesh->SetHiddenInGame(true);
	RootComponent = Mesh;
}

void AWDTracer::SetMesh(UStaticMesh* InMesh)
{
	Mesh->SetStaticMesh(InMesh);
	HalfLength = InMesh ? InMesh->GetBounds().BoxExtent.X * WDTracer::MeshScale.X : 0.f;
}

void AWDTracer::PlaceHead(const FVector& Head, const FVector& Direction, float Flown)
{
	// 꼬리가 아직 총열 안에 있을 것이다
	Mesh->SetHiddenInGame(Flown < 2.f * HalfLength);
	SetActorLocationAndRotation(Head - Direction * HalfLength, Direction.Rotation());
}

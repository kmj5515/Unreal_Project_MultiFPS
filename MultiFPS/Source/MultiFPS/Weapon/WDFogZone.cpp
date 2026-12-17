// Copyright Epic Games, Inc. All Rights Reserved.

#include "Weapon/WDFogZone.h"
#include "Components/AudioComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/Pawn.h"
#include "GenericTeamAgentInterface.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

AWDFogZone::AWDFogZone()
{
	bReplicates = true;
	SetReplicatingMovement(false);
	bAlwaysRelevant = true;

	// 루트는 바닥 중심. 판정은 액터 위치를 바닥으로 본다
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Volume = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Volume"));
	Volume->SetupAttachment(RootComponent);
	Volume->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Volume->SetCastShadow(false);
	DeviceMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("DeviceMesh"));
	DeviceMesh->SetupAttachment(RootComponent);
	DeviceMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Floor = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Floor"));
	Floor->SetupAttachment(RootComponent);
	Floor->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Floor->SetCastShadow(false);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (Cylinder.Succeeded())
	{
		Volume->SetStaticMesh(Cylinder.Object);
	}
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane.Plane"));
	if (Plane.Succeeded())
	{
		Floor->SetStaticMesh(Plane.Object);
	}
}

void AWDFogZone::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AWDFogZone, SourceTeam);
	DOREPLIFETIME(AWDFogZone, EndTime);
}

void AWDFogZone::PostInitializeComponents()
{
	Super::PostInitializeComponents();

	// 엔진 원기둥은 지름 · 높이 100, 가운데가 원점이다. 바닥에서 위로 서게 한다
	Volume->SetRelativeScale3D(FVector(Radius / 50.f, Radius / 50.f, Height / 100.f));
	Volume->SetRelativeLocation(FVector(0.f, 0.f, Height * 0.5f));
	// 엔진 평면은 한 변 100. 바닥과 겹쳐 깜빡이지 않게 2cm 띄운다
	Floor->SetRelativeScale3D(FVector(Radius / 50.f, Radius / 50.f, 1.f));
	Floor->SetRelativeLocation(FVector(0.f, 0.f, 2.f));
	// 클라이언트는 첫 복제(OnRep_EndTime)가 BeginPlay보다 먼저 오므로 재질 인스턴스는 여기서 만든다
	if (GetNetMode() != NM_DedicatedServer)
	{
		for (UStaticMeshComponent* Part : { Volume.Get(), Floor.Get() })
		{
			if (Part->GetMaterial(0))
			{
				Part->CreateDynamicMaterialInstance(0);
			}
		}
		SetLookParameter(TEXT("Height"), Height);
		SetLookParameter(TEXT("Radius"), Radius);
	}
}

void AWDFogZone::BeginPlay()
{
	Super::BeginPlay();

	if (UWDFogZoneSubsystem* Fog = GetWorld()->GetSubsystem<UWDFogZoneSubsystem>())
	{
		Fog->Register(this);
	}
}

void AWDFogZone::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWDFogZoneSubsystem* Fog = GetWorld()->GetSubsystem<UWDFogZoneSubsystem>())
	{
		Fog->Unregister(this);
	}
	Super::EndPlay(EndPlayReason);
}

void AWDFogZone::Init(int32 Team)
{
	SourceTeam = Team;
	EndTime = GetServerTime() + Duration;
	// 다음 라운드 정리와 별개로 끝나면 사라진다
	SetLifeSpan(Duration + 1.f);
	OnRep_EndTime();
}

void AWDFogZone::OnRep_EndTime()
{
	const float Left = static_cast<float>(EndTime - GetServerTime());
	if (Left <= 0.f)
	{
		Finish();
		return;
	}
	if (LoopSound && !LoopAudio.IsValid() && GetNetMode() != NM_DedicatedServer)
	{
		LoopAudio = UGameplayStatics::SpawnSoundAttached(LoopSound, RootComponent);
	}
	// 늦게 보이게 된 머신은 이미 펼쳐진 상태로 시작한다
	const float Age = Duration - Left;
	SetLookParameter(TEXT("StartTime"), GetWorld()->GetTimeSeconds() - FMath::Max(Age, 0.f));
	GetWorldTimerManager().SetTimer(HideTimer, this, &ThisClass::Finish, Left, false);
}

void AWDFogZone::Finish()
{
	if (IsHidden())
	{
		return;
	}
	if (UAudioComponent* Audio = LoopAudio.Get())
	{
		Audio->FadeOut(FadeOutTime, 0.f);
	}
	if (EndSound && GetNetMode() != NM_DedicatedServer)
	{
		UGameplayStatics::PlaySoundAtLocation(this, EndSound, GetActorLocation());
	}
	// 재질이 FadeOutTime 동안 걷고, 다 걷히면 방해기와 함께 숨긴다
	SetLookParameter(TEXT("FadeStart"), GetWorld()->GetTimeSeconds());
	GetWorldTimerManager().SetTimer(HideTimer, FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		SetActorHiddenInGame(true);
	}), FadeOutTime, false);
}

void AWDFogZone::SetLookParameter(FName Name, float Value) const
{
	for (const UStaticMeshComponent* Part : { Volume.Get(), Floor.Get() })
	{
		if (UMaterialInstanceDynamic* Look = Cast<UMaterialInstanceDynamic>(Part->GetMaterial(0)))
		{
			Look->SetScalarParameterValue(Name, Value);
		}
	}
}

double AWDFogZone::GetServerTime() const
{
	const AGameStateBase* GameState = GetWorld()->GetGameState();
	return GameState ? GameState->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
}

bool AWDFogZone::Affects(const FVector& Location, int32 Team) const
{
	if (Team == INDEX_NONE || Team == SourceTeam || GetServerTime() >= EndTime)
	{
		return false;
	}
	const FVector Base = GetActorLocation();
	// 서 있는 캐릭터의 중심은 바닥보다 높고, 계단 아래로 조금 내려가도 안이다
	const double Up = Location.Z - Base.Z;
	return Up >= -200.0 && Up <= Height + 100.0 && FVector::DistSquared2D(Location, Base) <= FMath::Square(Radius);
}

bool UWDFogZoneSubsystem::IsFogged(const FVector& Location, int32 Team) const
{
	for (const TWeakObjectPtr<AWDFogZone>& Zone : Zones)
	{
		if (const AWDFogZone* Fog = Zone.Get(); Fog && Fog->Affects(Location, Team))
		{
			return true;
		}
	}
	return false;
}

bool UWDFogZoneSubsystem::IsPawnFogged(const APawn* Pawn)
{
	const UWorld* World = Pawn ? Pawn->GetWorld() : nullptr;
	const UWDFogZoneSubsystem* Fog = World ? World->GetSubsystem<UWDFogZoneSubsystem>() : nullptr;
	const IGenericTeamAgentInterface* TeamAgent = Cast<IGenericTeamAgentInterface>(Pawn);
	if (!Fog || !TeamAgent || TeamAgent->GetGenericTeamId() == FGenericTeamId::NoTeam)
	{
		return false;
	}
	return Fog->IsFogged(Pawn->GetActorLocation(), TeamAgent->GetGenericTeamId().GetId());
}

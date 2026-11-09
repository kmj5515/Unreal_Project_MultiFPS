// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/WDMenuStage.h"
#include "Camera/CameraComponent.h"
#include "Character/WDAgentDefinition.h"
#include "Character/WDCharacter.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/WDLobbyGameState.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Player/WDLobbyPlayerState.h"
#include "Weapon/WDEquipmentComponent.h"
#include "Weapon/WDWeapon.h"

AWDMenuStage::AWDMenuStage()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	// 무대 앞(+X)에서 가운데 사람의 가슴께를 본다
	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(RootComponent);
	Camera->SetRelativeLocationAndRotation(FVector(650.f, 0.f, 120.f), FRotator(-3.f, 180.f, 0.f));
	Camera->SetFieldOfView(40.f);
	Camera->SetConstraintAspectRatio(false);

	// 가운데, 그 양옆 조금 뒤, 바깥 더 뒤. 모두 카메라 쪽으로 살짝 몸을 튼다
	Slots = {
		FTransform(FRotator::ZeroRotator, FVector::ZeroVector),
		FTransform(FRotator(0.f, -25.f, 0.f), FVector(-70.f, 115.f, 0.f)),
		FTransform(FRotator(0.f, 25.f, 0.f), FVector(-70.f, -115.f, 0.f)),
		FTransform(FRotator(0.f, -35.f, 0.f), FVector(-150.f, 225.f, 0.f)),
		FTransform(FRotator(0.f, 35.f, 0.f), FVector(-150.f, -225.f, 0.f)),
	};

	CharacterClass = TSoftClassPtr<AWDCharacter>(FSoftObjectPath(TEXT("/Game/Blueprints/Characters/BP_Character.BP_Character_C")));
	for (const TCHAR* AgentPath : { TEXT("/Game/Data/Agents/DA_Agent_Entry.DA_Agent_Entry"),
		TEXT("/Game/Data/Agents/DA_Agent_Strategist.DA_Agent_Strategist"), TEXT("/Game/Data/Agents/DA_Agent_Guardian.DA_Agent_Guardian") })
	{
		Agents.Add(TSoftObjectPtr<UWDAgentDefinition>(FSoftObjectPath(AgentPath)));
	}
	for (const TCHAR* WeaponPath : { TEXT("/Game/Blueprints/Weapons/BP_Weapon_Rifle.BP_Weapon_Rifle_C"),
		TEXT("/Game/Blueprints/Weapons/BP_Weapon_SMG.BP_Weapon_SMG_C"), TEXT("/Game/Blueprints/Weapons/BP_Weapon_SniperRifle.BP_Weapon_SniperRifle_C"),
		TEXT("/Game/Blueprints/Weapons/BP_Weapon_Shotgun.BP_Weapon_Shotgun_C"), TEXT("/Game/Blueprints/Weapons/BP_Weapon_MachineGun.BP_Weapon_MachineGun_C") })
	{
		Weapons.Add(TSoftClassPtr<AWDWeapon>(FSoftObjectPath(WeaponPath)));
	}
}

void AWDMenuStage::ViewFromStage(APlayerController* Controller)
{
	if (!Controller || !Controller->IsLocalController())
	{
		return;
	}
	if (TActorIterator<AWDMenuStage> It(Controller->GetWorld()); It)
	{
		Controller->SetViewTarget(*It);
	}
}

void AWDMenuStage::BeginPlay()
{
	Super::BeginPlay();

	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	if (Lineup == EWDMenuStageLineup::Lobby)
	{
		// 클라이언트는 게임 상태가 늦게 올 수 있다
		UWorld* World = GetWorld();
		GameStateSetHandle = World->GameStateSetEvent.AddUObject(this, &ThisClass::WatchGameState);
		WatchGameState(World->GetGameState());
	}
	else
	{
		RefreshLineup();
	}
}

void AWDMenuStage::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GameStateSetEvent.Remove(GameStateSetHandle);
	}
	WatchGameState(nullptr);
	for (AWDCharacter* Model : Models)
	{
		if (Model)
		{
			Model->Destroy();
		}
	}
	Models.Reset();

	Super::EndPlay(EndPlayReason);
}

void AWDMenuStage::WatchGameState(AGameStateBase* NewGameState)
{
	AWDLobbyGameState* NewLobbyState = Cast<AWDLobbyGameState>(NewGameState);
	if (LobbyState.Get() == NewLobbyState)
	{
		return;
	}
	if (AWDLobbyGameState* OldLobbyState = LobbyState.Get())
	{
		OldLobbyState->OnLobbyChanged.RemoveAll(this);
	}
	LobbyState = NewLobbyState;
	if (NewLobbyState)
	{
		NewLobbyState->OnLobbyChanged.AddUObject(this, &ThisClass::RefreshLineup);
		RefreshLineup();
	}
}

int32 AWDMenuStage::CountLineup() const
{
	if (Lineup == EWDMenuStageLineup::Showroom)
	{
		return FMath::Min(ShowroomCount, Slots.Num());
	}

	const AWDLobbyGameState* Lobby = LobbyState.Get();
	const APlayerController* Controller = GetWorld()->GetFirstPlayerController();
	const AWDLobbyPlayerState* Me = Controller ? Controller->GetPlayerState<AWDLobbyPlayerState>() : nullptr;
	if (!Lobby || !Me || Me->GetTeam() == INDEX_NONE)
	{
		return 0;
	}
	// 누가 어느 자리인지는 표시하지 않으니 인원만 맞춘다(나는 늘 0번)
	int32 Members = Lobby->GetTeamBots(Me->GetTeam());
	for (const APlayerState* PlayerState : Lobby->PlayerArray)
	{
		const AWDLobbyPlayerState* LobbyPlayer = Cast<AWDLobbyPlayerState>(PlayerState);
		if (LobbyPlayer && !LobbyPlayer->IsOnlyASpectator() && LobbyPlayer->GetTeam() == Me->GetTeam())
		{
			++Members;
		}
	}
	return FMath::Min(Members, Slots.Num());
}

void AWDMenuStage::RefreshLineup()
{
	const int32 Count = CountLineup();
	for (int32 Index = Count; Index < Models.Num(); ++Index)
	{
		if (Models[Index])
		{
			Models[Index]->Destroy();
		}
	}
	Models.SetNum(Count);
	for (int32 Index = 0; Index < Count; ++Index)
	{
		if (!Models[Index])
		{
			Models[Index] = SpawnModel(Index);
		}
	}
}

AWDCharacter* AWDMenuStage::SpawnModel(int32 SlotIndex)
{
	const UClass* ModelClass = CharacterClass.LoadSynchronous();
	if (!ModelClass)
	{
		return nullptr;
	}
	const float HalfHeight = ModelClass->GetDefaultObject<AWDCharacter>()->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	FTransform Transform = Slots[SlotIndex] * GetActorTransform();
	Transform.AddToTranslation(FVector(0.f, 0.f, HalfHeight));

	// 이 화면에만 보이는 모형: 복제하지 않고(호스트에서 세워도 손님에게 안 감), AI도 붙이지 않는다.
	// 주인을 무대로 두면 무대가 뷰 타깃이라 몸의 "주인은 안 보기"에 걸려 무기만 보인다
	AWDCharacter* Model = GetWorld()->SpawnActorDeferred<AWDCharacter>(const_cast<UClass*>(ModelClass), Transform, nullptr, nullptr,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Model)
	{
		return nullptr;
	}
	Model->SetReplicates(false);
	Model->AutoPossessAI = EAutoPossessAI::Disabled;
	Model->FinishSpawning(Transform);

	// 바닥이 없어도 떨어지지 않고, 옆 사람과 밀치지 않게
	Model->GetCharacterMovement()->DisableMovement();
	Model->SetActorEnableCollision(false);
	Model->GetFirstPersonRig()->SetVisibility(false, true);
	Model->GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;

	if (!Weapons.IsEmpty())
	{
		if (AWDWeapon* Weapon = Model->GetEquipment()->GiveWeapon(Weapons[SlotIndex % Weapons.Num()].LoadSynchronous()))
		{
			Weapon->SetReplicates(false);
		}
	}
	if (!Agents.IsEmpty())
	{
		// 플레이어 상태가 없어 요원을 직접 입힌다
		Model->ApplyAppearance(Agents[SlotIndex % Agents.Num()].LoadSynchronous());
	}
	return Model;
}

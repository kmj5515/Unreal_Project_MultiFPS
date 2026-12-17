// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/WDMenuStage.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/SpotLightComponent.h"
#include "Character/WDAgentDefinition.h"
#include "Character/WDAgentSettings.h"
#include "Character/WDCharacter.h"
#include "Components/CapsuleComponent.h"
#include "Components/WidgetComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/WDGameState.h"
#include "Game/WDHighlightReplay.h"
#include "MultiFPS.h"
#include "Camera/PlayerCameraManager.h"
#include "Game/WDLobbyGameState.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameMode.h"
#include "GameFramework/PlayerController.h"
#include "Player/WDLobbyPlayerState.h"
#include "Player/WDPlayerState.h"
#include "UI/WDStageNameplate.h"
#include "Weapon/WDEquipmentComponent.h"
#include "Weapon/WDWeapon.h"

#define LOCTEXT_NAMESPACE "WDMenuStage"

namespace WDMenuStage
{
	/** 하이라이트 동안 무대 모형을 숨긴다. 화면 공간 이름표는 벽 너머에서도 그려져 따로 끈다. 모형은 복제 안 하므로 이 화면만. */
	void SetModelsHidden(TConstArrayView<TObjectPtr<AWDCharacter>> Models, bool bHidden)
	{
		for (AWDCharacter* Model : Models)
		{
			if (!Model)
			{
				continue;
			}
			Model->SetActorHiddenInGame(bHidden);
			if (UWidgetComponent* Nameplate = Model->FindComponentByClass<UWidgetComponent>())
			{
				Nameplate->SetVisibility(!bHidden);
			}
		}
	}
}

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

	MvpLight = CreateDefaultSubobject<USpotLightComponent>(TEXT("MvpLight"));
	MvpLight->SetupAttachment(RootComponent);
	MvpLight->SetMobility(EComponentMobility::Movable);
	MvpLight->SetVisibility(false);
	MvpLight->SetIntensityUnits(ELightUnits::Candelas);
	MvpLight->SetIntensity(80.f);
	MvpLight->SetLightColor(FLinearColor(1.f, 0.9f, 0.75f));
	MvpLight->SetInnerConeAngle(10.f);
	MvpLight->SetOuterConeAngle(22.f);
	MvpLight->SetAttenuationRadius(1200.f);

	// 가운데, 그 양옆 조금 뒤, 바깥 더 뒤. 모두 카메라 쪽으로 살짝 몸을 튼다
	Slots = {
		FTransform(FRotator::ZeroRotator, FVector::ZeroVector),
		FTransform(FRotator(0.f, -25.f, 0.f), FVector(-70.f, 115.f, 0.f)),
		FTransform(FRotator(0.f, 25.f, 0.f), FVector(-70.f, -115.f, 0.f)),
		FTransform(FRotator(0.f, -35.f, 0.f), FVector(-150.f, 225.f, 0.f)),
		FTransform(FRotator(0.f, 35.f, 0.f), FVector(-150.f, -225.f, 0.f)),
	};

	CharacterClass = TSoftClassPtr<AWDCharacter>(FSoftObjectPath(TEXT("/Game/Blueprints/Characters/BP_Character.BP_Character_C")));
	for (const TCHAR* WeaponPath : { TEXT("/Game/Blueprints/Weapons/BP_Weapon_Rifle.BP_Weapon_Rifle_C"),
		TEXT("/Game/Blueprints/Weapons/BP_Weapon_SMG.BP_Weapon_SMG_C"), TEXT("/Game/Blueprints/Weapons/BP_Weapon_SniperRifle.BP_Weapon_SniperRifle_C"),
		TEXT("/Game/Blueprints/Weapons/BP_Weapon_Shotgun.BP_Weapon_Shotgun_C"), TEXT("/Game/Blueprints/Weapons/BP_Weapon_MachineGun.BP_Weapon_MachineGun_C") })
	{
		Weapons.Add(TSoftClassPtr<AWDWeapon>(FSoftObjectPath(WeaponPath)));
	}
}

AWDMenuStage* AWDMenuStage::FindStage(const UWorld* World, EWDMenuStageLineup InLineup)
{
	for (TActorIterator<AWDMenuStage> It(World); It; ++It)
	{
		if (It->Lineup == InLineup)
		{
			return *It;
		}
	}
	return nullptr;
}

void AWDMenuStage::ViewFromStage(APlayerController* Controller)
{
	if (!Controller || !Controller->IsLocalController())
	{
		return;
	}
	const UWorld* World = Controller->GetWorld();
	AWDMenuStage* Stage = FindStage(World, EWDMenuStageLineup::Lobby);
	if (!Stage)
	{
		Stage = FindStage(World, EWDMenuStageLineup::Showroom);
	}
	if (Stage)
	{
		Controller->SetViewTarget(Stage);
	}
}

void AWDMenuStage::BeginPlay()
{
	Super::BeginPlay();

	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	if (Lineup == EWDMenuStageLineup::Showroom)
	{
		RefreshLineup();
		return;
	}
	// 클라이언트는 게임 상태가 늦게 올 수 있다
	UWorld* World = GetWorld();
	GameStateSetHandle = World->GameStateSetEvent.AddUObject(this, &ThisClass::WatchGameState);
	WatchGameState(World->GetGameState());
}

void AWDMenuStage::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GameStateSetEvent.Remove(GameStateSetHandle);
	}
	WatchGameState(nullptr);
	GetWorldTimerManager().ClearTimer(MvpTimer);
	GetWorldTimerManager().ClearTimer(HighlightTimer);
	if (Replay)
	{
		Replay->OnFinished.RemoveAll(this);
		Replay->Destroy();
		Replay = nullptr;
	}
	if (MvpCamera)
	{
		MvpCamera->Destroy();
		MvpCamera = nullptr;
	}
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
	if (AWDLobbyGameState* OldLobbyState = LobbyState.Get())
	{
		OldLobbyState->OnLobbyChanged.RemoveAll(this);
	}
	if (AWDGameState* OldMatchState = MatchGameState.Get())
	{
		OldMatchState->OnPhaseChanged.RemoveAll(this);
		OldMatchState->OnAgentsChanged.RemoveAll(this);
		OldMatchState->OnPlayersChanged.RemoveAll(this);
		OldMatchState->OnHighlightsChanged.RemoveAll(this);
	}
	LobbyState.Reset();
	MatchGameState.Reset();

	if (Lineup == EWDMenuStageLineup::Lobby)
	{
		if (AWDLobbyGameState* NewLobbyState = Cast<AWDLobbyGameState>(NewGameState))
		{
			LobbyState = NewLobbyState;
			NewLobbyState->OnLobbyChanged.AddUObject(this, &ThisClass::RefreshLineup);
			RefreshLineup();
		}
	}
	else if (Lineup == EWDMenuStageLineup::Victory)
	{
		if (AWDGameState* NewMatchState = Cast<AWDGameState>(NewGameState))
		{
			MatchGameState = NewMatchState;
			NewMatchState->OnPhaseChanged.AddUObject(this, &ThisClass::HandleMatchPhaseChanged);
			NewMatchState->OnAgentsChanged.AddUObject(this, &ThisClass::HandleMatchAgentsChanged);
			NewMatchState->OnPlayersChanged.AddUObject(this, &ThisClass::HandleMatchAgentsChanged);
			NewMatchState->OnHighlightsChanged.AddUObject(this, &ThisClass::HandleHighlightsChanged);
			HandleMatchPhaseChanged(NewMatchState);
		}
	}
}

void AWDMenuStage::HandleMatchPhaseChanged(AWDGameState* ChangedGameState)
{
	if (bVictoryShown || !ChangedGameState)
	{
		return;
	}
	APlayerController* LocalController = GetWorld()->GetFirstPlayerController();
	if (LocalController && !LocalController->IsLocalController())
	{
		LocalController = nullptr;
	}

	// 요원 선택 동안엔 우리 팀을 세워 선택 화면 뒤 배경으로
	if (const bool bSelecting = ChangedGameState->IsAgentSelectPhase(); bSelecting != bAgentSelectShown)
	{
		bAgentSelectShown = bSelecting;
		RefreshLineup();
		if (LocalController && bSelecting)
		{
			LocalController->SetViewTarget(this);
		}
		else if (APawn* Pawn = LocalController ? LocalController->GetPawn() : nullptr; Pawn && LocalController->GetViewTarget() == this)
		{
			// 폰이 아직 없으면 빙의할 때 카메라가 폰으로 간다
			LocalController->SetViewTarget(Pawn);
		}
	}

	if (ChangedGameState->GetMatchState() != MatchState::WaitingPostMatch)
	{
		return;
	}
	bVictoryShown = true;
	bAgentSelectShown = false;
	RefreshLineup();

	if (APlayerController* Controller = LocalController)
	{
		FViewTargetTransitionParams Blend;
		Blend.BlendTime = VictoryBlendTime;
		Blend.BlendFunction = VTBlend_EaseInOut;
		Blend.BlendExp = 2.f;
		Controller->SetViewTarget(this, Blend);
		if (MvpShotDelay > 0.f)
		{
			GetWorldTimerManager().SetTimer(MvpTimer, this, &ThisClass::ShowMvp, VictoryBlendTime + MvpShotDelay, false);
		}
	}
}

void AWDMenuStage::ShowMvp()
{
	APlayerController* Controller = GetWorld()->GetFirstPlayerController();
	AWDCharacter* Model = Models.IsValidIndex(0) ? Models[0].Get() : nullptr;
	if (!Controller || !Controller->IsLocalController() || !Model || Controller->GetViewTarget() != this)
	{
		return;
	}

	// 가슴과 머리 사이를 겨냥하고, 화면 오른쪽에 카드 자리를 두려고 겨냥점을 카메라 오른쪽으로 민다
	const USkeletalMeshComponent* Body = Model->GetMesh();
	const FVector Chest = Body->GetSocketLocation(TEXT("spine_03"));
	const FVector Head = Body->GetSocketLocation(Model->GetHeadBone());
	const FVector Aim = FMath::Lerp(Chest, Head, 0.35f);
	const FVector Facing = Model->GetActorForwardVector().GetSafeNormal2D();
	const FVector CameraLocation = Aim + Facing * MvpCameraDistance + FVector(0.f, 0.f, MvpCameraRise);
	const FVector CameraRight = FRotationMatrix((Aim - CameraLocation).Rotation()).GetUnitAxis(EAxis::Y);
	const FRotator CameraRotation = (Aim + CameraRight * MvpFrameOffset - CameraLocation).Rotation();

	if (!MvpCamera)
	{
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		MvpCamera = GetWorld()->SpawnActor<ACameraActor>(CameraLocation, CameraRotation, Params);
	}
	if (!MvpCamera)
	{
		return;
	}
	MvpCamera->SetActorLocationAndRotation(CameraLocation, CameraRotation);
	if (UCameraComponent* MvpView = MvpCamera->GetCameraComponent())
	{
		MvpView->SetFieldOfView(MvpCameraFOV);
		MvpView->SetConstraintAspectRatio(false);
		FPostProcessSettings& Focus = MvpView->PostProcessSettings;
		Focus.bOverride_DepthOfFieldFocalDistance = MvpFocusFstop > 0.f;
		Focus.bOverride_DepthOfFieldFstop = MvpFocusFstop > 0.f;
		Focus.DepthOfFieldFocalDistance = MvpCameraDistance;
		Focus.DepthOfFieldFstop = MvpFocusFstop;
		MvpView->PostProcessBlendWeight = 1.f;
	}

	// 앞 위에서 비춘다(얼굴 그늘이 아래로 지게)
	const FVector LightLocation = Aim + Facing * 180.f + FVector(0.f, 0.f, 220.f);
	MvpLight->SetWorldLocationAndRotation(LightLocation, (Aim - LightLocation).Rotation());
	MvpLight->SetVisibility(true);

	FViewTargetTransitionParams Blend;
	Blend.BlendTime = MvpBlendTime;
	Blend.BlendFunction = VTBlend_EaseInOut;
	Blend.BlendExp = 2.f;
	Controller->SetViewTarget(MvpCamera, Blend);
	bMvpShown = true;
	OnMvpShown.Broadcast();
	ScheduleHighlight();
}

void AWDMenuStage::HandleHighlightsChanged(AWDGameState* ChangedGameState)
{
	ScheduleHighlight();
}

void AWDMenuStage::ScheduleHighlight()
{
	const AWDGameState* WDGameState = MatchGameState.Get();
	const FWDHighlightClip* Clip = WDGameState ? WDGameState->FindHighlight(WDGameState->GetMatchMvp(WDGameState->GetLocalTeam())) : nullptr;
	if (bHighlightScheduled || !bMvpShown || !Clip)
	{
		return;
	}
	bHighlightScheduled = true;
	// 모든 화면이 같은 서버 시각에 시작해야 서버가 늘린 결과 화면 시간 안에 끝난다
	const float Delay = static_cast<float>(Clip->StartTime - WDGameState->GetServerWorldTimeSeconds());
	GetWorldTimerManager().SetTimer(HighlightTimer, this, &ThisClass::PlayHighlight, FMath::Max(Delay, 0.01f), false);
}

void AWDMenuStage::PlayHighlight()
{
	APlayerController* Controller = GetWorld()->GetFirstPlayerController();
	const AWDGameState* WDGameState = MatchGameState.Get();
	const FWDHighlightClip* Clip = WDGameState ? WDGameState->FindHighlight(WDGameState->GetMatchMvp(WDGameState->GetLocalTeam())) : nullptr;
	if (!Controller || !Controller->IsLocalController() || !Clip || !MvpCamera || Controller->GetViewTarget() != MvpCamera || Replay)
	{
		return;
	}
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Replay = GetWorld()->SpawnActor<AWDHighlightReplay>(Params);
	if (!Replay)
	{
		return;
	}
	if (!Replay->Play(*Clip, CharacterClass.LoadSynchronous(), Controller))
	{
		UE_LOGF(LogMultiFPS, Warning, "MVP highlight: could not stage the replay");
		Replay->Destroy();
		Replay = nullptr;
		return;
	}
	UE_LOGF(LogMultiFPS, Log, "MVP highlight: playing round %d (%.1fs)", Clip->Round, Clip->GetPlaybackLength());
	WDMenuStage::SetModelsHidden(Models, true);
	Replay->OnFinished.AddUObject(this, &ThisClass::HandleHighlightFinished);
	OnHighlightChanged.Broadcast();
}

void AWDMenuStage::HandleHighlightFinished()
{
	UE_LOGF(LogMultiFPS, Log, "MVP highlight: finished");
	WDMenuStage::SetModelsHidden(Models, false);
	APlayerController* Controller = GetWorld()->GetFirstPlayerController();
	if (Controller && Controller->IsLocalController() && MvpCamera)
	{
		Controller->SetViewTarget(MvpCamera);
		if (APlayerCameraManager* CameraManager = Controller->PlayerCameraManager)
		{
			CameraManager->StartCameraFade(1.f, 0.f, 0.6f, FLinearColor::Black, false, false);
		}
	}
	if (Replay)
	{
		Replay->OnFinished.RemoveAll(this);
		Replay->Destroy();
		Replay = nullptr;
	}
	OnHighlightChanged.Broadcast();
}

void AWDMenuStage::HandleMatchAgentsChanged(AWDGameState* ChangedGameState)
{
	if (bAgentSelectShown)
	{
		RefreshLineup();
	}
}

AWDMenuStage::FMember AWDMenuStage::GetDefaultMember(int32 SlotIndex) const
{
	FMember Member;
	if (!Agents.IsEmpty())
	{
		Member.Agent = Agents[SlotIndex % Agents.Num()].LoadSynchronous();
	}
	else if (const TArray<const UWDAgentDefinition*> Roster = GetDefault<UWDAgentSettings>()->LoadAgents(); !Roster.IsEmpty())
	{
		Member.Agent = Roster[SlotIndex % Roster.Num()];
	}
	if (!Weapons.IsEmpty())
	{
		Member.Weapon = Weapons[SlotIndex % Weapons.Num()].LoadSynchronous();
	}
	return Member;
}

TArray<AWDMenuStage::FMember> AWDMenuStage::GatherLineup() const
{
	TArray<FMember> Members;
	int32 Count = 0;
	switch (Lineup)
	{
	case EWDMenuStageLineup::Showroom:
		Count = ShowroomCount;
		break;

	case EWDMenuStageLineup::Lobby:
		if (const AWDLobbyGameState* Lobby = LobbyState.Get())
		{
			const APlayerController* Controller = GetWorld()->GetFirstPlayerController();
			const AWDLobbyPlayerState* Me = Controller ? Controller->GetPlayerState<AWDLobbyPlayerState>() : nullptr;
			if (Me && Me->GetTeam() != INDEX_NONE)
			{
				// 나는 늘 0번(가운데), 그다음 같은 팀 플레이어(들어온 순), 남는 자리는 봇
				const auto AddPlayer = [this, &Members](const AWDLobbyPlayerState& Player, bool bLocal)
				{
					FMember Member = GetDefaultMember(Members.Num());
					Member.Name = FText::AsCultureInvariant(Player.GetPlayerName());
					Member.bLocal = bLocal;
					if (Player.GetAgent())
					{
						Member.Agent = Player.GetAgent();
					}
					Members.Add(Member);
				};
				AddPlayer(*Me, true);
				for (const APlayerState* PlayerState : Lobby->PlayerArray)
				{
					const AWDLobbyPlayerState* LobbyPlayer = Cast<AWDLobbyPlayerState>(PlayerState);
					if (LobbyPlayer && LobbyPlayer != Me && !LobbyPlayer->IsOnlyASpectator() && LobbyPlayer->GetTeam() == Me->GetTeam())
					{
						AddPlayer(*LobbyPlayer, false);
					}
				}
				for (int32 Bot = 0; Bot < Lobby->GetTeamBots(Me->GetTeam()); ++Bot)
				{
					FMember Member = GetDefaultMember(Members.Num());
					Member.Name = LOCTEXT("BotName", "Bot");
					Members.Add(Member);
				}
			}
		}
		break;

	case EWDMenuStageLineup::Victory:
		if (const AWDGameState* Match = MatchGameState.Get(); Match && bAgentSelectShown)
		{
			// 나는 0번(가운데), 그다음 팀원(들어온 순). 고른 요원이 바로 입혀진다
			const APlayerController* Controller = GetWorld()->GetFirstPlayerController();
			const AWDPlayerState* Me = Controller ? Controller->GetPlayerState<AWDPlayerState>() : nullptr;
			const int32 Team = Me ? Me->GetTeamIndex() : INDEX_NONE;
			TArray<const AWDPlayerState*> Teammates;
			if (Me && Team != INDEX_NONE)
			{
				Teammates.Add(Me);
				for (const APlayerState* PlayerState : Match->PlayerArray)
				{
					const AWDPlayerState* Teammate = Cast<AWDPlayerState>(PlayerState);
					if (Teammate && Teammate != Me && Teammate->GetTeamIndex() == Team)
					{
						Teammates.Add(Teammate);
					}
				}
			}
			for (const AWDPlayerState* Player : Teammates)
			{
				FMember Member = GetDefaultMember(Members.Num());
				// 이름은 선택 화면 오른쪽 팀 목록에 있어 머리 위엔 안 띄운다
				Member.bLocal = Player == Me;
				if (Player->GetAgent())
				{
					Member.Agent = Player->GetAgent();
				}
				Members.Add(Member);
			}
		}
		else if (const AWDGameState* Ended = MatchGameState.Get(); Ended && bVictoryShown)
		{
			const int32 Winner = Ended->GetWinningTeam();
			const int32 Team = Winner != INDEX_NONE ? Winner : FMath::Max(Ended->GetLocalTeam(), 0);
			for (const AWDPlayerState* Player : Ended->GetTeamRanking(Team))
			{
				FMember Member = GetDefaultMember(Members.Num());
				Member.Name = FText::AsCultureInvariant(Player->GetPlayerName());
				const APlayerController* Controller = GetWorld()->GetFirstPlayerController();
				Member.bLocal = Controller && Player == Controller->PlayerState;
				if (Player->GetAgent())
				{
					Member.Agent = Player->GetAgent();
				}
				// 마지막에 들고 있던 총. 죽었거나 총이 없으면 기본
				const AWDCharacter* Character = Player->GetPawn<AWDCharacter>();
				const UWDEquipmentComponent* Equipment = Character ? Character->GetEquipment() : nullptr;
				for (const EWDWeaponSlot GunSlot : { EWDWeaponSlot::Primary, EWDWeaponSlot::Secondary })
				{
					if (const AWDWeapon* Gun = Equipment ? Equipment->GetWeapon(GunSlot) : nullptr)
					{
						Member.Weapon = Gun->GetClass();
						break;
					}
				}
				Members.Add(Member);
			}
		}
		break;
	}

	for (int32 Index = Members.Num(); Index < Count; ++Index)
	{
		Members.Add(GetDefaultMember(Index));
	}
	Members.SetNum(FMath::Min(Members.Num(), Slots.Num()));
	return Members;
}

void AWDMenuStage::RefreshLineup()
{
	const TArray<FMember> Members = GatherLineup();
	for (int32 Index = Members.Num(); Index < Models.Num(); ++Index)
	{
		if (Models[Index])
		{
			Models[Index]->Destroy();
		}
	}
	Models.SetNum(Members.Num());

	for (int32 Index = 0; Index < Members.Num(); ++Index)
	{
		if (!Models[Index])
		{
			Models[Index] = SpawnModel(Index);
		}
		AWDCharacter* Model = Models[Index];
		if (!Model)
		{
			continue;
		}
		// 플레이어 상태가 없어 요원을 직접 입힌다(같은 요원이면 그대로)
		Model->ApplyAppearance(Members[Index].Agent);
		const AWDWeapon* Held = Model->GetEquipment()->GetCurrentWeapon();
		if (Members[Index].Weapon && (!Held || Held->GetClass() != Members[Index].Weapon))
		{
			if (AWDWeapon* Weapon = Model->GetEquipment()->GiveWeapon(Members[Index].Weapon))
			{
				Weapon->SetReplicates(false);
			}
		}
		SetNameplate(*Model, Members[Index]);
	}
}

void AWDMenuStage::SetNameplate(AWDCharacter& Model, const FMember& Member)
{
	UWidgetComponent* Nameplate = Model.FindComponentByClass<UWidgetComponent>();
	if (!Nameplate && bShowNames && !Member.Name.IsEmpty())
	{
		// 화면 공간이라 카메라 거리와 상관없이 같은 크기, 늘 카메라를 본다
		Nameplate = NewObject<UWidgetComponent>(&Model, TEXT("StageNameplate"));
		Nameplate->SetWidgetSpace(EWidgetSpace::Screen);
		Nameplate->SetWidgetClass(UWDStageNameplate::StaticClass());
		Nameplate->SetDrawAtDesiredSize(true);
		Nameplate->SetPivot(FVector2D(0.5f, 1.f));
		Nameplate->SetupAttachment(Model.GetCapsuleComponent());
		// 캡슐 가운데 기준, 머리 조금 위
		Nameplate->SetRelativeLocation(FVector(0.f, 0.f, Model.GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight() + 12.f));
		Nameplate->RegisterComponent();
		Nameplate->InitWidget();
	}
	if (UWDStageNameplate* Widget = Nameplate ? Cast<UWDStageNameplate>(Nameplate->GetUserWidgetObject()) : nullptr)
	{
		Widget->SetPlayerName(bShowNames ? Member.Name : FText::GetEmpty(), Member.bLocal);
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

	AWDCharacter* Model = AWDCharacter::SpawnPuppet(*GetWorld(), const_cast<UClass*>(ModelClass), Transform);
	if (!Model)
	{
		return nullptr;
	}
	// 같은 대기 클립을 같은 순간에 시작하면 모두 똑같이 움직인다. 속도를 조금씩 다르게 하고 시작점도 흩뜨린다
	Model->GetMesh()->GlobalAnimRateScale = 1.f + FMath::FRandRange(-IdleRateJitter, IdleRateJitter);
	Model->GetMesh()->TickAnimation(FMath::FRandRange(0.f, 3.f), false);
	return Model;
}

#undef LOCTEXT_NAMESPACE

// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/WDPlayerState.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystem/WDAttributeSet.h"
#include "Engine/World.h"
#include "Game/WDGameState.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "Net/UnrealNetwork.h"
#include "Player/WDPlayerController.h"
#include "Progression/WDProfileSubsystem.h"
#include "Weapon/WDBallistics.h"
#include "Weapon/WDWeapon.h"
#include "MultiFPS.h"

AWDPlayerState::AWDPlayerState()
{
	AbilitySystemComponent = CreateDefaultSubobject<UAbilitySystemComponent>(TEXT("AbilitySystemComponent"));
	AbilitySystemComponent->SetIsReplicated(true);
	// Mixed: full effect replication to the owner, minimal to everyone else
	AbilitySystemComponent->SetReplicationMode(EGameplayEffectReplicationMode::Mixed);

	AttributeSet = CreateDefaultSubobject<UWDAttributeSet>(TEXT("AttributeSet"));

	// PlayerState defaults to a low update rate, which is too slow for ability system state
	SetNetUpdateFrequency(100.f);
}

void AWDPlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AWDPlayerState, TeamId);
	DOREPLIFETIME(AWDPlayerState, Kills);
	DOREPLIFETIME(AWDPlayerState, Deaths);
	DOREPLIFETIME(AWDPlayerState, PlayerLevel);
	DOREPLIFETIME_CONDITION(AWDPlayerState, MatchProgress, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(AWDPlayerState, Money, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(AWDPlayerState, LoadoutSelection, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(AWDPlayerState, SelectedSpawn, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(AWDPlayerState, SelectedSquadmate, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(AWDPlayerState, bZoneSpawnSelected, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(AWDPlayerState, RespawnTime, COND_OwnerOnly);
}

void AWDPlayerState::CopyProperties(APlayerState* PlayerState)
{
	Super::CopyProperties(PlayerState);

	// Keep the team across seamless travel
	if (AWDPlayerState* NewPlayerState = Cast<AWDPlayerState>(PlayerState))
	{
		NewPlayerState->SetGenericTeamId(TeamId);
		NewPlayerState->SetLoadoutSelection(LoadoutSelection);
		NewPlayerState->SetProfileExperience(GetTotalExperience());
	}
}

UAbilitySystemComponent* AWDPlayerState::GetAbilitySystemComponent() const
{
	return AbilitySystemComponent;
}

void AWDPlayerState::ResetVitals()
{
	AbilitySystemComponent->SetNumericAttributeBase(UWDAttributeSet::GetHealthAttribute(), AttributeSet->GetMaxHealth());
	AbilitySystemComponent->SetNumericAttributeBase(UWDAttributeSet::GetStaminaAttribute(), AttributeSet->GetMaxStamina());
}

void AWDPlayerState::SetGenericTeamId(const FGenericTeamId& NewTeamId)
{
	if (!HasAuthority())
	{
		UE_LOGF(LogMultiFPS, Warning, "SetGenericTeamId called on client for %ls; ignored.", *GetPlayerName());
		return;
	}

	if (TeamId == NewTeamId)
	{
		return;
	}

	const FGenericTeamId OldTeamId = TeamId;
	TeamId = NewTeamId;
	OnRep_TeamId(OldTeamId);
}

void AWDPlayerState::OnRep_TeamId(FGenericTeamId OldTeamId)
{
	OnTeamChanged.Broadcast(this, TeamId);

	const APlayerController* OwningController = GetPlayerController();
	AWDGameState* WDGameState = GetWorld()->GetGameState<AWDGameState>();
	if (OwningController && OwningController->IsLocalController() && WDGameState)
	{
		WDGameState->NotifyLocalTeamChanged();
	}
	if (WDGameState)
	{
		WDGameState->NotifyPlayerTeamChanged();
	}
}

void AWDPlayerState::OnRep_PlayerName()
{
	Super::OnRep_PlayerName();
	OnInfoChanged.Broadcast(this);
}

void AWDPlayerState::AddKill()
{
	++Kills;
	OnRep_Stats();
}

void AWDPlayerState::AddDeath()
{
	++Deaths;
	OnRep_Stats();
}

void AWDPlayerState::OnRep_Stats()
{
	OnInfoChanged.Broadcast(this);
	RecordLocalProgress();
}

void AWDPlayerState::SetProfileExperience(int32 Experience)
{
	ProfileExperience = FMath::Max(Experience, 0);
	UpdateLevel();
}

void AWDPlayerState::AddMatchProgress(const FWDMatchProgress& Gained)
{
	if (!HasAuthority())
	{
		return;
	}
	MatchProgress.Add(Gained);
	UpdateLevel();
	OnRep_MatchProgress();
}

void AWDPlayerState::UpdateLevel()
{
	const int32 NewLevel = WDProgression::GetLevel(GetTotalExperience());
	if (PlayerLevel != NewLevel)
	{
		PlayerLevel = NewLevel;
		OnRep_PlayerLevel();
	}
}

void AWDPlayerState::OnRep_PlayerLevel()
{
	OnInfoChanged.Broadcast(this);
}

void AWDPlayerState::OnRep_MatchProgress()
{
	RecordLocalProgress();
}

void AWDPlayerState::RecordLocalProgress()
{
	AWDPlayerController* OwningController = Cast<AWDPlayerController>(GetPlayerController());
	UWDProfileSubsystem* Profiles = OwningController && OwningController->IsLocalController() ? UWDProfileSubsystem::Get(this) : nullptr;
	if (!Profiles)
	{
		return;
	}
	const int32 OldLevel = Profiles->GetLevel();
	Profiles->RecordMatchProgress(*this);
	if (Profiles->GetLevel() > OldLevel)
	{
		OwningController->NotifyLevelUp(OldLevel, Profiles->GetLevel());
	}
}

void AWDPlayerState::SetMoney(int32 NewMoney)
{
	NewMoney = FMath::Max(NewMoney, 0);
	if (!HasAuthority() || Money == NewMoney)
	{
		return;
	}
	Money = NewMoney;
	OnRep_Money();
}

bool AWDPlayerState::TrySpendMoney(int32 Cost)
{
	if (!HasAuthority() || Cost < 0 || Money < Cost)
	{
		return false;
	}
	SetMoney(Money - Cost);
	return true;
}

void AWDPlayerState::OnRep_Money()
{
	OnMoneyChanged.Broadcast(this);
}

void AWDPlayerState::SetLoadoutSelection(const TArray<TSubclassOf<AWDWeapon>>& Weapons)
{
	LoadoutSelection = Weapons;
	OnRep_LoadoutSelection();
}

void AWDPlayerState::OnRep_LoadoutSelection()
{
	OnLoadoutSelectionChanged.Broadcast(this);
}

void AWDPlayerState::SetSelectedSpawn(APlayerStart* Start)
{
	SelectedSpawn = Start;
	SelectedSquadmate = nullptr;
	bZoneSpawnSelected = false;
	OnRep_SpawnInfo();
}

void AWDPlayerState::SetSelectedSquadmate(AWDPlayerState* Squadmate)
{
	SelectedSquadmate = Squadmate;
	SelectedSpawn = nullptr;
	bZoneSpawnSelected = false;
	OnRep_SpawnInfo();
}

void AWDPlayerState::SetZoneSpawnSelected()
{
	bZoneSpawnSelected = true;
	SelectedSpawn = nullptr;
	SelectedSquadmate = nullptr;
	OnRep_SpawnInfo();
}

void AWDPlayerState::SetRespawnTime(double Time)
{
	RespawnTime = Time;
	OnRep_SpawnInfo();
}

void AWDPlayerState::OnRep_SpawnInfo()
{
	OnSpawnInfoChanged.Broadcast(this);
}

void AWDPlayerState::ServerReportBulletHit_Implementation(uint32 ShotId, uint8 Bullet, const FHitResult& Hit)
{
	if (UWDBallistics* Ballistics = GetWorld()->GetSubsystem<UWDBallistics>())
	{
		Ballistics->ReportHit(this, ShotId, Bullet, Hit);
	}
}

// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/WDPlayerState.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystem/WDAttributeSet.h"
#include "Character/WDAgentDefinition.h"
#include "Engine/World.h"
#include "Game/WDGameState.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "Net/UnrealNetwork.h"
#include "Player/WDLobbyPlayerState.h"
#include "Player/WDPlayerController.h"
#include "Progression/WDProfileSubsystem.h"
#include "Weapon/WDEquipmentComponent.h"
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
	DOREPLIFETIME(AWDPlayerState, UltimatePoints);
	DOREPLIFETIME(AWDPlayerState, Kills);
	DOREPLIFETIME(AWDPlayerState, Deaths);
	DOREPLIFETIME(AWDPlayerState, Assists);
	DOREPLIFETIME(AWDPlayerState, HeadshotKills);
	DOREPLIFETIME(AWDPlayerState, PlayerLevel);
	DOREPLIFETIME_CONDITION(AWDPlayerState, MatchProgress, COND_OwnerOnly);
	DOREPLIFETIME(AWDPlayerState, Money);
	DOREPLIFETIME(AWDPlayerState, Agent);
	DOREPLIFETIME_CONDITION(AWDPlayerState, PurchasedArmorIndex, COND_OwnerOnly);
	DOREPLIFETIME(AWDPlayerState, bAlive);
}

void AWDPlayerState::SetAlive(bool bNewAlive)
{
	if (bAlive != bNewAlive)
	{
		bAlive = bNewAlive;
		OnRep_Alive();
	}
}

void AWDPlayerState::OnRep_Alive()
{
	OnAliveChanged.Broadcast(this);
}

void AWDPlayerState::SetArmor(float Amount, float MaxAmount)
{
	// The cap first, or the clamp would hold the armor under the old one
	AbilitySystemComponent->SetNumericAttributeBase(UWDAttributeSet::GetMaxArmorAttribute(), FMath::Max(MaxAmount, 0.f));
	AbilitySystemComponent->SetNumericAttributeBase(UWDAttributeSet::GetArmorAttribute(), FMath::Clamp(Amount, 0.f, MaxAmount));
}

float AWDPlayerState::GetArmor() const
{
	return AttributeSet->GetArmor();
}

float AWDPlayerState::GetMaxArmor() const
{
	return AttributeSet->GetMaxArmor();
}

void AWDPlayerState::UndoArmorPurchase()
{
	SetArmor(ArmorBeforePurchase, MaxArmorBeforePurchase);
	SetArmorPurchase(INDEX_NONE);
}

void AWDPlayerState::SetArmorPurchase(int32 Index, float ArmorBefore, float MaxArmorBefore)
{
	ArmorBeforePurchase = ArmorBefore;
	MaxArmorBeforePurchase = MaxArmorBefore;
	if (PurchasedArmorIndex != Index)
	{
		PurchasedArmorIndex = Index;
		OnRep_PurchasedArmorIndex();
	}
}

void AWDPlayerState::OnRep_PurchasedArmorIndex()
{
	OnArmorPurchaseChanged.Broadcast(this);
}

void AWDPlayerState::SetAgent(const UWDAgentDefinition* NewAgent)
{
	if (Agent != NewAgent)
	{
		Agent = NewAgent;
		SavedAbilityCharges.Reset();
		OnRep_Agent();
	}
}

void AWDPlayerState::OnRep_Agent()
{
	if (AWDGameState* WDGameState = GetWorld()->GetGameState<AWDGameState>())
	{
		WDGameState->NotifyPlayerAgentChanged();
	}
}

int32 AWDPlayerState::GetSavedAbilityCharges(EWDWeaponSlot Slot) const
{
	const int32* Charges = SavedAbilityCharges.Find(Slot);
	return Charges ? *Charges : 0;
}

void AWDPlayerState::SaveAbilityCharges(const UWDEquipmentComponent& Equipment)
{
	SavedAbilityCharges.Reset();
	for (const AWDWeapon* Weapon : Equipment.GetWeapons())
	{
		if (Weapon && WDWeaponSlots::IsAbility(Weapon->Slot))
		{
			SavedAbilityCharges.Add(Weapon->Slot, Weapon->GetAmmo());
		}
	}
}

void AWDPlayerState::CopyProperties(APlayerState* PlayerState)
{
	Super::CopyProperties(PlayerState);

	// Keep the team across seamless travel, back to the lobby too
	if (AWDPlayerState* NewPlayerState = Cast<AWDPlayerState>(PlayerState))
	{
		NewPlayerState->SetGenericTeamId(TeamId);
		NewPlayerState->SetProfileExperience(GetTotalExperience());
	}
	else if (AWDLobbyPlayerState* LobbyPlayer = Cast<AWDLobbyPlayerState>(PlayerState))
	{
		LobbyPlayer->SetTeam(GetTeamIndex());
	}
}

UAbilitySystemComponent* AWDPlayerState::GetAbilitySystemComponent() const
{
	return AbilitySystemComponent;
}

void AWDPlayerState::ResetVitals()
{
	AbilitySystemComponent->SetNumericAttributeBase(UWDAttributeSet::GetHealthAttribute(), AttributeSet->GetMaxHealth());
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

void AWDPlayerState::AddKill(bool bHeadshot)
{
	++Kills;
	HeadshotKills += bHeadshot ? 1 : 0;
	OnRep_Stats();
}

void AWDPlayerState::AddDeath()
{
	++Deaths;
	OnRep_Stats();
}

void AWDPlayerState::AddAssist()
{
	++Assists;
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

void AWDPlayerState::SetUltimatePoints(int32 Points)
{
	Points = FMath::Max(Points, 0);
	if (!HasAuthority() || UltimatePoints == Points)
	{
		return;
	}
	UltimatePoints = Points;
	OnRep_UltimatePoints();
}

void AWDPlayerState::OnRep_UltimatePoints()
{
	OnUltimatePointsChanged.Broadcast(this);
}

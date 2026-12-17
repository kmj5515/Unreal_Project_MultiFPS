// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/WDPlayerState.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystem/WDAttributeSet.h"
#include "Audio/WDVoiceComponent.h"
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
	// 혼합: 소유자에게는 이펙트 전체를, 나머지에게는 최소한만 복제한다
	AbilitySystemComponent->SetReplicationMode(EGameplayEffectReplicationMode::Mixed);

	AttributeSet = CreateDefaultSubobject<UWDAttributeSet>(TEXT("AttributeSet"));
	Voice = CreateDefaultSubobject<UWDVoiceComponent>(TEXT("Voice"));

	// PlayerState 기본 갱신 주기는 어빌리티 시스템 상태에 너무 느리다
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
	DOREPLIFETIME(AWDPlayerState, MatchStats);
	DOREPLIFETIME(AWDPlayerState, PlayerLevel);
	DOREPLIFETIME_CONDITION(AWDPlayerState, MatchProgress, COND_OwnerOnly);
	DOREPLIFETIME(AWDPlayerState, Money);
	DOREPLIFETIME(AWDPlayerState, Agent);
	DOREPLIFETIME(AWDPlayerState, bAgentLocked);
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
	// 상한을 먼저 바꿔야 한다. 아니면 클램프가 이전 상한에 방어구를 묶는다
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

void AWDPlayerState::LockAgent()
{
	if (!bAgentLocked)
	{
		bAgentLocked = true;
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

	// 심리스 트래블과 로비 복귀에서도 팀을 유지한다
	if (AWDPlayerState* NewPlayerState = Cast<AWDPlayerState>(PlayerState))
	{
		NewPlayerState->SetGenericTeamId(TeamId);
		NewPlayerState->SetProfileExperience(GetTotalExperience());
	}
	else if (AWDLobbyPlayerState* LobbyPlayer = Cast<AWDLobbyPlayerState>(PlayerState))
	{
		LobbyPlayer->SetTeam(GetTeamIndex());
		// 다음 매치도 같은 요원으로(로비에서 바꿀 수 있음)
		LobbyPlayer->SetAgent(GetAgent());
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

void AWDPlayerState::AddDamageDealt(float Damage)
{
	if (Damage > 0.f)
	{
		MatchStats.Damage += FMath::RoundToInt(Damage);
		OnRep_MatchStats();
	}
}

void AWDPlayerState::AddFirstKill()
{
	++MatchStats.FirstKills;
	OnRep_MatchStats();
}

void AWDPlayerState::AddBombPlant()
{
	++MatchStats.Plants;
	OnRep_MatchStats();
}

void AWDPlayerState::AddBombDefuse()
{
	++MatchStats.Defuses;
	OnRep_MatchStats();
}

void AWDPlayerState::AddClutch()
{
	++MatchStats.Clutches;
	OnRep_MatchStats();
}

namespace WDCombatScore
{
	// 피해 1당 1점이 기준. 킬 하나가 몸통 한 번 더 맞힌 것보다 크게, 목표 · 결정적 장면은 킬과 비슷하게
	constexpr int32 PerKill = 150;
	constexpr int32 PerAssist = 50;
	constexpr int32 PerFirstKill = 100;
	constexpr int32 PerPlant = 100;
	constexpr int32 PerDefuse = 150;
	constexpr int32 PerClutch = 200;
}

int32 AWDPlayerState::GetCombatScore() const
{
	using namespace WDCombatScore;
	return MatchStats.Damage + Kills * PerKill + Assists * PerAssist + MatchStats.FirstKills * PerFirstKill
		+ MatchStats.Plants * PerPlant + MatchStats.Defuses * PerDefuse + MatchStats.Clutches * PerClutch;
}

void AWDPlayerState::OnRep_MatchStats()
{
	OnInfoChanged.Broadcast(this);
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

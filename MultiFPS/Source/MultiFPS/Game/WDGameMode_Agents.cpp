// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/WDGameMode.h"
#include "AI/WDBotController.h"
#include "Character/WDAgentDefinition.h"
#include "Character/WDAgentSettings.h"
#include "Character/WDCharacter.h"
#include "Game/WDBomb.h"
#include "Game/WDBombSite.h"
#include "EngineUtils.h"
#include "Game/WDGameState.h"
#include "Game/WDLobbyGameMode.h"
#include "Game/WDMapSettings.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/GameSession.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "TimerManager.h"
#include "Player/WDPlayerController.h"
#include "Player/WDPlayerState.h"
#include "UI/WDHUD.h"
#include "MultiFPS.h"
#include "Weapon/WDEquipmentComponent.h"
#include "Weapon/WDProjectile.h"
#include "Weapon/WDLoadout.h"
#include "Weapon/WDWeaponCatalog.h"
#include "Weapon/WDShieldWall.h"
#include "Weapon/WDWeaponPickup.h"
#include "Weapon/WDWeapon.h"

void AWDGameMode::GiveAbilities(AWDCharacter& Character)
{
	AWDPlayerState* WDPlayerState = Character.GetPlayerState<AWDPlayerState>();
	if (!WDPlayerState)
	{
		return;
	}
	if (!WDPlayerState->GetAgent())
	{
		// 요원 선택이 끝난 뒤 들어왔다
		const UWDAgentDefinition* Agent = PickAgentFor(*WDPlayerState);
		if (!Agent)
		{
			UE_LOGF(LogMultiFPS, Warning, "No agent for %ls, nor default agent %ls; no abilities", *Character.GetName(), *GetDefault<UWDAgentSettings>()->DefaultAgent.ToString());
			return;
		}
		WDPlayerState->SetAgent(Agent);
	}

	for (const FWDAgentAbility& Ability : WDPlayerState->GetAgent()->Abilities)
	{
		if (AWDWeapon* Weapon = Character.GetEquipment()->GiveWeapon(Ability.WeaponClass, false))
		{
			Weapon->SetRecharge(Ability.RechargeTime, Ability.ChargesPerRound);
			Weapon->SetAmmo(WDPlayerState->GetSavedAbilityCharges(Weapon->Slot));
		}
	}
	// 연습장의 사람: 모두 가득 채우고 쓰면 PracticeAbilityRecharge마다 하나씩 다시 찬다(무기의 재충전 타이머)
	if (bPractice && !WDPlayerState->IsABot())
	{
		for (uint8 Slot = static_cast<uint8>(EWDWeaponSlot::Ability1); Slot < static_cast<uint8>(EWDWeaponSlot::MAX); ++Slot)
		{
			if (AWDWeapon* Weapon = Character.GetEquipment()->GetWeapon(static_cast<EWDWeaponSlot>(Slot)))
			{
				Weapon->SetRecharge(PracticeAbilityRecharge, Weapon->GetMagazineSize());
				Weapon->SetAmmo(Weapon->GetMagazineSize());
			}
		}
	}
	ChargeUltimate(*WDPlayerState);
}

void AWDGameMode::AddUltimatePoints(AWDPlayerState* Player, int32 Points)
{
	const UWDAgentDefinition* Agent = Player ? Player->GetAgent() : nullptr;
	const int32 Cost = Agent ? Agent->GetUltimateCost() : 0;
	if (Points <= 0 || Cost <= 0)
	{
		return;
	}
	Player->SetUltimatePoints(FMath::Min(Player->GetUltimatePoints() + Points, Cost));
	ChargeUltimate(*Player);
}

void AWDGameMode::ChargeUltimate(AWDPlayerState& Player)
{
	const UWDAgentDefinition* Agent = Player.GetAgent();
	const AWDCharacter* Character = Player.GetPawn<AWDCharacter>();
	if (!Agent || !Character || Character->IsDead() || Agent->GetUltimateCost() <= 0 || Player.GetUltimatePoints() < Agent->GetUltimateCost())
	{
		return;
	}
	AWDWeapon* Ultimate = Character->GetEquipment()->GetWeapon(EWDWeaponSlot::Ultimate);
	if (Ultimate && Ultimate->GetAmmo() == 0)
	{
		Ultimate->SetAmmo(1);
	}
}

void AWDGameMode::GrantRoundAbilityCharges(AWDCharacter& Character)
{
	const AWDPlayerState* WDPlayerState = Character.GetPlayerState<AWDPlayerState>();
	const UWDAgentDefinition* Agent = WDPlayerState ? WDPlayerState->GetAgent() : nullptr;
	if (!Agent || Character.IsDead())
	{
		return;
	}
	for (const FWDAgentAbility& Ability : Agent->Abilities)
	{
		AWDWeapon* Weapon = Ability.WeaponClass ? Character.GetEquipment()->GetWeapon(GetDefault<AWDWeapon>(Ability.WeaponClass)->Slot) : nullptr;
		if (Weapon && Weapon->GetAmmo() < Ability.ChargesPerRound)
		{
			Weapon->SetAmmo(Ability.ChargesPerRound);
		}
	}
}

namespace WDAgentSelect
{
	// 마지막 선택이 화면에 보일 만큼
	constexpr float EndDelay = 1.f;
}

void AWDGameMode::LoadAgents()
{
	if (AWDGameState* WDGameState = GetWDGameState())
	{
		WDGameState->SetAgents(TArray<TObjectPtr<const UWDAgentDefinition>>(GetDefault<UWDAgentSettings>()->LoadAgents()));
	}
}

void AWDGameMode::StartAgentSelect()
{
	AWDGameState* WDGameState = GetWDGameState();
	if (!WDGameState || !IsMatchInProgress())
	{
		return;
	}
	if (Rules.AgentSelectTime <= 0.f || WDGameState->GetAgents().Num() < 2)
	{
		EndAgentSelect();
		return;
	}

	FWDRoundInfo Select;
	Select.Phase = EWDRoundPhase::AgentSelect;
	Select.AttackingTeam = GetAttackingTeam(1);
	WDGameState->SetRound(Select, GetWorld()->GetTimeSeconds() + Rules.AgentSelectTime);
	GetWorldTimerManager().SetTimer(RoundTimer, this, &ThisClass::EndAgentSelect, Rules.AgentSelectTime, false);
	AssignAgents(true);
	CheckAgentSelectDone();
}

void AWDGameMode::CheckAgentSelectDone()
{
	const AWDGameState* WDGameState = GetWDGameState();
	if (!WDGameState || !WDGameState->IsAgentSelectPhase())
	{
		return;
	}
	for (const APlayerState* Other : WDGameState->PlayerArray)
	{
		const AWDPlayerState* WDPlayerState = Cast<AWDPlayerState>(Other);
		if (WDPlayerState && !WDPlayerState->IsABot() && WDPlayerState->GetTeamIndex() != INDEX_NONE && !WDPlayerState->IsAgentLocked())
		{
			return;
		}
	}
	if (GetWorldTimerManager().GetTimerRemaining(RoundTimer) > WDAgentSelect::EndDelay)
	{
		GetWorldTimerManager().SetTimer(RoundTimer, this, &ThisClass::EndAgentSelect, WDAgentSelect::EndDelay, false);
	}
}

void AWDGameMode::EndAgentSelect()
{
	AssignAgents();
	if (bPractice)
	{
		StartPractice();
	}
	else
	{
		StartRound();
	}
}

bool AWDGameMode::ChooseAgent(AWDPlayerState& Player, const UWDAgentDefinition* Agent)
{
	const AWDGameState* WDGameState = GetWDGameState();
	if (!WDGameState || !WDGameState->IsAgentSelectPhase() || Player.IsAgentLocked() || !WDGameState->CanChooseAgent(&Player, Agent))
	{
		return false;
	}
	Player.SetAgent(Agent);
	if (!Player.IsABot())
	{
		Player.LockAgent();
		ReassignBotAgents(Player.GetTeamIndex());
		CheckAgentSelectDone();
	}
	return true;
}

void AWDGameMode::ReassignBotAgents(int32 Team)
{
	const AWDGameState* WDGameState = GetWDGameState();
	if (!WDGameState)
	{
		return;
	}
	for (APlayerState* Other : WDGameState->PlayerArray)
	{
		AWDPlayerState* Bot = Cast<AWDPlayerState>(Other);
		if (Bot && Bot->IsABot() && Bot->GetTeamIndex() == Team && !WDGameState->CanChooseAgent(Bot, Bot->GetAgent()))
		{
			Bot->SetAgent(PickAgentFor(*Bot));
		}
	}
}

void AWDGameMode::ChangeAgent(AWDPlayerState& Player, const UWDAgentDefinition* Agent)
{
	if (!Agent || Player.GetAgent() == Agent)
	{
		return;
	}
	Player.SetAgent(Agent);
	Player.SetUltimatePoints(0);

	AWDCharacter* Soldier = Cast<AWDCharacter>(Player.GetPawn());
	if (Soldier && !Soldier->IsDead())
	{
		for (int32 Slot = static_cast<int32>(EWDWeaponSlot::Ability1); Slot < static_cast<int32>(EWDWeaponSlot::MAX); ++Slot)
		{
			Soldier->GetEquipment()->RemoveWeapon(static_cast<EWDWeaponSlot>(Slot));
		}
		GiveAbilities(*Soldier);
	}
}

void AWDGameMode::AssignAgents(bool bBotsOnly)
{
	const AWDGameState* WDGameState = GetWDGameState();
	if (!WDGameState)
	{
		return;
	}
	// 한 명씩 정한다. 그래야 각 선택이 다음 팀원의 선택에 반영된다
	for (APlayerState* Other : WDGameState->PlayerArray)
	{
		AWDPlayerState* WDPlayerState = Cast<AWDPlayerState>(Other);
		if (WDPlayerState && !WDPlayerState->GetAgent() && WDPlayerState->GetTeamIndex() != INDEX_NONE && (!bBotsOnly || WDPlayerState->IsABot()))
		{
			WDPlayerState->SetAgent(PickAgentFor(*WDPlayerState));
		}
	}
}

const UWDAgentDefinition* AWDGameMode::PickAgentFor(const AWDPlayerState& Player) const
{
	const AWDGameState* WDGameState = GetWDGameState();
	TArray<const UWDAgentDefinition*, TInlineAllocator<8>> Free;
	if (WDGameState)
	{
		for (const UWDAgentDefinition* Agent : WDGameState->GetAgents())
		{
			if (WDGameState->CanChooseAgent(&Player, Agent))
			{
				Free.Add(Agent);
			}
		}
	}
	return Free.IsEmpty() ? GetDefault<UWDAgentSettings>()->DefaultAgent.LoadSynchronous() : Free[FMath::RandHelper(Free.Num())];
}

bool AWDGameMode::Revive(AWDCharacter& Body, AWDCharacter* Reviver)
{
	const AWDGameState* WDGameState = GetGameState<AWDGameState>();
	AController* Controller = Body.GetController();
	AWDPlayerState* WDPlayerState = Body.GetPlayerState<AWDPlayerState>();
	if (!IsMatchInProgress() || !WDGameState || WDGameState->GetRound().Phase != EWDRoundPhase::Combat || !Body.IsDead() || !Controller || !WDPlayerState)
	{
		return false;
	}

	// 시체의 캡슐 자리(사망 때 멈춘 곳)에 선다. 시체는 다음 라운드 시작 때 치워진다.
	// 빙의를 풀고 새 병사를 잡는 사이에 전멸 판정이 끼지 않도록 한 번에 끝낸다
	const FTransform SpawnTransform(FRotator(0.f, Body.GetActorRotation().Yaw, 0.f), Body.GetActorLocation());
	Controller->UnPossess();
	RestartPlayerAtTransform(Controller, SpawnTransform);
	AWDCharacter* Revived = Cast<AWDCharacter>(Controller->GetPawn());
	if (!Revived)
	{
		UE_LOGF(LogMultiFPS, Warning, "Revive of %ls failed to spawn", *WDPlayerState->GetPlayerName());
		Controller->Possess(&Body);
		return false;
	}
	WDPlayerState->ResetVitals();
	Revived->MulticastRevived();
	UE_LOGF(LogMultiFPS, Log, "%ls revived %ls", Reviver && Reviver->GetPlayerState() ? *Reviver->GetPlayerState()->GetPlayerName() : TEXT("Cheat"), *WDPlayerState->GetPlayerName());
	return true;
}

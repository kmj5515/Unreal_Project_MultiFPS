// Copyright Epic Games, Inc. All Rights Reserved.

#include "Squad/WDSquadComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Game/WDGameState.h"
#include "Net/UnrealNetwork.h"
#include "Player/WDPlayerState.h"

namespace WDSquad
{
	/** Adds Player after the squad's players and ahead of its bots, so a player always leads over a bot. */
	void AddMember(FWDSquad& Squad, AWDPlayerState* Player)
	{
		const int32 FirstBot = Player->IsABot() ? INDEX_NONE
			: Squad.Members.IndexOfByPredicate([](const AWDPlayerState* Member) { return Member && Member->IsABot(); });
		if (FirstBot == INDEX_NONE)
		{
			Squad.Members.Add(Player);
		}
		else
		{
			Squad.Members.Insert(Player, FirstBot);
		}
	}
}

UWDSquadComponent::UWDSquadComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);

	SquadNames = {
		NSLOCTEXT("WDSquad", "Viper", "Viper"),
		NSLOCTEXT("WDSquad", "Cobra", "Cobra"),
		NSLOCTEXT("WDSquad", "Raven", "Raven"),
		NSLOCTEXT("WDSquad", "Wolf", "Wolf"),
		NSLOCTEXT("WDSquad", "Hawk", "Hawk"),
		NSLOCTEXT("WDSquad", "Bulldog", "Bulldog"),
		NSLOCTEXT("WDSquad", "Jackal", "Jackal"),
		NSLOCTEXT("WDSquad", "Falcon", "Falcon"),
		NSLOCTEXT("WDSquad", "Rhino", "Rhino"),
		NSLOCTEXT("WDSquad", "Panther", "Panther"),
	};
}

void UWDSquadComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(UWDSquadComponent, Squads);
}

UWDSquadComponent* UWDSquadComponent::Get(const UObject* WorldContextObject)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull) : nullptr;
	const AWDGameState* GameState = World ? World->GetGameState<AWDGameState>() : nullptr;
	return GameState ? GameState->GetSquadComponent() : nullptr;
}

const FWDSquad* UWDSquadComponent::FindSquad(int32 SquadId) const
{
	return Squads.FindByPredicate([SquadId](const FWDSquad& Squad) { return Squad.Id == SquadId; });
}

const FWDSquad* UWDSquadComponent::FindSquadOf(const AWDPlayerState* Player) const
{
	if (!Player)
	{
		return nullptr;
	}
	return Squads.FindByPredicate([Player](const FWDSquad& Squad) { return Squad.HasMember(Player); });
}

FWDSquad* UWDSquadComponent::FindMutableSquadOf(const AWDPlayerState* Player)
{
	return const_cast<FWDSquad*>(FindSquadOf(Player));
}

TArray<const FWDSquad*> UWDSquadComponent::GetTeamSquads(int32 Team) const
{
	TArray<const FWDSquad*> TeamSquads;
	for (const FWDSquad& Squad : Squads)
	{
		if (Squad.Team == Team)
		{
			TeamSquads.Add(&Squad);
		}
	}
	TeamSquads.Sort([](const FWDSquad& A, const FWDSquad& B) { return A.Number < B.Number; });
	return TeamSquads;
}

bool UWDSquadComponent::AreSquadmates(const AWDPlayerState* A, const AWDPlayerState* B) const
{
	const FWDSquad* Squad = FindSquadOf(A);
	return Squad && Squad->HasMember(B);
}

bool UWDSquadComponent::IsSquadLeader(const AWDPlayerState* Player) const
{
	const FWDSquad* Squad = FindSquadOf(Player);
	return Squad && Squad->GetLeader() == Player;
}

FText UWDSquadComponent::GetSquadName(const FWDSquad& Squad) const
{
	if (SquadNames.IsValidIndex(Squad.Number))
	{
		return SquadNames[Squad.Number];
	}
	return FText::Format(NSLOCTEXT("WDSquad", "Numbered", "Squad {0}"), FText::AsNumber(Squad.Number + 1));
}

EWDSquadResult UWDSquadComponent::CanJoin(const AWDPlayerState* Player, const FWDSquad& Squad) const
{
	const int32 Team = Player ? Player->GetTeamIndex() : INDEX_NONE;
	if (Team == INDEX_NONE)
	{
		return EWDSquadResult::NoTeam;
	}
	if (Squad.Team != Team)
	{
		return EWDSquadResult::WrongTeam;
	}
	if (Squad.HasMember(Player))
	{
		return EWDSquadResult::AlreadyMember;
	}
	if (Squad.bLocked)
	{
		return EWDSquadResult::Locked;
	}
	if (Squad.Members.Num() >= MaxSquadSize)
	{
		return EWDSquadResult::Full;
	}
	return EWDSquadResult::Success;
}

EWDSquadResult UWDSquadComponent::CreateSquad(AWDPlayerState* Player)
{
	const int32 Team = Player ? Player->GetTeamIndex() : INDEX_NONE;
	if (Team == INDEX_NONE)
	{
		return EWDSquadResult::NoTeam;
	}
	// Already alone in a squad of their own: a new one would be the same
	if (const FWDSquad* Current = FindSquadOf(Player); Current && Current->Members.Num() == 1)
	{
		return EWDSquadResult::AlreadyMember;
	}

	RemoveFromSquad(Player);

	FWDSquad& Squad = Squads.AddDefaulted_GetRef();
	Squad.Id = NextSquadId++;
	Squad.Team = static_cast<uint8>(Team);
	Squad.Number = FindFreeNumber(Squad.Team);
	Squad.Members.Add(Player);
	SquadsChanged();
	return EWDSquadResult::Success;
}

EWDSquadResult UWDSquadComponent::JoinSquad(AWDPlayerState* Player, int32 SquadId)
{
	const FWDSquad* Squad = FindSquad(SquadId);
	if (!Squad)
	{
		return EWDSquadResult::NotFound;
	}
	const EWDSquadResult Result = CanJoin(Player, *Squad);
	if (Result != EWDSquadResult::Success)
	{
		return Result;
	}

	// Leaving may remove a squad and move the array, so look the target up again after
	RemoveFromSquad(Player);
	if (FWDSquad* Target = const_cast<FWDSquad*>(FindSquad(SquadId)))
	{
		WDSquad::AddMember(*Target, Player);
	}
	SquadsChanged();
	return EWDSquadResult::Success;
}

EWDSquadResult UWDSquadComponent::LeaveSquad(AWDPlayerState* Player)
{
	if (!RemoveFromSquad(Player))
	{
		return EWDSquadResult::NotMember;
	}
	SquadsChanged();
	return EWDSquadResult::Success;
}

EWDSquadResult UWDSquadComponent::KickMember(AWDPlayerState* Leader, AWDPlayerState* Member)
{
	const FWDSquad* Squad = FindSquadOf(Leader);
	if (!Squad)
	{
		return EWDSquadResult::NotMember;
	}
	if (Squad->GetLeader() != Leader)
	{
		return EWDSquadResult::NotLeader;
	}
	if (Member == Leader || !Squad->HasMember(Member))
	{
		return EWDSquadResult::NotMember;
	}
	RemoveFromSquad(Member);
	SquadsChanged();
	return EWDSquadResult::Success;
}

EWDSquadResult UWDSquadComponent::PromoteMember(AWDPlayerState* Leader, AWDPlayerState* Member)
{
	FWDSquad* Squad = FindMutableSquadOf(Leader);
	if (!Squad)
	{
		return EWDSquadResult::NotMember;
	}
	if (Squad->GetLeader() != Leader)
	{
		return EWDSquadResult::NotLeader;
	}
	if (Member == Leader || !Squad->HasMember(Member))
	{
		return EWDSquadResult::NotMember;
	}
	if (Member->IsABot() && Squad->Members.ContainsByPredicate([](const AWDPlayerState* Other) { return Other && !Other->IsABot(); }))
	{
		return EWDSquadResult::BotCannotLead;
	}
	// The new leader goes first; everyone else keeps their place
	Squad->Members.Remove(Member);
	Squad->Members.Insert(Member, 0);
	SquadsChanged();
	return EWDSquadResult::Success;
}

EWDSquadResult UWDSquadComponent::SetSquadLocked(AWDPlayerState* Leader, bool bLocked)
{
	FWDSquad* Squad = FindMutableSquadOf(Leader);
	if (!Squad)
	{
		return EWDSquadResult::NotMember;
	}
	if (Squad->GetLeader() != Leader)
	{
		return EWDSquadResult::NotLeader;
	}
	if (Squad->bLocked != bLocked)
	{
		Squad->bLocked = bLocked;
		SquadsChanged();
	}
	return EWDSquadResult::Success;
}

void UWDSquadComponent::AutoAssign(AWDPlayerState* Player)
{
	if (!bAutoAssignSquads || !Player || Player->GetTeamIndex() == INDEX_NONE || FindSquadOf(Player))
	{
		return;
	}

	// Fill the squads there are before making new ones
	const FWDSquad* Best = nullptr;
	for (const FWDSquad* Squad : GetTeamSquads(Player->GetTeamIndex()))
	{
		if (CanJoin(Player, *Squad) == EWDSquadResult::Success && (!Best || Squad->Members.Num() > Best->Members.Num()))
		{
			Best = Squad;
		}
	}
	if (Best)
	{
		JoinSquad(Player, Best->Id);
	}
	else
	{
		CreateSquad(Player);
	}
}

void UWDSquadComponent::AddPlayer(AWDPlayerState* Player)
{
	if (!Player)
	{
		return;
	}
	Player->OnTeamChanged.AddUniqueDynamic(this, &ThisClass::HandlePlayerTeamChanged);
	AutoAssign(Player);
}

void UWDSquadComponent::RemovePlayer(AWDPlayerState* Player)
{
	if (!Player)
	{
		return;
	}
	Player->OnTeamChanged.RemoveDynamic(this, &ThisClass::HandlePlayerTeamChanged);
	if (RemoveFromSquad(Player))
	{
		SquadsChanged();
	}
}

void UWDSquadComponent::HandlePlayerTeamChanged(AWDPlayerState* Player, FGenericTeamId NewTeamId)
{
	// A squad holds one team only
	const FWDSquad* Squad = FindSquadOf(Player);
	if (Squad && Squad->Team != Player->GetTeamIndex())
	{
		RemoveFromSquad(Player);
		SquadsChanged();
	}
	AutoAssign(Player);
}

bool UWDSquadComponent::RemoveFromSquad(AWDPlayerState* Player)
{
	const int32 SquadIndex = Squads.IndexOfByPredicate([Player](const FWDSquad& Squad) { return Squad.HasMember(Player); });
	if (SquadIndex == INDEX_NONE)
	{
		return false;
	}

	// Removing keeps the order, so the next member to have joined leads when the leader goes
	FWDSquad& Squad = Squads[SquadIndex];
	Squad.Members.Remove(Player);
	if (Squad.Members.IsEmpty())
	{
		Squads.RemoveAt(SquadIndex);
	}
	return true;
}

int32 UWDSquadComponent::FindFreeNumber(uint8 Team) const
{
	int32 Number = 0;
	while (Squads.ContainsByPredicate([Team, Number](const FWDSquad& Squad) { return Squad.Team == Team && Squad.Number == Number; }))
	{
		++Number;
	}
	return Number;
}

void UWDSquadComponent::SquadsChanged()
{
	if (AActor* Owner = GetOwner())
	{
		Owner->ForceNetUpdate();
	}
	OnRep_Squads();
}

void UWDSquadComponent::OnRep_Squads()
{
	OnSquadsChanged.Broadcast(this);
}

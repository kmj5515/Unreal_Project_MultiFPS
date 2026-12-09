// Copyright Epic Games, Inc. All Rights Reserved.

// 연습장: 라운드 대신 끝나지 않는 전투 단계. 사고팔기는 언제든 무료, 죽으면 곧 다시 선다.

#include "Game/WDGameMode.h"
#include "AI/WDBotController.h"
#include "Character/WDCharacter.h"
#include "Components/CapsuleComponent.h"
#include "Game/WDBomb.h"
#include "Game/WDGameState.h"
#include "MultiFPS.h"
#include "NavigationSystem.h"
#include "Player/WDPlayerController.h"
#include "Player/WDPlayerState.h"
#include "TimerManager.h"

void AWDGameMode::SettleMoney(AWDPlayerState& Player, int32 NewMoney)
{
	Player.SetMoney(bPractice ? MaxMoney : NewMoney);
}

void AWDGameMode::StartPractice()
{
	AWDGameState* WDGameState = GetWDGameState();
	if (!WDGameState || !IsMatchInProgress())
	{
		return;
	}
	GetWorldTimerManager().ClearTimer(RoundTimer);

	// 사람이 공격 팀이어야 폭탄을 들고 설치할 수 있다. 연습 봇은 그 상대 팀에 넣는다
	FWDRoundInfo Practice;
	Practice.Phase = EWDRoundPhase::Combat;
	Practice.Number = 1;
	Practice.AttackingTeam = 0;
	for (const APlayerState* Player : WDGameState->PlayerArray)
	{
		const AWDPlayerState* WDPlayer = Cast<AWDPlayerState>(Player);
		if (WDPlayer && !WDPlayer->IsABot() && WDPlayer->GetTeamIndex() >= 0 && WDPlayer->GetTeamIndex() < NumTeams)
		{
			Practice.AttackingTeam = WDPlayer->GetTeamIndex();
			break;
		}
	}
	WDGameState->SetRound(Practice, -1.0);

	TArray<AController*> Fighters;
	GatherFighters(Fighters);
	for (AController* Controller : Fighters)
	{
		if (!Controller->GetPawn())
		{
			RestartPlayer(Controller);
		}
	}
	SpawnBomb();
	UE_LOGF(LogMultiFPS, Log, "Practice range: %ls attacks", *AWDGameState::GetTeamName(Practice.AttackingTeam).ToString());
}

void AWDGameMode::SchedulePracticeRespawn(AController& Controller)
{
	FTimerHandle Handle;
	GetWorldTimerManager().SetTimer(Handle, FTimerDelegate::CreateWeakLambda(this, [this, Weak = TWeakObjectPtr<AController>(&Controller)]()
	{
		if (AController* Fighter = Weak.Get())
		{
			RespawnPracticeFighter(*Fighter);
		}
	}), FMath::Max(PracticeRespawnDelay, KINDA_SMALL_NUMBER), false);
}

void AWDGameMode::RespawnPracticeFighter(AController& Controller)
{
	AWDGameState* WDGameState = GetWDGameState();
	if (!bPractice || !WDGameState || !IsMatchInProgress())
	{
		return;
	}
	// 시체를 치워야 새 폰이 생긴다(RestartPlayer는 남은 폰을 다시 쓴다)
	if (APawn* Body = Controller.GetPawn())
	{
		const AWDCharacter* Soldier = Cast<AWDCharacter>(Body);
		if (Soldier && !Soldier->IsDead())
		{
			return;
		}
		Controller.UnPossess();
		Body->Destroy();
	}
	// 체력은 PlayerState에 남아 있다(라운드라면 StartRound가 채움)
	if (AWDPlayerState* WDPlayerState = Controller.GetPlayerState<AWDPlayerState>())
	{
		WDPlayerState->ResetVitals();
	}

	AWDBotController* Bot = Cast<AWDBotController>(&Controller);
	if (Bot && Bot->GetPracticeDrill() != EWDPracticeDrill::None)
	{
		RestartPlayerAtTransform(Bot, Bot->GetPracticeAnchor());
		return;
	}
	RestartPlayer(&Controller);
	if (Bot)
	{
		Bot->BuyLoadout(FWDBuyBudget());
	}
	else if (!WDGameState->GetBomb())
	{
		ResetPracticeBomb();
	}
}

AWDBomb* AWDGameMode::SpawnBombFor(AWDCharacter& Carrier)
{
	AWDGameState* WDGameState = GetWDGameState();
	if (!WDGameState || !BombClass)
	{
		return nullptr;
	}
	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AWDBomb* Bomb = GetWorld()->SpawnActor<AWDBomb>(BombClass, Carrier.GetActorTransform(), SpawnParams);
	if (Bomb)
	{
		WDGameState->SetBomb(Bomb);
		Bomb->GiveTo(Carrier);
	}
	return Bomb;
}

void AWDGameMode::GivePracticeBomb(AWDCharacter& Carrier)
{
	AWDGameState* WDGameState = GetWDGameState();
	if (!WDGameState || Carrier.IsDead())
	{
		return;
	}
	GetWorldTimerManager().ClearTimer(PracticeBombTimer);
	// 설치된 폭탄도 치운다. 도화선 타이머는 폭탄과 함께 사라진다
	if (AWDBomb* OldBomb = WDGameState->GetBomb())
	{
		WDGameState->SetBomb(nullptr);
		OldBomb->Destroy();
	}
	FWDRoundInfo Round = WDGameState->GetRound();
	if (Round.bBombPlanted)
	{
		Round.bBombPlanted = false;
		WDGameState->SetRound(Round, -1.0);
	}
	SpawnBombFor(Carrier);
}

void AWDGameMode::FinishPracticeBomb()
{
	AWDGameState* WDGameState = GetWDGameState();
	if (!WDGameState)
	{
		return;
	}
	// 도화선 시계를 끄고 결과를 잠시 보여 준 뒤 새 폭탄
	FWDRoundInfo Round = WDGameState->GetRound();
	Round.bBombPlanted = false;
	WDGameState->SetRound(Round, -1.0);
	GetWorldTimerManager().SetTimer(PracticeBombTimer, this, &ThisClass::ResetPracticeBomb, FMath::Max(PracticeBombResetDelay, KINDA_SMALL_NUMBER), false);
}

void AWDGameMode::ResetPracticeBomb()
{
	const AWDGameState* WDGameState = GetWDGameState();
	if (!WDGameState)
	{
		return;
	}
	for (const APlayerState* Player : WDGameState->PlayerArray)
	{
		const AWDPlayerState* WDPlayer = Cast<AWDPlayerState>(Player);
		AWDCharacter* Soldier = WDPlayer && !WDPlayer->IsABot() && WDGameState->IsAttacking(WDPlayer->GetTeamIndex()) ? WDPlayer->GetPawn<AWDCharacter>() : nullptr;
		if (Soldier && !Soldier->IsDead())
		{
			GivePracticeBomb(*Soldier);
			return;
		}
	}
	// 모두 죽어 있으면 다시 설 때 준다(RespawnPracticeFighter)
	if (AWDBomb* OldBomb = WDGameState->GetBomb())
	{
		GetWDGameState()->SetBomb(nullptr);
		OldBomb->Destroy();
	}
}

AWDBotController* AWDGameMode::AddPracticeBot(EWDPracticeDrill Drill, const FTransform& Anchor)
{
	const AWDGameState* WDGameState = GetWDGameState();
	if (!WDGameState)
	{
		return nullptr;
	}
	if (Bots.Num() >= MaxPracticeBots)
	{
		UE_LOGF(LogMultiFPS, Warning, "Practice range already has %d bots", Bots.Num());
		return nullptr;
	}
	AWDBotController* Bot = AddBot(static_cast<uint8>(GetOpponent(WDGameState->GetRound().AttackingTeam)));
	if (!Bot)
	{
		return nullptr;
	}
	Bot->SetPracticeDrill(Drill, Anchor);
	if (Drill != EWDPracticeDrill::None)
	{
		RestartPlayerAtTransform(Bot, Anchor);
	}
	else
	{
		RestartPlayer(Bot);
		Bot->BuyLoadout(FWDBuyBudget());
	}
	return Bot;
}

bool AWDGameMode::FindPracticeSpot(const AController& Requester, FTransform& OutSpot) const
{
	UWorld* World = GetWorld();
	FVector ViewLocation;
	FRotator ViewRotation;
	Requester.GetPlayerViewPoint(ViewLocation, ViewRotation);
	const FVector Direction = ViewRotation.Vector();

	FCollisionQueryParams Params(SCENE_QUERY_STAT(WDPracticeSpot), false, Requester.GetPawn());
	FHitResult Hit;
	FVector Spot = ViewLocation + Direction * PracticeSpotRange;
	if (World->LineTraceSingleByChannel(Hit, ViewLocation, Spot, ECC_Visibility, Params))
	{
		// 벽에 맞았으면 벽에 박히지 않게 조금 앞
		Spot = Hit.ImpactPoint - Direction.GetSafeNormal2D() * 60.f;
	}
	// 바닥으로 내린다
	constexpr float DropDepth = 5000.f;
	if (!World->LineTraceSingleByChannel(Hit, Spot + FVector::UpVector * 50.f, Spot - FVector::UpVector * DropDepth, ECC_Visibility, Params))
	{
		return false;
	}
	Spot = Hit.ImpactPoint;
	if (const UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World))
	{
		FNavLocation NavSpot;
		if (Navigation->ProjectPointToNavigation(Spot, NavSpot, FVector(200.f, 200.f, 300.f)))
		{
			Spot = NavSpot.Location;
		}
	}

	const ACharacter* PawnDefaults = DefaultPawnClass ? Cast<ACharacter>(DefaultPawnClass->GetDefaultObject()) : nullptr;
	const float HalfHeight = PawnDefaults && PawnDefaults->GetCapsuleComponent() ? PawnDefaults->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 90.f;
	const FVector ToRequester = (ViewLocation - Spot).GetSafeNormal2D();
	const FRotator Facing(0.f, ToRequester.IsNearlyZero() ? ViewRotation.Yaw + 180.f : ToRequester.Rotation().Yaw, 0.f);
	OutSpot = FTransform(Facing, Spot + FVector::UpVector * (HalfHeight + 5.f));
	return true;
}

void AWDGameMode::HandlePracticeCommand(AWDPlayerController& Requester, EWDPracticeCommand Command)
{
	if (!bPractice || !IsMatchInProgress())
	{
		return;
	}
	switch (Command)
	{
	case EWDPracticeCommand::AddStandingTarget:
	case EWDPracticeCommand::AddMovingTarget:
	{
		FTransform Spot;
		if (FindPracticeSpot(Requester, Spot))
		{
			AddPracticeBot(Command == EWDPracticeCommand::AddMovingTarget ? EWDPracticeDrill::Strafe : EWDPracticeDrill::Stand, Spot);
		}
		break;
	}
	case EWDPracticeCommand::AddFightingBot:
		AddPracticeBot(EWDPracticeDrill::None, FTransform::Identity);
		break;
	case EWDPracticeCommand::RemoveBots:
		for (AWDBotController* Bot : TArray<TObjectPtr<AWDBotController>>(Bots))
		{
			RemoveBot(Bot);
		}
		break;
	case EWDPracticeCommand::GiveBomb:
		if (AWDCharacter* Soldier = Requester.GetPawn<AWDCharacter>())
		{
			GivePracticeBomb(*Soldier);
		}
		break;
	default:
		break;
	}
}

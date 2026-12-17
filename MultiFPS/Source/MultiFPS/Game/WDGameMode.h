// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameMode.h"
#include "Game/WDEconomyTypes.h"
#include "GenericTeamAgentInterface.h"
#include "Progression/WDProgressionTypes.h"
#include "Game/WDMatchMode.h"
#include "AI/WDBotSkill.h"
#include "Game/WDPractice.h"
#include "WDGameMode.generated.h"

enum class EWDDeathCause : uint8;
enum class EWDRoundEndReason : uint8;
enum class EWDTeamChangeResult : uint8;
enum class EWDWeaponSlot : uint8;

class AWDBomb;
class AWDBotController;
class AWDPlayerController;
class ANavigationData;
class UWDBotSquad;
class AWDCharacter;
class AWDGameState;
class AWDPlayerState;
class AWDWeapon;
class APlayerStart;
class UWDAgentDefinition;
class UWDLoadout;
class UWDWeaponCatalog;

/** 매치 길이와 라운드 진행 규칙. 게임 모드가 이름 붙인 묶음으로 가진다 (AWDGameMode::RulesPresets). */
USTRUCT(BlueprintType)
struct FWDRoundRules
{
	GENERATED_BODY()

	/** 매치를 이기는 라운드 승수. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rules", meta = (ClampMin = "1"))
	int32 RoundsToWin = 13;

	/** 진영을 바꾸기 전까지의 라운드 수. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rules", meta = (ClampMin = "1"))
	int32 RoundsPerHalf = 12;

	/**
	 * 두 팀이 모두 승리 1라운드 전이면 한 팀이 2라운드 앞설 때까지 매치가 이어지며 매 라운드 진영을 바꾼다.
	 * 꺼면 RoundsToWin에 먼저 닿은 팀이 이긴다.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rules")
	bool bOvertime = true;

	/** 아무도 RoundsToWin에 못 닿아도 이 라운드 수가 지나면 매치가 끝나고 점수가 높은 팀이 이긴다 (같으면 무승부). 0이면 제한 없음. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rules", meta = (ClampMin = "0"))
	int32 MaxRounds = 0;

	/** 동전 던지기로 먼저 공격할 팀을 정한다. 꺼면 첫 번째 팀이 공격한다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rules")
	bool bRandomFirstAttackers = false;

	/** 첫 라운드 전 요원을 고르는 시간. 0이면 건너뛰고 게임 모드가 모두에게 골라 준다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rules", meta = (ClampMin = "0", Units = "s"))
	float AgentSelectTime = 30.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rules", meta = (ClampMin = "0", Units = "s"))
	float BuyTime = 30.f;

	/** 이 시간이 다 되면 수비 팀이 이긴다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rules", meta = (ClampMin = "1", Units = "s"))
	float RoundTime = 100.f;

	/** 다음 라운드 전에 결과를 보여주는 시간. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rules", meta = (ClampMin = "0", Units = "s"))
	float RoundEndTime = 7.f;

	/** 하프 시작 때와 참가했을 때 모든 플레이어가 가지는 돈. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rules", meta = (ClampMin = "0"))
	int32 StartingMoney = 800;

	/** 연장전 각 라운드 시작 때 모든 플레이어가 가지는 돈. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rules", meta = (ClampMin = "0"))
	int32 OvertimeMoney = 5000;
};

/**
 * 공격·수비 두 팀의 라운드 규칙 (서버 전용). 참가한 플레이어를 인원이 적은 팀에 넣는다.
 * 워밍업 뒤 라운드가 시작되면 모두 자기 진영의 PlayerStart(AWDGameState::AttackStartTag 또는 DefenseStartTag)에서
 * 스폰해 구매 단계 동안 묶여 있다가 RoundTime 동안 싸운다.
 * 폭탄 지점(AWDBombSite)이 있는 레벨에서는 매 라운드 공격 팀 한 명이 폭탄(AWDBomb)을 받는다. 폭발하면 공격 팀이,
 * 해체하거나 설치 전에 시간이 다 되면 수비 팀이 이긴다. 폭탄이 없으면 적이 모두 죽은 팀이 라운드를 이기되,
 * 설치된 뒤에는 수비 팀이 해체해야 한다. 라운드 중에는 리스폰이 없고 죽은 사람은 살아 있는 팀원을 관전한다.
 * 생존자는 진영이 바뀔 때를 빼고 무기를 다음 라운드로 가져간다. 승리 점수에 먼저 닿은 팀(또는 규칙의 MaxRounds 뒤
 * 점수가 높은 팀. FWDRoundRules 참고)이 매치를 이기고, PostMatchDuration 뒤 로비에서 시작한 매치면 모두 로비로
 * 돌아가고(AWDLobbyGameMode) 아니면 레벨을 다시 시작한다. 로비에서 시작한 매치는 플레이어를 한 팀
 * (AWDLobbyGameMode::PlayersTeam)에 두고 봇과 겨루며, 나중에 들어온 플레이어도 팀 정원까지 같은 팀이 된다.
 *
 * 규칙은 RulesPresets의 프리셋이다: URL 옵션 Rules (예: ?Rules=Full), 없으면 DefaultRules.
 * 모두 DefaultLoadout으로 스폰하고 구매 단계에 무기 카탈로그에서 나머지를 산다 (BuyWeapon). 그 구매 단계에 산 것은
 * 되팔 수 있다. 하프마다 규칙의 StartingMoney(연장전은 매 라운드 OvertimeMoney)로 시작하고, 킬과 매 라운드 끝에
 * 돈을 받으며 연패할수록 더 받는다. 최대 MaxMoney.
 * 한 팀은 MaxTeamSize명 (5대5), 게임은 두 팀을 합친 수까지. 플레이어가 있는 동안 봇이 BotFillTeamSize까지 팀을 채우고
 * 새 플레이어가 들어오면 자리를 내준다.
 */
UCLASS(Config = Game)
class MULTIFPS_API AWDGameMode : public AGameMode
{
	GENERATED_BODY()

public:
	AWDGameMode();

	/** 규칙 프리셋을 지정하는 URL 옵션. */
	static const TCHAR* RulesOption;

	virtual void HandleStartingNewPlayer_Implementation(APlayerController* NewPlayer) override;
	virtual bool ShouldSpawnAtStartSpot(AController* Player) override;
	virtual AActor* ChoosePlayerStart_Implementation(AController* Player) override;
	virtual bool PlayerCanRestart_Implementation(APlayerController* Player) override;
	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	virtual void InitGameState() override;
	virtual void BeginPlay() override;
	virtual void SetPlayerDefaults(APawn* PlayerPawn) override;
	virtual void Logout(AController* Exiting) override;

	/**
	 * Controller의 플레이어를 Team으로 옮긴다. 게임 상태가 허용하고(AWDGameState::CheckTeamChange) 최근
	 * TeamChangeCooldown 안에 팀을 바꾸지 않았을 때만. 살아 있는 병사는 사망 없이 게임에서 빠지고 다음 라운드부터 다시 플레이한다.
	 */
	EWDTeamChangeResult RequestTeamChange(AController* Controller, int32 Team);

	/**
	 * Controller의 플레이어를 Team에 넣는다. 살아 있는 병사는 빼고, 그 사람을 관전하던 사람은 다른 대상으로 옮기며,
	 * 봇으로 팀을 다시 채우고 알린다. 서버가 옮기는 경우 bBalancing. 검사는 하지 않으며
	 * 누가 옮길지는 RequestTeamChange와 BalanceTeams가 정한다.
	 */
	void MoveToTeam(AController& Controller, int32 Team, bool bBalancing);
	virtual void GetSeamlessTravelActorList(bool bToTransition, TArray<AActor*>& ActorList) override;

	/**
	 * 캐릭터의 체력이 0이 되면 호출한다. DamageInstigator는 플레이어면 킬러의 PlayerState,
	 * DamageCauser는 무기나 수류탄이면 킬러의 폰.
	 */
	void CharacterDied(AWDCharacter* Victim, AActor* DamageInstigator, AActor* DamageCauser);

	/** Player에게 Reason의 보상을 MaxMoney 한도로 지급하고, 경험치와 함께 매치 기록에 더한 뒤 알린다. */
	void RewardPlayer(AWDPlayerState* Player, EWDRewardReason Reason);

	/** RewardPlayer와 같되 Reason의 금액 대신 Amount를 지급한다. */
	void PayPlayer(AWDPlayerState* Player, EWDRewardReason Reason, int32 Amount);

	/**
	 * 캐릭터의 플레이어가 무기 카탈로그에서 WeaponClass를 새로 사서 슬롯의 기존 무기 대신 즉시 든다.
	 * 구매 단계에서만 가능하다. 이번 구매 단계에 산 무기를 바꾸는 경우 먼저 환불한다.
	 */
	EWDBuyResult BuyWeapon(AWDCharacter& Character, TSubclassOf<AWDWeapon> WeaponClass);

	/**
	 * 이번 구매 단계에 Slot에 산 무기를 산 값에 되팔고 대체됐던 무기를 돌려준다.
	 * 능력 슬롯이면 이번 구매 단계에 산 충전을 모두 되판다.
	 */
	EWDBuyResult SellWeapon(AWDCharacter& Character, EWDWeaponSlot Slot);

	/** 요원의 Slot 능력 충전을 1회 산다(FWDAgentAbility::Price). 최대 충전(MagazineSize)이면 안 된다. 구매 단계에서만. */
	EWDBuyResult BuyAbilityCharge(AWDCharacter& Character, EWDWeaponSlot Slot);

	/**
	 * 캐릭터의 플레이어가 카탈로그의 Armors[Index]를 지금 방어구 대신 산다. 지금 것이 같거나 더 좋으면 안 된다.
	 * 구매 단계에서만 가능하다. 이번 구매 단계에 산 방어구를 바꾸는 경우 먼저 환불한다.
	 */
	EWDBuyResult BuyArmor(AWDCharacter& Character, int32 Index);

	/** 이번 구매 단계에 산 방어구를 산 값에 되팔고 원래 방어구를 돌려준다. */
	EWDBuyResult SellArmor(AWDCharacter& Character);

	/**
	 * Buyer가 돈을 내고 같은 팀 Recipient의 빈 슬롯에 WeaponClass를 준다(봇 팀 경제의 무기 사 주기). 받은 무기는 되팔 수 없다.
	 * 구매 단계에서만.
	 */
	EWDBuyResult BuyWeaponFor(AWDCharacter& Buyer, AWDCharacter& Recipient, TSubclassOf<AWDWeapon> WeaponClass);

	/** Team이 이번 라운드를 지면 한 사람이 받을 돈(연패 보너스 포함). */
	int32 GetLossIncome(int32 Team) const;

	/** Team이 지금까지 이어서 진 라운드 수. 지난 라운드를 이겼으면 0. */
	int32 GetLossStreak(int32 Team) const { return Team >= 0 && Team < NumTeams ? LossStreaks[Team] : 0; }

	const FWDRoundRules& GetRules() const { return Rules; }

	/** Reason이 지급하는 금액. 없으면 0. */
	int32 GetReward(EWDRewardReason Reason) const;

	/** Reason이 매치 기록에 더하는 것: 경험치와 횟수. */
	FWDMatchProgress GetRewardProgress(EWDRewardReason Reason) const;

	/** 진행 중인 매치를 WinningTeam의 승리로 끝낸다. 무승부는 INDEX_NONE. */
	void FinishMatch(int32 WinningTeam);

	/**
	 * Controller의 플레이어가 자기 팀의 항복에 투표한다. 첫 표가 SurrenderVoteTime 동안 이어지는 투표를 열고,
	 * 팀 플레이어 전원이 투표하면(봇은 따라간다) 상대 팀이 이긴다. 팀은 각 투표와 투표 만료를 통보받는다.
	 */
	void VoteSurrender(AController* Controller);

	/** 전투 중인 라운드를 Winner의 승리로 끝낸다. */
	void EndRound(int32 Winner, EWDRoundEndReason Reason);

	/** 폭탄이 호출한다. 도화선이 라운드 시간을 대신하고 공격 팀이 설치 보상을 받는다. */
	void HandleBombPlanted(AWDBomb& Bomb, AWDCharacter& Planter);
	void HandleBombDefused(AWDBomb& Bomb, AWDCharacter& Defuser);
	void HandleBombDetonated(AWDBomb& Bomb);

	/** 요원 선택 단계에서 Player가 Agent로 확정한다(결정 버튼). 확정은 되돌릴 수 없다. 게임 상태가 허용할 때만 (AWDGameState::CanChooseAgent). */
	bool ChooseAgent(AWDPlayerState& Player, const UWDAgentDefinition* Agent);

	/** 언제든 Player의 요원을 Agent로 바꾼다. 살아 있는 병사의 능력도 충전 없이 즉시 바뀐다. */
	void ChangeAgent(AWDPlayerState& Player, const UWDAgentDefinition* Agent);

	/**
	 * 전투 중, 아직 그 플레이어의 몸인 시체(Body)를 그 자리에 되살린다. 시체는 남고 같은 플레이어에게 새 병사가 생긴다
	 * (기본 무기 · 사망 때 남은 능력 충전 · 체력 가득, 방어구 없음). 되살렸으면 true.
	 */
	bool Revive(AWDCharacter& Body, AWDCharacter* Reviver);

	const TArray<TObjectPtr<AWDBotController>>& GetBots() const { return Bots; }

	/** Team 봇들의 역할을 나누는 분대. 처음 부를 때 만든다. 팀 번호가 틀리면 null. */
	UWDBotSquad* GetBotSquad(int32 Team);

	/** 봇 난이도. URL 옵션 BotSkill(WDBotSkill::Option), 없으면 UWDBotSkillSettings::DefaultSkill. */
	EWDBotSkill GetBotSkill() const { return BotSkill; }
	const FWDBotSkillLevel& GetBotSkillLevel() const;
	/** 모든 봇에 바로 적용한다(치트 WDBotSkill). */
	void SetBotSkill(EWDBotSkill Skill);

	/** 연습장(WDPractice::Option): 라운드 · 시간 제한 없이 언제든 무료로 사고, 능력은 곧 다시 차며, 죽으면 곧 되살아난다. */
	bool IsPractice() const { return bPractice; }

	/** 메인 메뉴가 바로 연 봇전 URL 옵션. 로비 없이 빈자리를 봇이 채우고, 끝나면 메인 메뉴로 돌아간다. */
	static const TCHAR* FromMenuOption;
	/** 서버. 연습장에서 Requester가 게임 메뉴로 보낸 요청. 연습장이 아니면 무시한다. */
	void HandlePracticeCommand(AWDPlayerController& Requester, EWDPracticeCommand Command);

protected:
	virtual bool ReadyToStartMatch_Implementation() override;
	virtual void HandleMatchIsWaitingToStart() override;
	virtual void HandleMatchHasStarted() override;
	virtual void HandleMatchHasEnded() override;

	/** 결과 뒤: 매치를 시작한 로비로 돌아가거나 레벨을 다시 시작한다. */
	void FinishMatch();

	AWDGameState* GetWDGameState() const;

	/**
	 * 구매 단계로 다음 라운드를 시작한다: 시체를 치우고, 생존자는 체력을 채워 무기를 든 채 자기 진영 스폰으로 돌리고,
	 * 나머지는 새로 스폰한다. 진영을 바꿀 때는 모두 처음부터 시작한다.
	 */
	void StartRound();
	/**
	 * StartRound의 스폰을 프레임마다 RespawnsPerTick명씩 나눈다. 병사 하나가 무기 액터 여럿과 함께 생겨 약 8ms라
	 * 10명을 한 프레임에 만들면 라운드 시작마다 77ms 끊겼다. 다 만들면 FinishRoundSetup.
	 */
	void ContinueRoundRespawns();
	/** 모두 스폰된 뒤: 능력 충전 · 봇 구매 · 폭탄. */
	void FinishRoundSetup();
	/** 이번 라운드에 뛰는 컨트롤러(팀이 있고 관전 전용이 아님). */
	void GatherFighters(TArray<AController*>& OutFighters) const;
	/** 첫 라운드 전: 봇은 바로 정하고, 사람이 모두 고르거나 AgentSelectTime이 지나면 첫 라운드를 시작한다. */
	void StartAgentSelect();
	void EndAgentSelect();
	/** 서버. 팀에 속하고 요원이 없는 플레이어에게 CanChooseAgent가 허용하는 범위에서 무작위 요원을 준다. */
	void AssignAgents(bool bBotsOnly = false);
	/** 사람이 고른 뒤: 그 요원과 겹쳐 규칙을 어기게 된 Team의 봇만 다른 요원으로 바꾼다. */
	void ReassignBotAgents(int32 Team);
	/** 팀의 사람이 모두 확정했으면 잠시 뒤 요원 선택을 끝낸다. */
	void CheckAgentSelectDone();
	/** Player가 고를 수 있는 무작위 요원. 명단이 없으면 UWDAgentSettings::DefaultAgent. */
	const UWDAgentDefinition* PickAgentFor(const AWDPlayerState& Player) const;

	/** 구매 단계가 끝났다. */
	void BeginCombat();
	void HandleRoundTimeUp();
	/** 결과 표시가 끝났다: 다음 라운드 또는 매치 종료. */
	void HandleRoundEndOver();

	/** 1부터 센 라운드 Number의 공격 팀. FirstAttackers에서 시작해 하프마다, 연장전은 매 라운드 진영을 바꾼다. */
	int32 GetAttackingTeam(int32 Number) const;
	int32 GetDefendingTeam() const;
	static int32 GetOpponent(int32 Team) { return (Team + 1) % NumTeams; }

	/** Character가 지금 사고팔 수 없는 이유. 가능하면 비어 있다. OutTrader는 그 PlayerState. */
	TOptional<EWDBuyResult> CheckTrader(const AWDCharacter& Character, AWDPlayerState*& OutTrader) const;

	/** 플레이어가 있는데 살아 있는 사람이 없는 팀이 있으면 라운드를 끝낸다. 아무 때나 호출해도 안전하다. */
	void CheckElimination();

	/** 라운드용 새 폭탄을 무작위 살아 있는 공격 팀에게 들려준다. */
	void SpawnBomb();
	/** 새 폭탄을 Carrier에게 들려 라운드 폭탄으로 정한다. */
	AWDBomb* SpawnBombFor(AWDCharacter& Carrier);

	/** 서버. 플레이어 요원의 능력을 Character의 능력 슬롯에 넣고 전에 쓰던 충전량은 유지한다. */
	void GiveAbilities(AWDCharacter& Character);

	/** 서버. 새 라운드를 위해 살아 있는 병사의 능력을 라운드당 충전량까지 채운다. */
	void GrantRoundAbilityCharges(AWDCharacter& Character);

	/** 서버. Player가 요원의 궁극기 비용까지 Points를 얻는다. 비용에 닿으면 충전된다. */
	void AddUltimatePoints(AWDPlayerState* Player, int32 Points);
	/** 서버. Player의 살아 있는 병사의 궁극기를 점수가 찼을 때 충전한다. */
	void ChargeUltimate(AWDPlayerState& Player);

	/** 모든 플레이어에게 팀의 라운드 승패 보상을 지급하고 팀별 연패를 센다. */
	void PayRoundIncome(int32 Winner);

	/** 인원이 가장 적은 팀을 고른다. 자리를 내주는 봇은 제외하고 같으면 팀 번호가 낮은 쪽. */
	uint8 ChooseTeamFor(const AWDPlayerState* PlayerState) const;

	/**
	 * 어떤 팀이 다른 팀보다 MaxTeamImbalance명 넘게 많으면 가장 큰 팀에서 가장 작은 팀으로 옮긴다.
	 * 살아 있는 병사가 없는 플레이어만 옮겨 전투 중인 사람은 건드리지 않고, 나머지는 죽을 때 옮긴다.
	 * 그중 Preferred가 먼저, 그다음 나중에 들어온 순.
	 */
	void BalanceTeams(const AController* Preferred = nullptr);

	/** 각 팀이 BotFillTeamSize가 되도록 봇을 넣고 빼며, 플레이어가 없으면 모두 뺀다. Leaving은 세지 않는다. */
	void UpdateBots(const AController* Leaving = nullptr);
	AWDBotController* AddBot(uint8 Team);
	void RemoveBot(AWDBotController* Bot);

	/** DamageCauser로 죽인 원인. 무기면 무기 이름도. */
	static EWDDeathCause ClassifyDamageCauser(const AActor* DamageCauser, FText& OutWeaponName);

	/** LostPlayer를 관전하던 플레이어를 다른 팀원으로 옮긴다. */
	void NotifySpectatorsOfLoss(const AWDPlayerState* LostPlayer);

	void LoadWeaponCatalog();
	void LoadAgents();

	/** 경제가 정한 Player의 새 돈. 연습장은 돈이 줄지 않도록 늘 MaxMoney로 둔다. */
	void SettleMoney(AWDPlayerState& Player, int32 NewMoney);

	/** 요원 선택 뒤 라운드 대신: 끝나지 않는 전투 단계로 플레이어를 공격 팀에 세우고 폭탄을 준다. */
	void StartPractice();
	/** 연습장의 죽음: PracticeRespawnDelay 뒤 시체를 치우고 다시 세운다. 표적 봇은 놓였던 자리에. */
	void SchedulePracticeRespawn(AController& Controller);
	void RespawnPracticeFighter(AController& Controller);
	/** 있던 폭탄을 치우고 Carrier에게 새 폭탄을 준다. */
	void GivePracticeBomb(AWDCharacter& Carrier);
	/** 해체 · 폭발 뒤: 라운드는 그대로 두고 잠시 뒤 공격 팀 플레이어에게 새 폭탄을 준다. */
	void FinishPracticeBomb();
	void ResetPracticeBomb();
	/** 연습장 적 봇을 넣는다. Drill이 None이 아니면 Anchor에 세운 표적. */
	AWDBotController* AddPracticeBot(EWDPracticeDrill Drill, const FTransform& Anchor);
	/** Requester가 바라보는 바닥에서 표적을 세울 자리. 그 자리에서 Requester를 바라본다. */
	bool FindPracticeSpot(const AController& Requester, FTransform& OutSpot) const;

	/** 연습장에서 죽은 뒤 다시 서기까지. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Practice", meta = (ClampMin = "0", Units = "s"))
	float PracticeRespawnDelay = 2.f;

	/** 연습장에서 쓴 능력이 한 번 다시 차기까지. 궁극기도 같다. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Practice", meta = (ClampMin = "0.1", Units = "s"))
	float PracticeAbilityRecharge = 3.f;

	/** 해체 · 폭발 결과를 보여 준 뒤 새 폭탄을 주기까지. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Practice", meta = (ClampMin = "0", Units = "s"))
	float PracticeBombResetDelay = 3.f;

	/** 바라보는 곳에 표적을 세울 수 있는 가장 먼 거리. 더 멀거나 허공이면 이만큼 앞 바닥. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Practice", meta = (ClampMin = "100", Units = "cm"))
	float PracticeSpotRange = 4000.f;

	/** 연습장에 함께 둘 수 있는 봇 수(표적 포함). 봇마다 병사 · 무기 액터가 생겨 끝없이 늘지 않게. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Practice", meta = (ClampMin = "1"))
	int32 MaxPracticeBots = 12;

	/** 공격과 수비 두 진영. */
	static constexpr int32 NumTeams = 2;

	/** 이름 붙은 규칙 묶음. 매치는 URL 옵션 Rules가 가리키는 것을, 없으면 DefaultRules를 쓴다. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Rules")
	TMap<FName, FWDRoundRules> RulesPresets;

	UPROPERTY(Config, EditDefaultsOnly, Category = "Rules")
	FName DefaultRules = TEXT("Test");

	/** 한 팀의 최대 인원 (봇 포함). 게임은 모든 팀을 합친 수까지 받는다. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Team", meta = (ClampMin = "1"))
	int32 MaxTeamSize = 5;

	/** 봇이 각 팀을 이 인원까지 채운다 (최대 MaxTeamSize). 0이면 봇 없음. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bots", meta = (ClampMin = "0"))
	int32 BotFillTeamSize = 5;

	/** 팀 인원이 가장 작은 팀보다 이만큼까지 많을 수 있다. 봇은 세지 않는다. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Team", meta = (ClampMin = "1"))
	int32 MaxTeamImbalance = 1;

	/** 플레이어가 스스로 팀을 바꾼 뒤 다시 바꿀 수 있기까지의 시간. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Team", meta = (ClampMin = "0", Units = "s"))
	float TeamChangeCooldown = 30.f;

	/** 팀 항복 투표가 열려 있는 시간. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Team", meta = (ClampMin = "1", Units = "s"))
	float SurrenderVoteTime = 30.f;

	UPROPERTY(Config, EditDefaultsOnly, Category = "Bots")
	TSubclassOf<AWDBotController> BotControllerClass;

	/** 모든 캐릭터가 무료로 들고 스폰하는 무기. 나머지는 산다 (BuyWeapon). */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Loadout")
	TSoftObjectPtr<UWDLoadout> DefaultLoadout;


	/** 킬, 사망, 폭탄 설치·해체에 주는 궁극기 점수. */
	UPROPERTY(EditDefaultsOnly, Category = "Agents", meta = (ClampMin = "0"))
	int32 UltimatePointsPerKill = 1;

	UPROPERTY(EditDefaultsOnly, Category = "Agents", meta = (ClampMin = "0"))
	int32 UltimatePointsPerDeath = 1;

	UPROPERTY(EditDefaultsOnly, Category = "Agents", meta = (ClampMin = "0"))
	int32 UltimatePointsPerBombObjective = 1;

	/** 죽인 사람 말고 이만큼 이상 피해(방어구 몫 포함, 한 목숨 동안 합)를 준 적이 어시스트를 받고 킬피드에 붙는다. 체력은 100. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Scoring", meta = (ClampMin = "1"))
	float AssistMinDamage = 50.f;

	/** 구매 단계에 파는 무기. 구매 메뉴용으로 게임 상태를 통해 클라이언트와 공유한다. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Loadout")
	TSoftObjectPtr<UWDWeaponCatalog> WeaponCatalog;

	/** 워밍업 시작 전 이 인원이 모일 때까지 매치가 기다린다. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Match", meta = (ClampMin = "1"))
	int32 MinPlayersToStart = 1;

	/** 인원이 모인 뒤 매치가 시작될 때까지의 시간. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Match", meta = (ClampMin = "0", Units = "s"))
	float WarmupTime = 5.f;

	/** 레벨이 다시 시작하기 전 결과를 화면에 보여주는 시간. 결과 무대가 전경(1.5초) → MVP(3초 뒤) 순으로 보여 주므로 MVP를 몇 초 볼 만큼. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Match", meta = (ClampMin = "0", Units = "s"))
	float PostMatchDuration = 14.f;

	/** 매치가 끝나고 이만큼 뒤 모든 화면이 MVP 하이라이트를 튼다. MVP 카드를 몇 초 읽을 만큼. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Match", meta = (ClampMin = "0", Units = "s"))
	float HighlightDelay = 9.f;

	/** 하이라이트가 끝나고 MVP 카드로 돌아와 레벨이 다시 시작하기까지. 하이라이트가 있으면 결과 화면이 그만큼 길어진다. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Match", meta = (ClampMin = "0", Units = "s"))
	float HighlightTail = 5.f;

	/** 산 폰이 이 거리 안에 서 있으면 스타트 지점이 사용 중으로 친다. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Team", meta = (ClampMin = "0", Units = "cm"))
	float SpawnClearRadius = 150.f;

	/** 보상은 이 값을 넘게 쌓이지 않는다. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Economy", meta = (ClampMin = "0"))
	int32 MaxMoney = 9000;

	/** 라운드를 이긴 팀 전원에게 지급. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Economy", meta = (ClampMin = "0"))
	int32 RoundWinReward = 3000;

	/** 라운드를 진 팀 전원에게 지급. 직전까지의 연패 한 번마다 LossStreakBonus를 더한다. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Economy", meta = (ClampMin = "0"))
	int32 RoundLossReward = 1900;

	UPROPERTY(Config, EditDefaultsOnly, Category = "Economy", meta = (ClampMin = "0"))
	int32 LossStreakBonus = 500;

	/** 연패가 이 값을 넘어도 더 늘지 않는다. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Economy", meta = (ClampMin = "0"))
	int32 MaxLossStreakBonuses = 2;

	/** 적 처치 보상. 팀킬과 자살은 없다. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Economy", meta = (ClampMin = "0"))
	int32 KillReward = 200;

	/** 폭탄 설치 시 모든 공격 팀에게 지급. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Economy", meta = (ClampMin = "0"))
	int32 BombPlantReward = 300;

	UPROPERTY(EditDefaultsOnly, Category = "Bomb")
	TSubclassOf<AWDBomb> BombClass;

	// 경험치. 돈과 같은 사유로 얻으며 플레이어 프로필에 저장된다

	UPROPERTY(Config, EditDefaultsOnly, Category = "Progression", meta = (ClampMin = "0"))
	int32 KillExperience = 100;

	/** 매치가 끝날 때 팀 전원이 받는다. 승패 무관. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Progression", meta = (ClampMin = "0"))
	int32 MatchExperience = 200;

	/** 이긴 팀은 MatchExperience에 더해 받는다. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Progression", meta = (ClampMin = "0"))
	int32 VictoryExperience = 300;

private:
	/** 이번 매치가 따르는 프리셋. */
	FWDRoundRules Rules;

	FTimerHandle RoundTimer;

	/** 이번 라운드에 아직 스폰하지 않은 컨트롤러. 사람이 앞(폰 없이 화면이 비는 시간을 줄임). */
	TArray<TWeakObjectPtr<AController>> PendingRespawns;
	/** 스폰을 나누는 중인 라운드. 그사이 매치가 끝나거나 다음 라운드로 넘어가면 이어서 하지 않는다. */
	int32 PendingRespawnRound = 0;
	bool bPendingFreshStart = false;
	static constexpr int32 RespawnsPerTick = 1;

	/** 팀의 열린 항복 투표: 투표한 사람과 투표를 끝내는 타이머. */
	struct FSurrenderVote
	{
		TArray<TWeakObjectPtr<AWDPlayerState>> Voters;
		FTimerHandle Timer;
	};
	FSurrenderVote SurrenderVotes[NumTeams];
	void EndSurrenderVote(int32 Team);
	FTimerHandle RestartTimer;
	/** 로비에서 시작했다 (FromLobby URL 옵션). 끝나면 플레이어를 로비로 돌려보낸다. */
	bool bFromLobby = false;
	/** 메인 메뉴의 봇전 시작에서 왔다 (FromMenuOption). 끝나면 메인 메뉴로 돌아간다. */
	bool bFromMenu = false;
	bool bPractice = false;
	FTimerHandle PracticeBombTimer;
	/** 로비가 넘긴 게임 모드 (WDMatchMode URL 옵션). 로비에서 오지 않았으면 Bots. */
	EWDMatchMode MatchMode = EWDMatchMode::Bots;

	EWDBotSkill BotSkill = EWDBotSkill::Normal;
	/** Normal 로비가 정한 팀별 봇 수. 비어 있으면 BotFillTeamSize까지 자동으로 채운다. */
	TArray<int32> FixedTeamBots;

	/** 워밍업이 끝나는 월드 시간. 플레이어를 기다리는 중이면 음수. */
	double WarmupEndTime = -1.0;

	UPROPERTY(Transient)
	TArray<TObjectPtr<AWDBotController>> Bots;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UWDBotSquad>> BotSquads;

	/** 맵 전체 내비메시를 다 만든 시각을 남긴다(BeginPlay에서 만들기 시작). */
	UFUNCTION()
	void HandleNavigationBuilt(ANavigationData* NavData);
	double NavigationBuildStartTime = -1.0;

	/** 시작 때 한 번 읽어 붙잡은 DefaultLoadout. 리스폰마다 읽으면 GC가 내린 뒤 디스크에서 동기로 다시 읽음. */
	UPROPERTY(Transient)
	TObjectPtr<const UWDLoadout> LoadedDefaultLoadout;

	/** 다음 봇 이름에 붙일 번호. */
	int32 NextBotNumber = 1;

	/** 이번 하프에서 각 팀의 연패 수. */
	int32 LossStreaks[NumTeams] = {};

	/** 첫 라운드의 공격 팀. 매치 시작 때 정한다. */
	int32 FirstAttackers = 0;

	/** 이번 라운드에 인정된 킬이 났다(첫 킬 통계). */
	bool bRoundHadKill = false;

	/** 이번 라운드에 팀에서 혼자 남은 플레이어. 그 팀이 이기면 클러치. */
	TWeakObjectPtr<AWDPlayerState> LoneSurvivors[NumTeams];
};

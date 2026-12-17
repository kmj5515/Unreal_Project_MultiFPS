// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerState.h"
#include "AbilitySystemInterface.h"
#include "GenericTeamAgentInterface.h"
#include "Progression/WDProgressionTypes.h"
#include "WDPlayerState.generated.h"

class UAbilitySystemComponent;
class UWDAgentDefinition;
class UWDAttributeSet;
class UWDEquipmentComponent;
class UWDVoiceComponent;
enum class EWDWeaponSlot : uint8;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FWDOnTeamChanged, AWDPlayerState*, PlayerState, FGenericTeamId, NewTeamId);
DECLARE_MULTICAST_DELEGATE_OneParam(FWDOnPlayerInfoChanged, AWDPlayerState* /*PlayerState*/);

/** K/D/A 말고 결과 화면 MVP 점수(AWDPlayerState::GetCombatScore)에 쓰는 매치 통계. 서버가 올리고 모두에게 복제. */
USTRUCT(BlueprintType)
struct FWDMatchStats
{
	GENERATED_BODY()

	/** 적에게 준 피해 합(체력 + 방어구, 맞을 때마다 반올림). 팀 · 자기 피해는 빼고. */
	UPROPERTY(BlueprintReadOnly, Category = "Stats")
	int32 Damage = 0;

	/** 라운드의 첫 킬. */
	UPROPERTY(BlueprintReadOnly, Category = "Stats")
	int32 FirstKills = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Stats")
	int32 Plants = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Stats")
	int32 Defuses = 0;

	/** 팀에서 혼자 남은(처음 두 명 이상이던 팀) 뒤 이긴 라운드. */
	UPROPERTY(BlueprintReadOnly, Category = "Stats")
	int32 Clutches = 0;
};

/**
 * 폰이 죽고 리스폰해도 어빌리티와 어트리뷰트가 유지되도록 플레이어의 AbilitySystemComponent를 소유한다.
 */
UCLASS()
class MULTIFPS_API AWDPlayerState : public APlayerState, public IAbilitySystemInterface, public IGenericTeamAgentInterface
{
	GENERATED_BODY()

public:
	AWDPlayerState();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void CopyProperties(APlayerState* PlayerState) override;
	virtual void OnRep_PlayerName() override;

	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;

	virtual void SetGenericTeamId(const FGenericTeamId& NewTeamId) override;
	virtual FGenericTeamId GetGenericTeamId() const override { return TeamId; }

	UWDAttributeSet* GetAttributeSet() const { return AttributeSet; }

	UFUNCTION(BlueprintPure, Category = "Team")
	int32 GetTeamIndex() const { return TeamId == FGenericTeamId::NoTeam ? INDEX_NONE : TeamId.GetId(); }

	UPROPERTY(BlueprintAssignable, Category = "Team")
	FWDOnTeamChanged OnTeamChanged;

	/** 서버: 새 라운드를 위해 체력을 채운다. 방어구는 유지된다. */
	void ResetVitals();

	/** 서버: 방어구를 MaxAmount 중 Amount로 설정한다. 구매한 방어구다. */
	void SetArmor(float Amount, float MaxAmount);
	float GetArmor() const;
	float GetMaxArmor() const;

	/**
	 * 서버: 이번 구매 시간에 원래 방어구 위에 카탈로그의 Armors[Index]를 샀다. 되팔면 원래 것이
	 * 돌아온다(UndoArmorPurchase). 더 이상 되팔 수 없으면 INDEX_NONE.
	 */
	void SetArmorPurchase(int32 Index, float ArmorBefore = 0.f, float MaxArmorBefore = 0.f);
	/** 이번 구매 시간에 산 카탈로그 방어구. 없으면 INDEX_NONE. 소유자가 안다. */
	int32 GetPurchasedArmorIndex() const { return PurchasedArmorIndex; }
	/** 서버: 이번 구매 시간 구매 전의 방어구로 되돌린다. 이후 되팔 수 없다. */
	void UndoArmorPurchase();

	/** 이번 구매 시간에 산 방어구가 바뀌었다. 서버와 소유 클라이언트에서 발생한다. */
	FWDOnPlayerInfoChanged OnArmorPurchaseChanged;

	/** 살아 있는 병사가 있는지. 병사는 관련성 범위 밖일 수 있지만 이 값은 모두가 안다. */
	bool IsAlive() const { return bAlive; }
	/** 서버: 플레이어의 병사가 스폰(true)되거나 죽었다(false). */
	void SetAlive(bool bNewAlive);

	/** IsAlive가 바뀌었다. 모든 머신에서 발생한다. */
	FWDOnPlayerInfoChanged OnAliveChanged;

	/** 이름, 킬, 데스, 어시스트가 바뀌었다. 모든 머신에서 발생한다. */
	FWDOnPlayerInfoChanged OnInfoChanged;

	/** 서버: 매치 통계. 심리스 트래블로 이어지지 않는다. */
	void AddKill(bool bHeadshot = false);
	void AddDeath();
	void AddAssist();

	UFUNCTION(BlueprintPure, Category = "Stats")
	int32 GetKills() const { return Kills; }

	UFUNCTION(BlueprintPure, Category = "Stats")
	int32 GetDeaths() const { return Deaths; }

	/** 다른 사람이 죽인 상대에게 피해를 준 횟수. */
	UFUNCTION(BlueprintPure, Category = "Stats")
	int32 GetAssists() const { return Assists; }

	/** 마지막 타격이 헤드샷이었던 킬 수. */
	UFUNCTION(BlueprintPure, Category = "Stats")
	int32 GetHeadshotKills() const { return HeadshotKills; }

	/** 서버: MVP 점수용 통계(FWDMatchStats). */
	void AddDamageDealt(float Damage);
	void AddFirstKill();
	void AddBombPlant();
	void AddBombDefuse();
	void AddClutch();

	const FWDMatchStats& GetMatchStats() const { return MatchStats; }

	/** 전투 점수. 결과 화면 MVP와 팀 순위의 기준. 복제된 통계로 계산해 어느 머신에서나 같다. */
	UFUNCTION(BlueprintPure, Category = "Stats")
	int32 GetCombatScore() const;

	/** 서버: 접속 당시 소유 플레이어 프로필이 가진 경험치(UWDProfileSubsystem). */
	void SetProfileExperience(int32 Experience);

	/** 서버: 플레이어가 번 것을 더한다. 레벨은 경험치를 따른다. */
	void AddMatchProgress(const FWDMatchProgress& Gained);

	/** 이번 매치의 경험치와 횟수. 서버와 소유 플레이어만 안다. */
	const FWDMatchProgress& GetMatchProgress() const { return MatchProgress; }

	/** 프로필 경험치와 이번 매치 경험치로 계산한다. 모두가 안다. */
	UFUNCTION(BlueprintPure, Category = "Stats")
	int32 GetPlayerLevel() const { return PlayerLevel; }

	/** 서버: 프로필 경험치와 이번 매치 경험치. */
	int32 GetTotalExperience() const { return ProfileExperience + MatchProgress.Experience; }

	/** 서버: 잔액을 설정한다. 0 미만은 안 된다. 금액과 상한은 게임 모드가 정한다. */
	void SetMoney(int32 NewMoney);

	/** 모두가 안다. 점수판이 아군 것만 보여주기 위함이다. */
	UFUNCTION(BlueprintPure, Category = "Economy")
	int32 GetMoney() const { return Money; }

	/** 잔액이 바뀌었다. 모든 머신에서 발생한다. */
	FWDOnPlayerInfoChanged OnMoneyChanged;

	/** 요원 궁극기(FWDAgentAbility::UltimateCost)를 향한 포인트. 킬, 데스, 폭탄으로 쌓인다. 모두가 본다. */
	int32 GetUltimatePoints() const { return UltimatePoints; }
	/** 서버: 금액과 상한은 게임 모드가 정한다. */
	void SetUltimatePoints(int32 Points);

	/** 궁극기 포인트가 바뀌었다. 모든 머신에서 발생한다. */
	FWDOnPlayerInfoChanged OnUltimatePointsChanged;

	/** 이 플레이어가 쓰는 요원. 선택하거나 게임 모드가 정하기 전에는 null. 모두가 안다. */
	const UWDAgentDefinition* GetAgent() const { return Agent; }
	/** 서버. */
	void SetAgent(const UWDAgentDefinition* NewAgent);

	/** 요원 선택 화면에서 결정 버튼으로 확정했다. 로비에서 넘어온 요원은 확정 전까지 바꿀 수 있다. 모두가 안다. */
	bool IsAgentLocked() const { return bAgentLocked; }
	/** 서버. */
	void LockAgent();

	/** 요원 대사. */
	UWDVoiceComponent* GetVoice() const { return Voice; }

	/** 서버: 이 플레이어의 병사가 죽을 때 갖고 있던 능력 충전 수. 다음 병사에게 이어진다. 능력이 없는 슬롯은 0. */
	int32 GetSavedAbilityCharges(EWDWeaponSlot Slot) const;
	/** 서버: Equipment가 가진 능력의 충전 수를 보관한다. */
	void SaveAbilityCharges(const UWDEquipmentComponent& Equipment);
	/** 서버: 새 하프를 위해 모든 충전 수를 잊는다. */
	void ResetAbilityCharges() { SavedAbilityCharges.Reset(); }

	/** 서버: 플레이어가 직접 한 마지막 팀 이동의 월드 시간. 게임 모드의 쿨다운용이며 없으면 음수. */
	void SetTeamChangeTime(double Time) { TeamChangeTime = Time; }
	double GetTeamChangeTime() const { return TeamChangeTime; }

protected:
	UFUNCTION()
	void OnRep_TeamId(FGenericTeamId OldTeamId);

	UFUNCTION()
	void OnRep_Stats();

	/** 피해량처럼 자주 바뀌어 경험치 기록(OnRep_Stats)은 건너뛴다. */
	UFUNCTION()
	void OnRep_MatchStats();

	UPROPERTY(VisibleAnywhere, Category = "Abilities")
	TObjectPtr<UAbilitySystemComponent> AbilitySystemComponent;

	UPROPERTY()
	TObjectPtr<UWDAttributeSet> AttributeSet;

	UPROPERTY(VisibleAnywhere, Category = "Voice")
	TObjectPtr<UWDVoiceComponent> Voice;

	UPROPERTY(ReplicatedUsing = OnRep_TeamId)
	FGenericTeamId TeamId = FGenericTeamId::NoTeam;

	UPROPERTY(ReplicatedUsing = OnRep_Stats)
	int32 Kills = 0;

	UPROPERTY(ReplicatedUsing = OnRep_Stats)
	int32 Deaths = 0;

	UPROPERTY(ReplicatedUsing = OnRep_Stats)
	int32 Assists = 0;

	UPROPERTY(ReplicatedUsing = OnRep_Stats)
	int32 HeadshotKills = 0;

	UPROPERTY(ReplicatedUsing = OnRep_MatchStats)
	FWDMatchStats MatchStats;

	UFUNCTION()
	void OnRep_PlayerLevel();

	UFUNCTION()
	void OnRep_MatchProgress();

	/** 소유 클라이언트: 진행도를 프로필에 넘기고 새 레벨을 알린다. */
	void RecordLocalProgress();

	void UpdateLevel();

	/** 서버 전용. 심리스 트래블로 이어지며 이번 매치 경험치가 더해진다. */
	int32 ProfileExperience = 0;

	UPROPERTY(ReplicatedUsing = OnRep_PlayerLevel)
	int32 PlayerLevel = 1;

	/** 심리스 트래블로 이어지지 않는다. */
	UPROPERTY(ReplicatedUsing = OnRep_MatchProgress)
	FWDMatchProgress MatchProgress;

	UFUNCTION()
	void OnRep_Money();

	UFUNCTION()
	void OnRep_UltimatePoints();

	double TeamChangeTime = -1.0;

	/** 심리스 트래블로 이어지지 않는다. 게임 모드가 도착하는 모든 플레이어에게 시작 자금을 준다. */
	UPROPERTY(ReplicatedUsing = OnRep_Money)
	int32 Money = 0;

	UPROPERTY(ReplicatedUsing = OnRep_UltimatePoints)
	int32 UltimatePoints = 0;

	UFUNCTION()
	void OnRep_Agent();

	UPROPERTY(ReplicatedUsing = OnRep_Agent)
	TObjectPtr<const UWDAgentDefinition> Agent;

	UPROPERTY(ReplicatedUsing = OnRep_Agent)
	bool bAgentLocked = false;

	UFUNCTION()
	void OnRep_PurchasedArmorIndex();

	UFUNCTION()
	void OnRep_Alive();

	UPROPERTY(ReplicatedUsing = OnRep_Alive)
	bool bAlive = false;

	UPROPERTY(ReplicatedUsing = OnRep_PurchasedArmorIndex)
	int32 PurchasedArmorIndex = INDEX_NONE;

	/** 서버 전용: PurchasedArmorIndex를 사기 전의 방어구. */
	float ArmorBeforePurchase = 0.f;
	float MaxArmorBeforePurchase = 0.f;

	/** 서버 전용. */
	TMap<EWDWeaponSlot, int32> SavedAbilityCharges;
};

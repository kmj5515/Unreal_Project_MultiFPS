// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "Audio/WDVoiceLine.h"
#include "Game/WDEconomyTypes.h"
#include "Game/WDGameState.h"
#include "Game/WDKillfeedEntry.h"
#include "Game/WDPractice.h"
#include "WDPlayerController.generated.h"

class AWDCharacter;
class APlayerStart;
class AWDPlayerState;
class AWDWeapon;
class UWDAgentDefinition;
class UWDChatComponent;
class UWDFlashEffectComponent;
class UWDHitFeedbackComponent;
class UWDPingComponent;
class UWDPlayerInputConfig;

DECLARE_MULTICAST_DELEGATE_OneParam(FWDOnKillfeedEntry, const FWDKillfeedEntry& /*Entry*/);
DECLARE_MULTICAST_DELEGATE_TwoParams(FWDOnDamageTaken, const FVector& /*SourceLocation*/, float /*Damage*/);
DECLARE_MULTICAST_DELEGATE_TwoParams(FWDOnHitConfirmed, bool /*bKilled*/, bool /*bHeadshot*/);
DECLARE_MULTICAST_DELEGATE_OneParam(FWDOnScoreboardRequested, bool /*bVisible*/);
DECLARE_MULTICAST_DELEGATE(FWDOnShopRequested);
DECLARE_MULTICAST_DELEGATE(FWDOnMapRequested);
DECLARE_MULTICAST_DELEGATE_OneParam(FWDOnMapTargetRequested, uint8 /*Slot*/);
DECLARE_MULTICAST_DELEGATE(FWDOnGameMenuRequested);
DECLARE_MULTICAST_DELEGATE(FWDOnChatRequested);
DECLARE_MULTICAST_DELEGATE(FWDOnDebugStatsToggled);
DECLARE_MULTICAST_DELEGATE(FWDOnKeyBindingsChanged);
DECLARE_MULTICAST_DELEGATE_ThreeParams(FWDOnRewardReceived, EWDRewardReason /*Reason*/, int32 /*Amount*/, int32 /*Experience*/);
DECLARE_MULTICAST_DELEGATE(FWDOnSpectateChanged);
DECLARE_MULTICAST_DELEGATE_TwoParams(FWDOnTeamChangeResult, EWDTeamChangeResult /*Result*/, int32 /*Team*/);
DECLARE_MULTICAST_DELEGATE_OneParam(FWDOnNotice, const FText& /*Message*/);
DECLARE_MULTICAST_DELEGATE_OneParam(FWDOnVoiceSubtitle, const FWDVoiceSubtitle& /*Subtitle*/);
DECLARE_MULTICAST_DELEGATE_OneParam(FWDOnAbilityHelpRequested, bool /*bVisible*/);

/**
 * 조종 대상과 상관없이 동작하는 입력을 처리한다. 점수판(Tab), 상점 키(B), 장비 화면(L), 지도(M), 핑(마우스 가운데),
 * 채팅창(Enter), 능력 설명(F1 누르는 동안), 디버그 통계(F3), 무기 슬롯을 고르는 숫자 키 1-4.
 *
 * 죽으면 다음 라운드까지 살아 있는 팀원을 관전한다(CycleSpectate). 서버가 대상을 정하고, 그 팀원이
 * 죽거나 나가면 넘어가며, 리스폰하면 멈춘다. 관전 중인 폰의 위치가 복제 기준 시점이 되므로 아무리 멀어도
 * 그 팀원과 주변이 이 플레이어에게 전달된다.
 */
UCLASS()
class MULTIFPS_API AWDPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	AWDPlayerController();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void GetPlayerViewPoint(FVector& OutLocation, FRotator& OutRotation) const override;

	/** 로컬: 죽은 동안 다음(Direction 1) 또는 이전(-1) 팀원을 관전한다. */
	void CycleSpectate(int32 Direction) { ServerCycleSpectate(Direction); }

	/** 죽은 동안 발사(1)나 조준(-1) 키와 같은 일을 하는 콘솔 명령. */
	UFUNCTION(Exec)
	void Spectate(int32 Direction = 1) { CycleSpectate(Direction); }

	/** 죽은 플레이어가 관전 중인 팀원. 없으면 null. */
	AWDPlayerState* GetSpectatedPlayer() const { return SpectatedPlayer; }
	/** 관전 중인 팀원의 폰. 이 머신에 도착한 뒤에만 있다. */
	APawn* GetSpectatedPawn() const;

	/** 서버: 이 플레이어가 죽었다. DeathViewDuration 동안 자기 사망 시점을 본 뒤, 살아 있는 팀원이 있으면 관전을 시작한다. */
	void BeginSpectating();

	/** 서버: 관전 중인 팀원이 죽거나 나갔다. 다음 팀원으로, 없으면 자기 몸으로 돌아간다. */
	void HandleSpectatedPlayerLost();

	/** 로컬: 관전 대상이 바뀌었다. */
	FWDOnSpectateChanged OnSpectateChanged;

	/** 팀 핑(UWDPingComponent). */
	UWDPingComponent* GetPingComponent() const { return PingComponent; }

	/** 텍스트 채팅(UWDChatComponent). */
	UWDChatComponent* GetChatComponent() const { return ChatComponent; }

	/** 섬광에 맞은 본인 화면 · 소리(로컬에서만 움직임). */
	UWDFlashEffectComponent* GetFlashEffect() const { return FlashEffect; }

	/** Text를 전체 또는 팀에 보내는 콘솔 명령. 공백이 있는 글은 따옴표로 묶는다. */
	UFUNCTION(Exec)
	void ChatAll(const FString& Text);
	UFUNCTION(Exec)
	void ChatTeam(const FString& Text);

	/** 디버그 통계 키와 같은 일을 하는 콘솔 명령. */
	UFUNCTION(Exec)
	void ToggleDebugStats() { Input_ToggleDebugStats(); }

	/** 핑 키와 같은 일을 하는 콘솔 명령. */
	UFUNCTION(Exec)
	void PlacePing() { Input_Ping(); }

	/** Slot(EWDWeaponSlot)의 키와 같은 일을 하는 콘솔 명령. */
	UFUNCTION(Exec)
	void SelectSlot(int32 Slot) { Input_SlotKey(Slot); }

	/** 상점 키와 같은 일을 하는 콘솔 명령(구매 메뉴 열기/닫기). */
	UFUNCTION(Exec)
	void ToggleShop() { Input_ToggleShop(); }

	/** 지금부터 게임을 Culture(예: "ko")로 보여주는 콘솔 명령. 인자가 없으면 쓸 수 있는 언어를 나열한다. */
	UFUNCTION(Exec)
	void Language(const FString& Culture = TEXT(""));

	/** 이 플레이어의 병사에게 새 WeaponClass를 산다(AWDGameMode::BuyWeapon). 실패하면 알림으로 돌아온다. */
	UFUNCTION(Server, Reliable)
	void ServerBuyWeapon(TSubclassOf<AWDWeapon> WeaponClass);

	/** 요원의 Slot(EWDWeaponSlot) 능력 충전을 1회 산다(AWDGameMode::BuyAbilityCharge). 되팔기는 ServerSellWeapon. */
	UFUNCTION(Server, Reliable)
	void ServerBuyAbilityCharge(uint8 Slot);

	/** 이번 구매 시간에 산 Slot(EWDWeaponSlot)의 무기를 되판다(AWDGameMode::SellWeapon). */
	UFUNCTION(Server, Reliable)
	void ServerSellWeapon(uint8 Slot);

	/** 카탈로그의 Armors[Index]를 이 플레이어의 병사에게 산다(AWDGameMode::BuyArmor). */
	UFUNCTION(Server, Reliable)
	void ServerBuyArmor(uint8 Index);

	/** 이번 구매 시간에 산 방어구를 되판다(AWDGameMode::SellArmor). */
	UFUNCTION(Server, Reliable)
	void ServerSellArmor();

	/** 지도에서 고른 월드 XY에 Slot(EWDWeaponSlot)의 지도 지정 능력을 쓴다(AWDDeviceWeapon::UseAtMapTarget). */
	UFUNCTION(Server, Reliable)
	void ServerUseMapTarget(uint8 Slot, FVector2D Target);

	/** 요원 선택 단계에서 팀이 비워 둔 Agent를 이 플레이어가 고른다(AWDGameMode::ChooseAgent). */
	UFUNCTION(Server, Reliable)
	void ServerChooseAgent(const UWDAgentDefinition* Agent);

	/** 구매나 판매가 실패했다. 이유를 알린다. */
	UFUNCTION(Client, Reliable)
	void ClientBuyFailed(EWDBuyResult Result);

	/** 구매나 판매가 됐다(소리만). */
	UFUNCTION(Client, Unreliable)
	void ClientBuySucceeded();

	/**
	 * 폭탄 설치(bPlant: 폭탄을 든 채 발사 입력) 또는 해체(사용 키)를 시작한다. 이 플레이어의 병사가
	 * 지금 할 수 있을 때만 된다.
	 */
	UFUNCTION(Server, Reliable)
	void ServerStartBombAction(bool bPlant);

	/** 키를 뗐다. 설치나 해체를 멈춘다. */
	UFUNCTION(Server, Reliable)
	void ServerStopBombAction();

	/** 이 플레이어의 병사가 손에 든 무기나 폭탄을 버린다. */
	UFUNCTION(Server, Reliable)
	void ServerDropHeld();

	/** 연습장의 게임 메뉴 요청(AWDGameMode::HandlePracticeCommand). */
	UFUNCTION(Server, Reliable)
	void ServerPracticeCommand(EWDPracticeCommand Command);

	/**
	 * 이 플레이어 프로필(UWDProfileSubsystem)의 이름과 경험치. 플레이어 컴퓨터에 저장된다. 접속할 때 한 번 보내며
	 * 이후는 서버가 이어서 센다. 이름이 비어 있으면 기존 이름을 유지한다.
	 */
	UFUNCTION(Server, Reliable)
	void ServerSetProfile(const FString& Name, int32 Experience);

	/** 이 플레이어를 Number(1부터, 1이 Alpha)번 팀으로 옮기는 콘솔 명령. */
	UFUNCTION(Exec)
	void ChangeTeam(int32 Number) { ServerRequestTeamChange(static_cast<uint8>(FMath::Clamp(Number - 1, 0, 255))); }

	/** 게임 모드에 Team으로 옮겨 달라고 요청한다. 결과는 ClientTeamChangeResult로 돌아온다. */
	UFUNCTION(Server, Reliable)
	void ServerRequestTeamChange(uint8 Team);

	/** 팀 이동 결과, 또는 팀 균형을 맞추려고 서버가 옮겼다는 알림(Balanced). */
	UFUNCTION(Client, Reliable)
	void ClientTeamChangeResult(EWDTeamChangeResult Result, uint8 Team);

	/** 팀 이동 결과가 플레이어에게 뜻하는 것. Team은 요청했거나 옮겨진 팀이다. */
	static FText DescribeTeamChange(EWDTeamChangeResult Result, int32 Team);

	/** 이 플레이어의 팀이 항복에 투표하는 콘솔 명령(AWDGameMode::VoteSurrender). */
	UFUNCTION(Exec)
	void Surrender() { ServerVoteSurrender(); }

	UFUNCTION(Server, Reliable)
	void ServerVoteSurrender();

	/** 팀의 항복 투표가 Needed 중 Votes다. 투표가 끝나면 Needed는 0. */
	UFUNCTION(Client, Reliable)
	void ClientSurrenderVote(uint8 Votes, uint8 Needed);

	/** 로컬: Message를 HUD에 몇 초간 보여준다. */
	void ShowNotice(const FText& Message) { OnNotice.Broadcast(Message); }

	/** 로컬: 프로필이 OldLevel에서 NewLevel로 올랐다. 플레이어에게 알린다. */
	void NotifyLevelUp(int32 OldLevel, int32 NewLevel);

	UFUNCTION(Server, Reliable)
	void ServerCycleSpectate(int32 Direction);

	/** 누군가 죽었다. 킬피드에 표시한다. */
	UFUNCTION(Client, Reliable)
	void ClientAddKillfeedEntry(const FWDKillfeedEntry& Entry);

	/** 이 플레이어가 SourceLocation에서 온 피해를 입었다. */
	UFUNCTION(Client, Unreliable)
	void ClientReceivedDamage(FVector_NetQuantize SourceLocation, float Damage);

	/**
	 * 섬광이 Duration 동안 이 플레이어의 눈을 멀게 한다(UWDFlashEffectComponent). Strength(0~1)는 섬광을 얼마나
	 * 정면으로 봤는지, Origin은 터진 자리.
	 */
	UFUNCTION(Client, Reliable)
	void ClientFlashed(float Duration, float Strength, FVector_NetQuantize Origin);

	/** 이 플레이어의 공격이 누군가를 다치게 했거나 죽였다. */
	UFUNCTION(Client, Unreliable)
	void ClientConfirmedHit(bool bKilled, bool bHeadshot);

	/** 이 플레이어가 Amount를 받고 Experience를 얻었다. 잔액 자체는 PlayerState로 도착한다. */
	UFUNCTION(Client, Unreliable)
	void ClientReceivedReward(EWDRewardReason Reason, int32 Amount, int32 Experience);

	/** HUD가 듣는 로컬 이벤트. 위의 RPC가 여기로 도착하며 서버의 원격 플레이어에게는 없다. */
	FWDOnKillfeedEntry OnKillfeedEntry;
	/** SourceLocation은 피해가 온 월드 위치. */
	FWDOnDamageTaken OnDamageTaken;
	FWDOnHitConfirmed OnHitConfirmed;
	FWDOnScoreboardRequested OnScoreboardRequested;
	/** 상점 키를 눌렀다. 메뉴가 게임 입력을 끈 동안은 오지 않고, 그때는 메뉴가 키를 직접 처리한다. */
	FWDOnShopRequested OnShopRequested;
	FWDOnRewardReceived OnRewardReceived;
	/** 지도 키를 눌렀다. 메뉴가 게임 입력을 끈 동안은 오지 않고, 그때는 메뉴가 키를 직접 처리한다. */
	FWDOnMapRequested OnMapRequested;
	/** 지도 지정 능력(AWDDeviceWeapon::UsesMapTarget) 키를 눌렀다. HUD가 지도를 지점 고르기로 연다. */
	FWDOnMapTargetRequested OnMapTargetRequested;
	/** 메뉴 키를 눌렀다. 메뉴가 게임 입력을 끈 동안은 오지 않고, 그때는 메뉴가 키를 직접 처리한다. */
	FWDOnGameMenuRequested OnGameMenuRequested;
	/** 채팅 키를 눌렀다. 메뉴가 게임 입력을 끈 동안은 오지 않는다. */
	FWDOnChatRequested OnChatRequested;
	FWDOnDebugStatsToggled OnDebugStatsToggled;
	/** 로컬: 플레이어가 키를 재설정하거나 매핑 컨텍스트가 추가/제거되어 적용 중인 키가 바뀌었다. 키 안내가 이걸로 갱신된다. */
	FWDOnKeyBindingsChanged OnKeyBindingsChanged;
	FWDOnTeamChangeResult OnTeamChangeResult;
	FWDOnNotice OnNotice;
	/** 나 · 팀원(궁극기는 모두)의 대사 자막(UWDVoiceComponent). */
	FWDOnVoiceSubtitle OnVoiceSubtitle;
	/** 능력 도움말 키를 누르거나(true) 뗐다(false). */
	FWDOnAbilityHelpRequested OnAbilityHelpRequested;

	/** 이 로컬 컨트롤러가 설정한 입력 설정. 입력 설정 전이거나 설정이 없으면 null. */
	const UWDPlayerInputConfig* GetInputConfig() const { return LoadedInputConfig; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void SetupInputComponent() override;
	virtual void OnPossess(APawn* InPawn) override;
	/** 클라이언트: 팀이 PlayerState보다 먼저 와 있을 수 있다(PlayerState가 이 컨트롤러에 도착하기 전). */
	virtual void OnRep_PlayerState() override;

	/** 처음 쓸 때 입력 설정을 불러온다. 설정이 없으면 null. */
	UWDPlayerInputConfig* LoadInputConfig();

	void Input_SlotKey(int32 Slot);
	void Input_ShowScoreboard();
	void Input_HideScoreboard();
	void Input_ToggleShop();
	void Input_StartUse();
	void Input_Drop();
	void Input_StopUse();
	void Input_ToggleMap();
	void Input_ToggleGameMenu();
	void Input_Ping();
	void Input_OpenChat();
	void Input_ToggleDebugStats();
	void Input_ShowAbilityHelp() { OnAbilityHelpRequested.Broadcast(true); }
	void Input_HideAbilityHelp() { OnAbilityHelpRequested.Broadcast(false); }

	UFUNCTION()
	void HandleControlMappingsRebuilt();

	/** 로컬: PlayerState가 생기면 이 머신의 프로필을 서버에 보낸다. */
	void SendProfile();
	bool bSentProfile = false;

	UPROPERTY(VisibleAnywhere, Category = "Ping")
	TObjectPtr<UWDPingComponent> PingComponent;

	UPROPERTY(VisibleAnywhere, Category = "Chat")
	TObjectPtr<UWDChatComponent> ChatComponent;

	/** 설정되어 있으면 프로젝트의 플레이어 입력(UWDInputSettings::PlayerInput)을 대체한다. */
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TSoftObjectPtr<UWDPlayerInputConfig> InputConfig;

	/** 로컬 컨트롤러가 불러온 InputConfig. */
	UPROPERTY(Transient)
	TObjectPtr<UWDPlayerInputConfig> LoadedInputConfig;

private:
	/** 서버: 죽었거나 아직 스폰되지 않았다. */
	bool IsOutOfPlay() const;
	/** 서버: Direction 방향으로 From 다음에 볼 살아 있는 팀원. 없으면 null. Excluded는 제외한다. */
	AWDPlayerState* FindSpectateTarget(const AWDPlayerState* From, int32 Direction, const AWDPlayerState* Excluded = nullptr) const;
	void SetSpectatedPlayer(AWDPlayerState* NewSpectatedPlayer);
	/** 서버: 사망 시점이 끝났다. 첫 팀원을 관전한다. */
	void FinishDeathView();

	UFUNCTION()
	void OnRep_SpectatedPlayer();

	/** 죽은 뒤 팀원 관전으로 넘어가기 전 자기 몸 · 킬러 쪽을 보는 시간. 관전 넘기기 입력은 바로 받는다. */
	UPROPERTY(EditDefaultsOnly, Category = "Spectate", meta = (ClampMin = "0", Units = "s"))
	float DeathViewDuration = 2.5f;

	FTimerHandle DeathViewTimer;

	/** 서버: 이 플레이어가 조종하는 캐릭터. */
	TWeakObjectPtr<AWDCharacter> OwnedCharacter;

	UPROPERTY(ReplicatedUsing = OnRep_SpectatedPlayer)
	TObjectPtr<AWDPlayerState> SpectatedPlayer;

	UPROPERTY(VisibleAnywhere, Category = "Flash")
	TObjectPtr<UWDFlashEffectComponent> FlashEffect;

	UPROPERTY(VisibleAnywhere, Category = "Combat")
	TObjectPtr<UWDHitFeedbackComponent> HitFeedback;
};

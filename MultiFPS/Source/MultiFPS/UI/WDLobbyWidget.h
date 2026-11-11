// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UI/WDMenuWidget.h"
#include "WDLobbyWidget.generated.h"

class AGameStateBase;
class AWDLobbyGameState;
class UButton;
class UCommonActivatableWidget;
class UPanelWidget;
class UTextBlock;
class UWDAgentCardWidget;
class UWDAgentDefinition;
class UWDSettingChoiceWidget;

/**
 * 로비 화면: 게임 모드, 맵(리더가 고름), 두 팀의 자리(플레이어 · 봇 · 빈자리), 로비가 기다리는 것이나 정원이 찬
 * 뒤 매치 시작까지 남은 시간, 매치 시작(리더) · 설정 열기 · 메인 메뉴로 나가기 버튼.
 * Normal 모드에서는 팀마다 그 팀으로 옮기기, 리더의 봇 넣기 · 빼기 버튼이 있다. Bots 모드의 봇은 자동이다.
 * AWDLobbyGameState::OnLobbyChanged를 따라가며, 카운트다운만 실행되는 동안 초당 몇 번 갱신한다.
 * 계속 열려 있으며 Escape로 닫히지 않는다.
 *
 * 디자이너 레이아웃이 없으면 위젯이 코드로 기본 레이아웃을 만든다. 블루프린트 서브클래스는 자체 레이아웃을 쓰고
 * BindWidgetOptional 위젯을 이름으로 바인딩할 수 있다. 팀 열은 코드 레이아웃에만 있다.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDLobbyWidget : public UWDMenuWidget
{
	GENERATED_BODY()

public:
	UWDLobbyWidget(const FObjectInitializer& ObjectInitializer);

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeOnActivated() override;
	virtual void NativeOnDeactivated() override;
	virtual UWidget* NativeGetDesiredFocusTarget() const override;

	UPROPERTY(EditDefaultsOnly, Category = "Lobby")
	TSubclassOf<UWDSettingChoiceWidget> ChoiceClass;

	/** 설정 버튼이 로비 위에 연다. */
	UPROPERTY(EditDefaultsOnly, Category = "Lobby")
	TSubclassOf<UCommonActivatableWidget> SettingsClass;

	/** 게임 모드 이름. */
	UPROPERTY(BlueprintReadOnly, Category = "Lobby", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> TitleText;

	UPROPERTY(BlueprintReadOnly, Category = "Lobby", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> ModeText;

	UPROPERTY(BlueprintReadOnly, Category = "Lobby", meta = (BindWidgetOptional))
	TObjectPtr<UPanelWidget> MapRow;

	/** 요원 카드(UWDAgentSettings 명단)가 들어간다. 고른 요원으로 매치를 시작한다. */
	UPROPERTY(BlueprintReadOnly, Category = "Lobby", meta = (BindWidgetOptional))
	TObjectPtr<UPanelWidget> AgentRow;

	UPROPERTY(EditDefaultsOnly, Category = "Lobby")
	TSubclassOf<UWDAgentCardWidget> AgentCardClass;

	/** 로비가 기다리는 것, 카운트다운, 또는 매치 시작 중임을 표시한다. */
	UPROPERTY(BlueprintReadOnly, Category = "Lobby", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> StatusText;

	UPROPERTY(BlueprintReadOnly, Category = "Lobby", meta = (BindWidgetOptional))
	TObjectPtr<UButton> StartButton;

	UPROPERTY(BlueprintReadOnly, Category = "Lobby", meta = (BindWidgetOptional))
	TObjectPtr<UButton> SettingsButton;

	UPROPERTY(BlueprintReadOnly, Category = "Lobby", meta = (BindWidgetOptional))
	TObjectPtr<UButton> LeaveButton;

private:
	/** 팀 하나의 열: 제목, 자리 목록, 버튼. */
	struct FTeamColumn
	{
		TObjectPtr<UTextBlock> Title;
		TObjectPtr<UPanelWidget> Seats;
		TObjectPtr<UButton> JoinButton;
		TObjectPtr<UButton> AddBotButton;
		TObjectPtr<UButton> RemoveBotButton;
	};

	void BuildDefaultLayout();
	UWidget* BuildTeamColumn(int32 Team);
	/** 로비 상태를 따라간다. 클라이언트는 화면이 열린 뒤에 받을 수도 있다. */
	void WatchGameState(AGameStateBase* NewGameState);
	void Refresh();
	void RefreshTeam(int32 Team);
	void RefreshStatus();
	void AddSeat(UPanelWidget& Seats, const FText& Label, const FLinearColor& LabelColor, const FLinearColor& Background);
	void RequestBots(int32 Team, int32 Delta);
	void RequestTeam(int32 Team);
	void RequestAgent(int32 Index);
	void RefreshAgents();
	/** 모든 팀에 사람이나 봇이 있다. */
	bool AreTeamsReady() const;

	void HandleMapChanged(int32 Index);
	void HandleBotSkillChanged(int32 Index);
	UFUNCTION()
	void HandleStartClicked();
	UFUNCTION()
	void HandleSettingsClicked();
	UFUNCTION()
	void HandleLeaveClicked();
	UFUNCTION()
	void HandleJoinTeam0() { RequestTeam(0); }
	UFUNCTION()
	void HandleJoinTeam1() { RequestTeam(1); }
	UFUNCTION()
	void HandleAddBot0() { RequestBots(0, 1); }
	UFUNCTION()
	void HandleAddBot1() { RequestBots(1, 1); }
	UFUNCTION()
	void HandleRemoveBot0() { RequestBots(0, -1); }
	UFUNCTION()
	void HandleRemoveBot1() { RequestBots(1, -1); }

	UPROPERTY(Transient)
	TObjectPtr<UWDSettingChoiceWidget> MapChoice;

	/** 봇 난이도(EWDBotSkill 순서). MapRow에 맵 아래로 들어간다. */
	UPROPERTY(Transient)
	TObjectPtr<UWDSettingChoiceWidget> BotSkillChoice;

	/** AgentRow의 카드와 그 요원(같은 순서). */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UWDAgentCardWidget>> AgentCards;
	UPROPERTY(Transient)
	TArray<TObjectPtr<const UWDAgentDefinition>> CardAgents;

	/** AWDLobbyGameMode::NumTeams개. 위젯은 WidgetTree가 붙잡는다. */
	TArray<FTeamColumn> Teams;

	TWeakObjectPtr<AWDLobbyGameState> LobbyState;
	FDelegateHandle GameStateSetHandle;
	/** 카운트다운 중 상태를 갱신한다. */
	FTimerHandle CountdownTimer;
};

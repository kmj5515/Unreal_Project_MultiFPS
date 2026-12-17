// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GenericTeamAgentInterface.h"
#include "UI/WDHUDElementWidget.h"
#include "WDHUDMatchElements.generated.h"

class AWDBomb;
class AWDHighlightReplay;
class AWDMenuStage;
class AWDPlayerState;
class UImage;
class UTextBlock;
class AWDPlayerController;
class UBorder;
class UCanvasPanelSlot;
class UHorizontalBox;
class UVerticalBox;
class UWDAgentDefinition;

/**
 * 상단 중앙 한 줄: [로컬 팀 요원 초상화 · 승리 라운드] [남은 시간 · 진영 · 라운드 번호] [상대 승리 라운드 · 초상화]. 쓰러진 사람은 어둡게.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDMatchStatusWidget : public UWDHUDElementWidget
{
	GENERATED_BODY()

protected:
	virtual void BuildDefaultLayout(UCanvasPanel& Root) override;
	virtual void OnGameStateChanged(AWDGameState* OldGameState, AWDGameState* NewGameState) override;
	virtual void OnPlayerStateChanged(AWDPlayerState* OldPlayerState, AWDPlayerState* NewPlayerState) override;
	virtual void OnLocalTeamChanged() override;
	virtual void NativeDestruct() override;

	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UWidget> TimePanel;

	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> TimeText;

	/** 시간 왼쪽: 로컬 팀의 초상화 줄과 점수. */
	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UHorizontalBox> LeftTeamBox;

	/** 시간 오른쪽: 나머지 팀의 점수와 초상화 줄. */
	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UHorizontalBox> RightTeamBox;

	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UWidget> RoundPanel;

	/** 라운드 번호, 로컬 팀의 진영, 구매 단계. */
	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> RoundText;

private:
	/** 초상화 하나가 보여 주는 것. 바뀌었을 때만 줄을 다시 만든다. */
	struct FShownMember
	{
		/** 비교용으로만 쓴다. */
		const UWDAgentDefinition* Agent = nullptr;
		bool bAlive = false;

		bool operator==(const FShownMember& Other) const { return Agent == Other.Agent && bAlive == Other.bAlive; }
	};

	struct FTeamCells
	{
		int32 Team = INDEX_NONE;
		/** 시간 왼쪽이면 초상화가 점수 바깥쪽(왼쪽)에, 생존자가 점수 쪽에 온다. */
		bool bLeft = true;
		TWeakObjectPtr<UBorder> Panel;
		TWeakObjectPtr<UTextBlock> Score;
		/** 플레이어마다 요원 초상화 하나. 쓰러진 사람은 어둡게. */
		TWeakObjectPtr<UHorizontalBox> AliveBox;
		TArray<FShownMember> Shown;
		bool bShownOnce = false;
	};

	void HandleScoresChanged(AWDGameState* ChangedGameState);
	void HandlePhaseChanged(AWDGameState* ChangedGameState);
	void HandlePlayersChanged(AWDGameState* ChangedGameState);
	void HandleAliveChanged(AWDPlayerState* ChangedPlayerState);
	void HandleAgentsChanged(AWDGameState* ChangedGameState);
	UFUNCTION()
	void HandleTeamChanged(AWDPlayerState* ChangedPlayerState, FGenericTeamId NewTeamId);

	/** 플레이어의 생존 여부와 소속 팀을 따라간다. */
	void BindPlayers();
	void UnbindPlayers();

	void RebuildTeams();
	void RefreshScores();
	void RefreshRound();
	void RefreshAlive();
	/** 카운트다운. 매치가 진행되는 동안 ClockTimer로 돈다. */
	void RefreshClock();

	TArray<FTeamCells> TeamCells;
	TArray<TWeakObjectPtr<AWDPlayerState>> BoundPlayers;
	FTimerHandle ClockTimer;
};

/** 워밍업 카운트다운, 구매 단계, 라운드별 결과와 매치 결과. 상단 중앙 위쪽. */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDMatchBannerWidget : public UWDHUDElementWidget
{
	GENERATED_BODY()

public:
	virtual bool HidesUnderMenu() const override { return true; }

protected:
	virtual void BuildDefaultLayout(UCanvasPanel& Root) override;
	virtual void OnGameStateChanged(AWDGameState* OldGameState, AWDGameState* NewGameState) override;
	virtual void OnLocalTeamChanged() override;
	virtual void NativeDestruct() override;

	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UWidget> BannerPanel;

	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> TitleText;

	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> SubtitleText;

	/** 매치 후: 로컬 플레이어가 얻은 경험치와 레벨. */
	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> ExperienceText;

private:
	void HandlePhaseChanged(AWDGameState* ChangedGameState);
	/** 단계에 맞는 배너를 보여주고, 표시 중에는 타이머로 카운트다운한다. */
	void Refresh();

	FTimerHandle CountdownTimer;
	/** 결과 무대에서는 배너를 화면 위로 올려 무대 사람들을 가리지 않게. */
	TWeakObjectPtr<UCanvasPanelSlot> BannerSlot;
};

/**
 * 팀과 소속 플레이어를 점수순으로, 로컬 플레이어를 표시한다: 레벨, 에이전트, 궁극기 포인트, 크레딧(팀원 것만), 킬,
 * 데스, 어시스트. 아래에 지금까지의 라운드, 매치 후에는 로컬 플레이어 요약을 보여준다. 누르고 있는 동안과 매치 후에
 * 표시된다.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDScoreboardWidget : public UWDHUDElementWidget
{
	GENERATED_BODY()

protected:
	virtual void BuildDefaultLayout(UCanvasPanel& Root) override;
	virtual void OnGameStateChanged(AWDGameState* OldGameState, AWDGameState* NewGameState) override;
	virtual void OnScoreboardShownChanged() override;
	virtual void OnLocalTeamChanged() override;
	virtual void NativeDestruct() override;

	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "0"))
	float BoardWidth = 780.f;

	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UWidget> BoardPanel;

	/** 헤더를 만들고, 팀마다 행과 이어서 그 팀 플레이어들을 만든다. */
	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UVerticalBox> RowBox;

private:
	/** 보이는 동안 게임 상태와 모든 플레이어를 듣고, 숨겨진 동안은 아무것도 듣지 않는다. */
	void UpdateBindings();
	void BindPlayers();
	void UnbindPlayers();

	void HandleGameStateChanged(AWDGameState* ChangedGameState);
	void HandlePlayerInfoChanged(AWDPlayerState* ChangedPlayerState);
	UFUNCTION()
	void HandleTeamChanged(AWDPlayerState* ChangedPlayerState, FGenericTeamId NewTeamId);

	struct FScoreRow
	{
		FText Level;
		FText Agent;
		FText Name;
		FText Ultimate;
		FText Credits;
		FText Kills;
		FText Deaths;
		FText Assists;
	};

	void Rebuild();
	void AddRow(const FScoreRow& Columns, const FLinearColor& Color, const FLinearColor& Background);
	/** 플레이한 라운드마다 승자의 색으로 칸 하나, 승리 방식을 표시한다. */
	void AddRoundHistory(const AWDGameState& WDGameState, int32 LocalTeam);

	TArray<TWeakObjectPtr<AWDPlayerState>> BoundPlayers;
	TWeakObjectPtr<AWDGameState> BoundGameState;
	TWeakObjectPtr<UCanvasPanelSlot> BoardSlot;
};

/**
 * 로컬 플레이어가 죽어 있는 동안: 관전 중인 대상, 다음 라운드까지 탈락 상태(라운드가 결정되면 카운트다운), 팀원 전환과
 * 지도 열기 키를 보여준다. 카운트다운은 세는 동안만 타이머로 돈다. 나머지는 컨트롤러의 관전 대상과 라운드 단계를 따라간다.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDSpectateWidget : public UWDHUDElementWidget
{
	GENERATED_BODY()

protected:
	virtual void BuildDefaultLayout(UCanvasPanel& Root) override;
	virtual void BindController(AWDPlayerController& Controller) override;
	virtual void UnbindController(AWDPlayerController& Controller) override;
	virtual void OnGameStateChanged(AWDGameState* OldGameState, AWDGameState* NewGameState) override;
	virtual void OnCharacterChanged(AWDCharacter* OldCharacter, AWDCharacter* NewCharacter) override;
	virtual void OnScoreboardShownChanged() override;
	virtual void NativeDestruct() override;

	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "0.05", Units = "s"))
	float CountdownInterval = 0.25f;

	/** 관전 대상 제목 · 이름을 담은 판. 대상이 없으면 숨긴다. */
	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UWidget> WatchedPanel;

	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> TitleText;

	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> NameText;

	/** 다음 라운드까지 탈락, 또는 그 카운트다운. */
	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> StatusText;

	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> HintText;

private:
	void HandleCharacterDied(AWDCharacter* DeadCharacter);
	void HandlePhaseChanged(AWDGameState* ChangedGameState);

	void Refresh();
	/** 플레이어의 매핑에서 가져온 키라서 키를 바꾸면 반영된다. */
	FText MakeHint() const;

	FTimerHandle CountdownTimer;
};

/** 폭탄: 로컬 플레이어의 설치/해체 진행도와 지금 할 수 있는 행동. 하단 중앙. */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDBombWidget : public UWDHUDElementWidget
{
	GENERATED_BODY()

public:
	virtual bool HidesUnderMenu() const override { return true; }

protected:
	virtual void BuildDefaultLayout(UCanvasPanel& Root) override;
	virtual void OnGameStateChanged(AWDGameState* OldGameState, AWDGameState* NewGameState) override;
	virtual void OnCharacterChanged(AWDCharacter* OldCharacter, AWDCharacter* NewCharacter) override;
	virtual void OnLocalTeamChanged() override;
	virtual void NativeDestruct() override;

	/** 로컬 플레이어가 설치하거나 해체하는 동안 보인다. */
	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UWidget> ActionPanel;

	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> ActionText;

	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UProgressBar> ActionBar;

	/** 로컬 플레이어가 폭탄으로 지금 할 수 있는 것: 설치 지역 안에서 설치, 줍기, 폭탄 가까이서 해체. */
	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> HintText;

	/** 설치된 직후 양 팀에 안내를 보이는 시간. 그 뒤 수비는 폭탄 가까이 가야 다시 보인다. */
	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "0", Units = "s"))
	float PlantedHintDuration = 5.f;

	/** 수비에게 해체 안내가 보이는 폭탄과의 거리. */
	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "0", Units = "cm"))
	float DefuseHintRange = 800.f;

private:
	void HandleGameStateEvent(AWDGameState* ChangedGameState);
	void HandleCharacterDied(AWDCharacter* DeadCharacter);
	void Refresh();
	/** 설치/해체가 진행되는 동안 ProgressTimer로 도는 바. */
	void RefreshProgress();
	/** 위치에 따라 바뀌는 안내라면 HintTimer로 다시 부른다(폭탄을 들었거나 설치된 폭탄을 해체할 쪽일 때만). */
	void RefreshHint();
	/** bOutWatchPosition: 내 위치나 시간에 따라 안내가 바뀔 수 있다. */
	FText MakeHint(bool& bOutWatchPosition) const;

	FTimerHandle ProgressTimer;
	FTimerHandle HintTimer;
	/** 지금 폭탄이 설치된 상태로 본 것이 언제부터인지(로컬 월드 시간). 설치 안내를 잠시만 보이려고. */
	TWeakObjectPtr<const AWDBomb> PlantedBomb;
	double PlantedHintEndTime = 0.0;
};

/**
 * 매치 MVP 카드: 결과 무대 카메라가 MVP 앞으로 다가가면(AWDMenuStage::OnMvpShown) 화면 오른쪽에 띄운다.
 * 초상화 · 이름 · 요원 · 전투 점수, 아래에 K/D/A · 피해 · 첫 킬 · 설치/해체 · 클러치. 무대가 없는 맵에선 안 뜬다(배너가 MVP를 한 줄로 보여 줌).
 * MVP 하이라이트를 트는 동안엔 카드 대신 왼쪽 아래에 하이라이트 제목 · 라운드 · 연속 처치를 띄운다.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDMvpCardWidget : public UWDHUDElementWidget
{
	GENERATED_BODY()

public:
	virtual bool HidesUnderMenu() const override { return true; }

protected:
	virtual void BuildDefaultLayout(UCanvasPanel& Root) override;
	virtual void OnGameStateChanged(AWDGameState* OldGameState, AWDGameState* NewGameState) override;
	virtual void NativeDestruct() override;

	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UWidget> CardPanel;

	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UImage> PortraitImage;

	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> NameText;

	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> AgentText;

	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> ScoreText;

	/** 통계 줄(이름 · 값)을 채우는 칸. */
	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UVerticalBox> StatsBox;

	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UWidget> HighlightPanel;

	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> HighlightNameText;

	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> HighlightRoundText;

	/** 주인공이 처치할 때마다 바뀐다: 처치 · 더블 킬 · …. */
	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> HighlightKillText;

private:
	void HandlePhaseChanged(AWDGameState* ChangedGameState);
	void HandleMvpShown();
	void HandleHighlightChanged();
	void HandleHighlightKill(int32 Kills, bool bHeadshot);
	void HandleMvpInfoChanged(AWDPlayerState* ChangedPlayer);
	void Refresh();
	void SetStage(AWDMenuStage* Stage);
	void SetMvp(AWDPlayerState* Mvp);
	void AddStatLine(const FText& Label, const FText& Value);

	TWeakObjectPtr<AWDMenuStage> BoundStage;
	TWeakObjectPtr<AWDPlayerState> BoundMvp;
	TWeakObjectPtr<AWDHighlightReplay> BoundReplay;
};

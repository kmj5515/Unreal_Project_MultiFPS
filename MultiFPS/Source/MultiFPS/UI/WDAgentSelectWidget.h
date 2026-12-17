// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UI/WDMenuWidget.h"
#include "WDAgentSelectWidget.generated.h"

class AWDGameState;
class UBorder;
class UButton;
class UImage;
class UPanelWidget;
class UTextBlock;
class UWDAgentDefinition;
class UWidget;

/**
 * 에이전트 선택 화면의 에이전트 카드: 초상화, 역할 색 띠, 이름, 상태(선택됨 · 팀원이 고름)를 보여준다. 고른 카드는 금색 테두리,
 * 고를 수 없는 카드는 어둡다. UWDAgentSelectWidget이
 * 에이전트마다 하나씩 만들고 OnClicked와 OnHovered를 받는다.
 *
 * 디자이너 레이아웃이 없으면 위젯이 코드로 기본 레이아웃을 만든다. 블루프린트 서브클래스는 자체 레이아웃을 쓰고
 * BindWidgetOptional 위젯을 이름으로 바인딩할 수 있다.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDAgentCardWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void SetAgent(const UWDAgentDefinition& Agent);
	/** 로컬 플레이어가 고른 카드는 강조하고, 팀에 자리가 없는 에이전트는 회색으로 두며 클릭할 수 없다. bLocked면 고른 카드는 "확정", 나머지는 누를 수 없다. */
	void SetState(bool bChosen, bool bAvailable, bool bLocked = false);

	FSimpleDelegate OnClicked;
	FSimpleDelegate OnHovered;
	FSimpleDelegate OnUnhovered;

protected:
	virtual void NativeOnInitialized() override;

	UPROPERTY(BlueprintReadOnly, Category = "Agent", meta = (BindWidgetOptional))
	TObjectPtr<UButton> Button;

	UPROPERTY(BlueprintReadOnly, Category = "Agent", meta = (BindWidgetOptional))
	TObjectPtr<UImage> Portrait;

	UPROPERTY(BlueprintReadOnly, Category = "Agent", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> NameText;

	UPROPERTY(BlueprintReadOnly, Category = "Agent", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> RoleText;

	/** 카드 둘레. 고르면 금색. */
	UPROPERTY(BlueprintReadOnly, Category = "Agent", meta = (BindWidgetOptional))
	TObjectPtr<UBorder> Frame;

	/** 초상화 아래 역할 색 띠. */
	UPROPERTY(BlueprintReadOnly, Category = "Agent", meta = (BindWidgetOptional))
	TObjectPtr<UImage> RoleBar;

	/** "선택됨" · "팀원이 고름". 평소엔 비어 있다. */
	UPROPERTY(BlueprintReadOnly, Category = "Agent", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> StateText;

private:
	void BuildDefaultLayout();

	UFUNCTION()
	void HandleClicked();
	UFUNCTION()
	void HandleHovered();
	UFUNCTION()
	void HandleUnhovered();
};

/**
 * 첫 라운드 전의 에이전트 선택 화면(AWDGameState::IsAgentSelectPhase). 화면 전체를 덮고, 위에 제목 · 남은 시간,
 * 가운데에 가리키거나 고른 에이전트의 큰 초상화 · 역할 · 설명 · 능력(아이콘 · 키 · 얻는 법), 오른쪽에 팀원들의 선택,
 * 아래에 에이전트 카드 줄과 결정 버튼을 둔다. 카드 클릭은 이 화면에서만 고르는 것(대사 · 상세)이고,
 * 결정 버튼이 서버에 확정한다(AWDPlayerController::ServerChooseAgent). 확정은 되돌릴 수 없고, 사람이 모두
 * 확정하면 첫 라운드로 넘어간다. 시간이 끝나면 확정하지 않은 사람은 로비에서 고른 요원, 없으면 게임 모드가 정한 요원이 된다.
 *
 * AWDHUD가 단계 시작 때 열고, 단계가 끝나면 스스로 닫힌다. 닫기 키는 없다.
 *
 * 디자이너 레이아웃이 없으면 위젯이 코드로 기본 레이아웃을 만든다. 블루프린트 서브클래스는 자체 레이아웃을 쓰고
 * BindWidgetOptional 위젯을 이름으로 바인딩할 수 있다. 카드는 CardList, 팀원은 TeamList에
 * 들어간다.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDAgentSelectWidget : public UWDMenuWidget
{
	GENERATED_BODY()

public:
	UWDAgentSelectWidget(const FObjectInitializer& ObjectInitializer);

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeOnActivated() override;
	virtual void NativeOnDeactivated() override;

	/** 에이전트마다 만든다. */
	UPROPERTY(EditDefaultsOnly, Category = "Agent")
	TSubclassOf<UWDAgentCardWidget> CardClass;

	UPROPERTY(BlueprintReadOnly, Category = "Agent", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> TimeText;

	UPROPERTY(BlueprintReadOnly, Category = "Agent", meta = (BindWidgetOptional))
	TObjectPtr<UPanelWidget> CardList;

	UPROPERTY(BlueprintReadOnly, Category = "Agent", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> AgentNameText;

	UPROPERTY(BlueprintReadOnly, Category = "Agent", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> DescriptionText;

	/** 상세의 큰 초상화와 역할 색 테두리. */
	UPROPERTY(BlueprintReadOnly, Category = "Agent", meta = (BindWidgetOptional))
	TObjectPtr<UImage> DetailPortrait;

	UPROPERTY(BlueprintReadOnly, Category = "Agent", meta = (BindWidgetOptional))
	TObjectPtr<UBorder> DetailFrame;

	/** 역할 이름 딱지(역할 색 바탕). */
	UPROPERTY(BlueprintReadOnly, Category = "Agent", meta = (BindWidgetOptional))
	TObjectPtr<UBorder> RoleChip;

	UPROPERTY(BlueprintReadOnly, Category = "Agent", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> RoleText;

	/** 능력마다 한 줄을 만든다: 아이콘, 키, 이름, 얻는 법(가격 · 무료 충전 · 궁극기 점수). */
	UPROPERTY(BlueprintReadOnly, Category = "Agent", meta = (BindWidgetOptional))
	TObjectPtr<UPanelWidget> AbilityList;

	/** 팀원마다 선택을 담은 한 줄을 만든다. */
	UPROPERTY(BlueprintReadOnly, Category = "Agent", meta = (BindWidgetOptional))
	TObjectPtr<UPanelWidget> TeamList;

	/** 고른 요원을 확정한다. 내용이 UTextBlock이면 확정 뒤 글이 바뀐다. */
	UPROPERTY(BlueprintReadOnly, Category = "Agent", meta = (BindWidgetOptional))
	TObjectPtr<UButton> ConfirmButton;

private:
	struct FAgentCard
	{
		TWeakObjectPtr<UWDAgentCardWidget> Widget;
		TWeakObjectPtr<const UWDAgentDefinition> Agent;
	};

	void BuildDefaultLayout();

	void HandleAgentsChanged(AWDGameState* InGameState);
	void HandlePhaseChanged(AWDGameState* InGameState);

	/** 명단이 표시된 것과 다르면 에이전트마다 카드를 만든다. */
	void RebuildCards();
	/** 카드 상태, 상세 정보, 팀원들의 선택을 갱신한다. */
	void Refresh();
	void UpdateTime();
	/** 에이전트의 상세 정보. null이면 로컬 플레이어가 고른 에이전트, 그것도 없으면 첫 에이전트의 것. */
	void ShowDetails(const UWDAgentDefinition* Agent);
	/** 능력 한 줄 위젯. */
	UWidget* MakeAbilityRow(const struct FWDAgentAbility& Ability);
	/** 팀원 한 줄 위젯. */
	UWidget* MakeTeammateRow(const class AWDPlayerState& Teammate, bool bLocal);

	/** 카드 클릭: 이 화면에서만 고른다(확정 전). */
	void Pick(const UWDAgentDefinition* Agent);
	UFUNCTION()
	void HandleConfirmClicked();
	/** 확정했으면 그 요원, 아니면 화면에서 고른 요원, 그것도 없으면 로비에서 넘어온 요원. */
	const UWDAgentDefinition* GetChosenAgent() const;
	bool IsLocked() const;

	TWeakObjectPtr<AWDGameState> GameState;
	TArray<FAgentCard> Cards;
	TWeakObjectPtr<const UWDAgentDefinition> HoveredAgent;
	TWeakObjectPtr<const UWDAgentDefinition> PickedAgent;
	/** 지금 나오는 선택 대사. 다른 요원을 고르면 끊고 새로 낸다. */
	UPROPERTY(Transient)
	TObjectPtr<class UAudioComponent> SelectVoice;
	FTimerHandle TimeTimer;
	bool bBound = false;
};

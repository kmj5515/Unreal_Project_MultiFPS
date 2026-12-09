// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UI/WDMenuWidget.h"
#include "Game/WDPractice.h"
#include "WDGameMenuWidget.generated.h"

class UButton;
class UCommonActivatableWidget;

/**
 * 게임 메뉴. 매치 중 AWDHUD의 메뉴 레이어에서 메뉴 키(Escape)로 열며, 게임으로 돌아가기, 설정 화면(위에
 * 열림), 메인 메뉴로 나가기, 종료를 제공한다. 그동안 매치는 계속된다.
 *
 * 디자이너 레이아웃이 없으면 위젯이 코드로 기본 레이아웃을 만든다. 블루프린트 서브클래스는 자체 레이아웃을 쓰고
 * BindWidgetOptional 위젯을 이름으로 바인딩할 수 있다.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDGameMenuWidget : public UWDMenuWidget
{
	GENERATED_BODY()

public:
	UWDGameMenuWidget(const FObjectInitializer& ObjectInitializer);

protected:
	virtual void NativeOnInitialized() override;
	/** 연습장이면 연습 버튼을 보이고 항복은 숨긴다. */
	virtual void NativeOnActivated() override;
	virtual UWidget* NativeGetDesiredFocusTarget() const override;
	virtual const UInputAction* GetToggleAction(const UWDPlayerInputConfig& Config) const override;

	/** 설정 버튼이 이 메뉴 위에 연다. */
	UPROPERTY(EditDefaultsOnly, Category = "Menu")
	TSubclassOf<UCommonActivatableWidget> SettingsClass;

	UPROPERTY(BlueprintReadOnly, Category = "Menu", meta = (BindWidgetOptional))
	TObjectPtr<UButton> ResumeButton;

	UPROPERTY(BlueprintReadOnly, Category = "Menu", meta = (BindWidgetOptional))
	TObjectPtr<UButton> SettingsButton;

	/** 팀이 매치를 포기하도록 투표한다. */
	UPROPERTY(BlueprintReadOnly, Category = "Menu", meta = (BindWidgetOptional))
	TObjectPtr<UButton> SurrenderButton;

	UPROPERTY(BlueprintReadOnly, Category = "Menu", meta = (BindWidgetOptional))
	TObjectPtr<UButton> LeaveButton;

	UPROPERTY(BlueprintReadOnly, Category = "Menu", meta = (BindWidgetOptional))
	TObjectPtr<UButton> QuitButton;

	/** 연습장에서만 보이는 아래 버튼들의 묶음. */
	UPROPERTY(BlueprintReadOnly, Category = "Practice", meta = (BindWidgetOptional))
	TObjectPtr<UWidget> PracticePanel;

	UPROPERTY(BlueprintReadOnly, Category = "Practice", meta = (BindWidgetOptional))
	TObjectPtr<UButton> StandingTargetButton;

	UPROPERTY(BlueprintReadOnly, Category = "Practice", meta = (BindWidgetOptional))
	TObjectPtr<UButton> MovingTargetButton;

	UPROPERTY(BlueprintReadOnly, Category = "Practice", meta = (BindWidgetOptional))
	TObjectPtr<UButton> FightingBotButton;

	UPROPERTY(BlueprintReadOnly, Category = "Practice", meta = (BindWidgetOptional))
	TObjectPtr<UButton> RemoveBotsButton;

	UPROPERTY(BlueprintReadOnly, Category = "Practice", meta = (BindWidgetOptional))
	TObjectPtr<UButton> GiveBombButton;

private:
	void BuildDefaultLayout();

	UFUNCTION()
	void HandleResumeClicked();
	UFUNCTION()
	void HandleSettingsClicked();
	UFUNCTION()
	void HandleSurrenderClicked();
	UFUNCTION()
	void HandleLeaveClicked();
	UFUNCTION()
	void HandleQuitClicked();

	void SendPracticeCommand(EWDPracticeCommand Command);
	UFUNCTION()
	void HandleStandingTargetClicked() { SendPracticeCommand(EWDPracticeCommand::AddStandingTarget); }
	UFUNCTION()
	void HandleMovingTargetClicked() { SendPracticeCommand(EWDPracticeCommand::AddMovingTarget); }
	UFUNCTION()
	void HandleFightingBotClicked() { SendPracticeCommand(EWDPracticeCommand::AddFightingBot); }
	UFUNCTION()
	void HandleRemoveBotsClicked() { SendPracticeCommand(EWDPracticeCommand::RemoveBots); }
	UFUNCTION()
	void HandleGiveBombClicked() { SendPracticeCommand(EWDPracticeCommand::GiveBomb); }
};

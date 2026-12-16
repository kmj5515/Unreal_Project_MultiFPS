// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UI/WDMenuWidget.h"
#include "WDMainMenuWidget.generated.h"

class UButton;
class UCommonActivatableWidget;
class UTextBlock;
class UWDProfileWidget;

/**
 * 메인 메뉴(홈): 봇전 시작 · 연습장 · 설정 · 종료와 로컬 프로필. 포트폴리오로 나눠 주는 빌드라 바로 놀 수 있게
 * 봇전 시작은 로비 없이 첫 경기 맵(UWDMapSettings::MatchMaps)을 FromMenu로 연다 — 빈자리는 봇이 채우고
 * 끝나면 이 메뉴로 돌아온다. 로비 · 직접 참가 코드(UWDSessionSubsystem, AWDLobbyGameMode)는 그대로 있고
 * 이 화면에서만 뺐다. 마지막 접속 실패 이유도 보여준다(UWDGameInstance). Escape로 닫히지 않는다.
 *
 * 디자이너 레이아웃이 없으면 위젯이 코드로 기본 레이아웃을 만든다. 블루프린트 서브클래스는 자체 레이아웃을 쓰고
 * BindWidgetOptional 위젯을 이름으로 바인딩할 수 있다.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDMainMenuWidget : public UWDMenuWidget
{
	GENERATED_BODY()

public:
	UWDMainMenuWidget(const FObjectInitializer& ObjectInitializer);

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeOnActivated() override;
	virtual UWidget* NativeGetDesiredFocusTarget() const override;

	/** 설정 버튼이 메뉴 위에 연다. */
	UPROPERTY(EditDefaultsOnly, Category = "Menu")
	TSubclassOf<UCommonActivatableWidget> SettingsClass;

	/** 봇전을 바로 시작한다. */
	UPROPERTY(BlueprintReadOnly, Category = "Menu", meta = (BindWidgetOptional))
	TObjectPtr<UButton> PlayButton;

	/** 혼자 연습장(UWDMapSettings::PracticeMap)으로 간다. */
	UPROPERTY(BlueprintReadOnly, Category = "Menu", meta = (BindWidgetOptional))
	TObjectPtr<UButton> PracticeButton;

	UPROPERTY(BlueprintReadOnly, Category = "Menu", meta = (BindWidgetOptional))
	TObjectPtr<UButton> SettingsButton;

	UPROPERTY(BlueprintReadOnly, Category = "Menu", meta = (BindWidgetOptional))
	TObjectPtr<UButton> QuitButton;

	/** 플레이어 이름, 레벨, 전적. */
	UPROPERTY(BlueprintReadOnly, Category = "Menu", meta = (BindWidgetOptional))
	TObjectPtr<UWDProfileWidget> ProfilePanel;

	/** 마지막 접속이 실패한 이유, 또는 지금 진행 상황. */
	UPROPERTY(BlueprintReadOnly, Category = "Menu", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> MessageText;

private:
	void BuildDefaultLayout();
	void ShowMessage(const FText& Message, const FLinearColor& Color);
	/** 맵을 연다. 여는 동안 버튼을 막는다. 맵이 없으면 NoMapMessage를 보이고 false. */
	bool TravelTo(const FString& Map, const FString& Options, const FText& NoMapMessage);

	UFUNCTION()
	void HandlePlayClicked();
	UFUNCTION()
	void HandlePracticeClicked();
	UFUNCTION()
	void HandleSettingsClicked();
	UFUNCTION()
	void HandleQuitClicked();
};

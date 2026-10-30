// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Types/SlateEnums.h"
#include "UI/WDMenuWidget.h"
#include "WDMainMenuWidget.generated.h"

class UButton;
class UCommonActivatableWidget;
class UEditableTextBox;
class UPanelWidget;
class UTextBlock;
class UWDProfileWidget;
class UWDSettingChoiceWidget;

/**
 * 메인 메뉴: 게임 호스팅(리슨 서버로 로비를 연다), 주소나 로컬 네트워크에서 찾은
 * 게임(UWDSessionSubsystem)으로 접속, 설정 화면, 종료, 그리고 로컬 프로필. 마지막 접속 실패 이유도
 * 보여준다(UWDGameInstance). 계속 열려 있으며 Escape로 닫히지 않는다.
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
	virtual void NativeDestruct() override;
	virtual UWidget* NativeGetDesiredFocusTarget() const override;

	/** 설정 버튼이 메뉴 위에 연다. */
	UPROPERTY(EditDefaultsOnly, Category = "Menu")
	TSubclassOf<UCommonActivatableWidget> SettingsClass;

	UPROPERTY(BlueprintReadOnly, Category = "Menu", meta = (BindWidgetOptional))
	TObjectPtr<UButton> HostButton;

	/** 접속할 주소. 예: 192.168.0.10 또는 192.168.0.10:7777. */
	UPROPERTY(BlueprintReadOnly, Category = "Menu", meta = (BindWidgetOptional))
	TObjectPtr<UEditableTextBox> AddressBox;

	UPROPERTY(BlueprintReadOnly, Category = "Menu", meta = (BindWidgetOptional))
	TObjectPtr<UButton> JoinButton;

	/** 로컬 네트워크에서 게임을 찾는다. */
	UPROPERTY(BlueprintReadOnly, Category = "Menu", meta = (BindWidgetOptional))
	TObjectPtr<UButton> FindButton;

	/** 찾은 게임 중 고르는 목록. 다른 자식보다 앞에 두며 게임이 있을 때만 보인다. */
	UPROPERTY(BlueprintReadOnly, Category = "Menu", meta = (BindWidgetOptional))
	TObjectPtr<UPanelWidget> GameRow;

	/** GameRow에서 고른 게임에 접속한다. */
	UPROPERTY(BlueprintReadOnly, Category = "Menu", meta = (BindWidgetOptional))
	TObjectPtr<UButton> JoinGameButton;

	UPROPERTY(EditDefaultsOnly, Category = "Menu")
	TSubclassOf<UWDSettingChoiceWidget> ChoiceClass;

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
	void HandleGamesFound(bool bSucceeded);
	void HandleJoinGameFailed();

	UPROPERTY(Transient)
	TObjectPtr<UWDSettingChoiceWidget> GameChoice;
	/** 플레이어가 게임 검색을 했고 아직 결과를 받지 못했다. */
	bool bSearchStarted = false;

	UFUNCTION()
	void HandleHostClicked();
	UFUNCTION()
	void HandleJoinClicked();
	UFUNCTION()
	void HandleAddressCommitted(const FText& InText, ETextCommit::Type CommitMethod);
	UFUNCTION()
	void HandleFindClicked();
	UFUNCTION()
	void HandleJoinGameClicked();
	UFUNCTION()
	void HandleSettingsClicked();
	UFUNCTION()
	void HandleQuitClicked();
};

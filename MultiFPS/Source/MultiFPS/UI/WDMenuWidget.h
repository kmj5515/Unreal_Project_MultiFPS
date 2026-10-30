// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "CommonActivatableWidget.h"
#include "WDMenuWidget.generated.h"

class UInputAction;
class UTextBlock;
class UWDPlayerInputConfig;

/**
 * 매치 HUD(AWDHUD) 메뉴 레이어에 열리는 화면들의 베이스(예: 구매 메뉴). 열려 있는 동안 커서를 쓰고 게임 입력을
 * 막는다. 게임 입력이 꺼지면 메뉴를 연 키가 컨트롤러가 아니라 메뉴에 전달되므로, 메뉴가 그 키의 매핑과 CloseKeys로
 * 스스로 닫히며 CloseHintText에 그 키를 표시한다.
 *
 * 패널 바깥 클릭은 삼켜서 포커스가 게임 뷰포트로 넘어가지 않게 한다. 넘어가면 닫기 키가 메뉴에 닿지 않는다.
 */
UCLASS(Abstract, meta = (DisableNativeTick))
class MULTIFPS_API UWDMenuWidget : public UCommonActivatableWidget
{
	GENERATED_BODY()

public:
	UWDMenuWidget(const FObjectInitializer& ObjectInitializer);

	virtual TOptional<FUIInputConfig> GetDesiredInputConfig() const override;

protected:
	/** 서브클래스가 내용을 먼저 구성한 뒤 이것을 호출하면 NativeGetDesiredFocusTarget으로 포커스를 옮긴다. */
	virtual void NativeOnActivated() override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

	/** 이 메뉴를 여는 키의 액션. 그 키로 닫기도 한다. */
	virtual const UInputAction* GetToggleAction(const UWDPlayerInputConfig& Config) const { return nullptr; }

	/** 토글 액션에 매핑된 키 외에 메뉴를 닫는 키. */
	UPROPERTY(EditDefaultsOnly, Category = "Menu")
	TArray<FKey> CloseKeys;

	/** 메뉴를 닫는 키를 표시한다. */
	UPROPERTY(BlueprintReadOnly, Category = "Menu", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> CloseHintText;

private:
	/** 토글 액션의 키와 CloseKeys. CloseHintText에 표시된다. */
	void GatherCloseKeys();

	TArray<FKey> ActiveCloseKeys;
};

// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "CommonActivatableWidget.h"
#include "WDGameLayout.generated.h"

class UCommonActivatableWidgetStack;

/** 게임 레이아웃에서 화면이 놓이는 레이어. 나중 레이어가 앞 레이어 위에 그려진다. */
UENUM(BlueprintType)
enum class EWDUILayer : uint8
{
	/** HUD 위에 놓이고 게임 조작을 유지하는 화면(예: 지도 오버레이). */
	Game,
	/** 열려 있는 동안 커서를 쓰고 게임 입력을 막는 메뉴(예: 상점). */
	Menu,
};

/**
 * 로컬 플레이어 UMG의 루트. 플레이어당 하나이며 AWDHUD가 소유한다. EWDUILayer마다 CommonUI 활성화
 * 스택을 쌓는다. 화면은 레이어에 push하고 스스로 비활성화해 빠져나간다.
 *
 * 레이아웃은 화면에 있는 동안 활성이며 게임 입력(마우스 캡처, 커서 숨김)을 요구한다. 다른 입력을 요구하는 화면(메뉴는
 * 커서)이 열려 있으면 그쪽이 우선하고, 마지막 화면이 닫히면 CommonUI가 레이아웃의 입력으로 돌아간다.
 *
 * 디자이너 레이아웃이 없으면 코드로 기본 레이아웃을 만든다. 블루프린트 서브클래스가 자체 레이아웃을 쓰려면 레이어마다 스택을
 * 이름으로 바인딩해야 한다.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDGameLayout : public UCommonActivatableWidget
{
	GENERATED_BODY()

public:
	UWDGameLayout(const FObjectInitializer& ObjectInitializer);

	UCommonActivatableWidgetStack* GetLayer(EWDUILayer Layer) const;

	/** WidgetClass 화면을 Layer에 만들고 활성화한다. */
	template <typename WidgetT = UCommonActivatableWidget>
	WidgetT* PushWidget(EWDUILayer Layer, TSubclassOf<UCommonActivatableWidget> WidgetClass)
	{
		return Cast<WidgetT>(PushWidgetInternal(Layer, WidgetClass));
	}

	/** 모든 레이어에서 WidgetClass의 활성 화면. 없으면 null. */
	UCommonActivatableWidget* FindWidget(TSubclassOf<UCommonActivatableWidget> WidgetClass) const;

	virtual TOptional<FUIInputConfig> GetDesiredInputConfig() const override;

protected:
	virtual void NativeOnInitialized() override;

	UPROPERTY(BlueprintReadOnly, Category = "Layout", meta = (BindWidget))
	TObjectPtr<UCommonActivatableWidgetStack> GameLayer;

	UPROPERTY(BlueprintReadOnly, Category = "Layout", meta = (BindWidget))
	TObjectPtr<UCommonActivatableWidgetStack> MenuLayer;

private:
	void BuildDefaultLayout();
	UCommonActivatableWidget* PushWidgetInternal(EWDUILayer Layer, TSubclassOf<UCommonActivatableWidget> WidgetClass);
};

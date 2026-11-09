// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "WDStageNameplate.generated.h"

class UTextBlock;

/** 메뉴 · 결과 무대(AWDMenuStage)에 선 캐릭터 머리 위 이름. 위젯 컴포넌트(화면 공간)로 띄운다. */
UCLASS()
class MULTIFPS_API UWDStageNameplate : public UUserWidget
{
	GENERATED_BODY()

public:
	/** bHighlight면 내 이름 색. */
	void SetPlayerName(const FText& PlayerName, bool bHighlight);

protected:
	virtual void NativeOnInitialized() override;

private:
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> NameText;
};

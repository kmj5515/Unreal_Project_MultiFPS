// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Types/SlateEnums.h"
#include "WDProfileWidget.generated.h"

class UEditableTextBox;
class UPanelWidget;
class UProgressBar;
class UTextBlock;

/**
 * 로컬 플레이어의 프로필(UWDProfileSubsystem): 플레이할 이름, 레벨과 다음 레벨까지의 경험치, 모든 매치의
 * 전적. 표시되는 동안 프로필을 따라간다. 메인 메뉴의 일부.
 *
 * 디자이너 레이아웃이 없으면 위젯이 코드로 기본 레이아웃을 만든다. 블루프린트 서브클래스는 자체 레이아웃을 쓰고
 * BindWidgetOptional 위젯을 이름으로 바인딩할 수 있다. 전적 행은 StatList에 들어간다.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDProfileWidget : public UUserWidget
{
	GENERATED_BODY()

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	/** 플레이할 이름. 확정하면 저장된다. */
	UPROPERTY(BlueprintReadOnly, Category = "Profile", meta = (BindWidgetOptional))
	TObjectPtr<UEditableTextBox> NameBox;

	UPROPERTY(BlueprintReadOnly, Category = "Profile", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> LevelText;

	/** 이 레벨에서 다음 레벨까지의 진행도. */
	UPROPERTY(BlueprintReadOnly, Category = "Profile", meta = (BindWidgetOptional))
	TObjectPtr<UProgressBar> ExperienceBar;

	UPROPERTY(BlueprintReadOnly, Category = "Profile", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> ExperienceText;

	UPROPERTY(BlueprintReadOnly, Category = "Profile", meta = (BindWidgetOptional))
	TObjectPtr<UPanelWidget> StatList;

private:
	void BuildDefaultLayout();
	void Refresh();
	void AddStat(const FText& Label, const FText& Value);

	UFUNCTION()
	void HandleNameCommitted(const FText& InText, ETextCommit::Type CommitMethod);
};

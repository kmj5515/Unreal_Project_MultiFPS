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
 * The local player's profile (UWDProfileSubsystem): the name to play under, the level with the experience to the
 * next one, and the record over every match. Follows the profile while shown. Part of the main menu.
 *
 * Without a designer layout the widget builds a default one in code. A Blueprint subclass can supply its own
 * layout instead and bind any of the BindWidgetOptional widgets by name; stat rows go into StatList.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDProfileWidget : public UUserWidget
{
	GENERATED_BODY()

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	/** The name to play under; saved when committed. */
	UPROPERTY(BlueprintReadOnly, Category = "Profile", meta = (BindWidgetOptional))
	TObjectPtr<UEditableTextBox> NameBox;

	UPROPERTY(BlueprintReadOnly, Category = "Profile", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> LevelText;

	/** Progress from this level to the next. */
	UPROPERTY(BlueprintReadOnly, Category = "Profile", meta = (BindWidgetOptional))
	TObjectPtr<UProgressBar> ExperienceBar;

	UPROPERTY(BlueprintReadOnly, Category = "Profile", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> ExperienceText;

	/** Gets a row per stat. */
	UPROPERTY(BlueprintReadOnly, Category = "Profile", meta = (BindWidgetOptional))
	TObjectPtr<UPanelWidget> StatList;

private:
	void BuildDefaultLayout();
	void Refresh();
	void AddStat(const FText& Label, const FText& Value);

	UFUNCTION()
	void HandleNameCommitted(const FText& InText, ETextCommit::Type CommitMethod);
};

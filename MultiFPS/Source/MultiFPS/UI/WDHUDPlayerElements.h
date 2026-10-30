// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Game/WDEconomyTypes.h"
#include "UI/WDHUDElementWidget.h"
#include "WDHUDPlayerElements.generated.h"

class AWDPlayerController;
class AWDWeapon;
class UAbilitySystemComponent;
class UBorder;
class UHorizontalBox;
class UVerticalBox;
struct FOnAttributeChangeData;

/** 생명력과 방어구 바, 잔액, 방금 들어온 보상. 좌하단. */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDVitalsWidget : public UWDHUDElementWidget
{
	GENERATED_BODY()

protected:
	virtual void BuildDefaultLayout(UCanvasPanel& Root) override;
	virtual void BindController(AWDPlayerController& Controller) override;
	virtual void UnbindController(AWDPlayerController& Controller) override;
	virtual void OnPlayerStateChanged(AWDPlayerState* OldPlayerState, AWDPlayerState* NewPlayerState) override;

	/** 보상이 잔액 위에 머무는 초. 그동안 같은 종류가 또 들어오면 합쳐진다. */
	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "0", Units = "s"))
	float RewardLifetime = 2.5f;

	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> HealthText;

	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UProgressBar> HealthBar;

	/** 방어구가 없으면 숨긴다. */
	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> ArmorText;

	/** 방어구가 없으면 숨긴다. */
	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UProgressBar> ArmorBar;

	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> MoneyText;

	/** 최근 보상마다 한 줄, 최신이 아래. */
	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UVerticalBox> RewardBox;

private:
	struct FReward
	{
		EWDRewardReason Reason = EWDRewardReason::Kill;
		int32 Amount = 0;
		int32 Experience = 0;
		double Time = 0.0;
		TWeakObjectPtr<UTextBlock> Text;
	};

	void HandleAttributeChanged(const FOnAttributeChangeData& Data);
	void HandleMoneyChanged(AWDPlayerState* ChangedPlayerState);
	void HandleRewardReceived(EWDRewardReason Reason, int32 Amount, int32 Experience);
	/** 같은 방식으로 페이드되는 보상 줄을 추가한다. */
	UTextBlock* AddLine(const FLinearColor& Color);
	/** RewardTimer로 보상을 페이드하고 지운다. */
	void UpdateRewards();

	void RefreshVitals();
	void RefreshMoney();
	static FText DescribeReward(const FReward& Reward);

	TArray<FReward> Rewards;
	TWeakObjectPtr<UAbilitySystemComponent> BoundAbilitySystem;
	TArray<FDelegateHandle> AttributeHandles;
	FTimerHandle RewardTimer;
	int32 ShownHealth = INDEX_NONE;
	int32 ShownArmor = INDEX_NONE;
	int32 ShownMoney = INDEX_NONE;
};

/** 로컬 플레이어가 걸어서 무기를 든 동안 무기 이름, 탄창, 예비 탄, 재장전 상태. 우하단. */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDWeaponInfoWidget : public UWDHUDElementWidget
{
	GENERATED_BODY()

protected:
	virtual void BuildDefaultLayout(UCanvasPanel& Root) override;
	virtual void OnCharacterChanged(AWDCharacter* OldCharacter, AWDCharacter* NewCharacter) override;
	virtual void NativeDestruct() override;

	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UWidget> WeaponPanel;

	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> WeaponNameText;

	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> AmmoText;

	/** `" / reserve"` 형식이며 재장전 중에는 "RELOADING". */
	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> ReserveText;

private:
	void BindWeapon(AWDWeapon* NewWeapon);
	void HandleWeaponChanged(AWDWeapon* NewWeapon, AWDWeapon* OldWeapon);
	void HandleAmmoChanged(AWDWeapon* Weapon);
	void HandleReloadStarted(AWDWeapon* Weapon);
	void HandleCharacterStateChanged(AWDCharacter* ChangedCharacter);
	void HandleReloadFinished();

	void Refresh();

	TWeakObjectPtr<AWDWeapon> BoundWeapon;
	FTimerHandle ReloadTimer;
	bool bReloading = false;
};

/**
 * 에이전트 능력의 키와 충전 수, 들고 있으면 폭탄: 병사가 폭탄/능력 슬롯에 가진 것마다 카드를 두고, 손에 든 것은 밝게,
 * 소모된 충전이 돌아올 때까지 남은 초, 충전 안 된 궁극기는 포인트를 표시한다. 하단 중앙. 충전이 돌아오는 중일 때만
 * 타이머로 카운트다운한다.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDAbilitiesWidget : public UWDHUDElementWidget
{
	GENERATED_BODY()

protected:
	virtual void BuildDefaultLayout(UCanvasPanel& Root) override;
	virtual void OnCharacterChanged(AWDCharacter* OldCharacter, AWDCharacter* NewCharacter) override;
	virtual void OnPlayerStateChanged(AWDPlayerState* OldPlayerState, AWDPlayerState* NewPlayerState) override;
	virtual void NativeDestruct() override;

	/** 든 능력과 폭탄마다 카드를 만든다. */
	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UHorizontalBox> CardRow;

private:
	struct FCard
	{
		TWeakObjectPtr<AWDWeapon> Weapon;
		TWeakObjectPtr<UBorder> Frame;
		TWeakObjectPtr<UTextBlock> KeyText;
		TWeakObjectPtr<UTextBlock> ChargesText;
		TWeakObjectPtr<UTextBlock> RechargeText;
	};

	void HandleWeaponsChanged();
	void HandleWeaponChanged(AWDWeapon* NewWeapon, AWDWeapon* OldWeapon);
	void HandleAmmoChanged(AWDWeapon* Weapon);
	void HandleCharacterStateChanged(AWDCharacter* ChangedCharacter);
	void HandleUltimatePointsChanged(AWDPlayerState* PlayerState);
	/** 무기 슬롯 밖에서 든 것마다 카드를 두고 충전 수를 따라간다. */
	void RebuildCards();
	void UnbindCards();
	void Refresh();

	TArray<FCard> Cards;
	FTimerHandle RechargeTimer;
};

/**
 * 무기의 탄퍼짐에 따라 벌어지고 조준하면 사라지는 조준선. 퍼짐이 없는 무기는 점, 그리고 히트 마커. Paint에서 그린다.
 * 퍼짐과 조준은 변하는 동안만 타이머로 읽는다: 발사 후 블룸이 회복될 때까지와 조준이 움직이는 동안.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDCrosshairWidget : public UWDHUDElementWidget
{
	GENERATED_BODY()

protected:
	virtual void BindController(AWDPlayerController& Controller) override;
	virtual void UnbindController(AWDPlayerController& Controller) override;
	virtual void OnCharacterChanged(AWDCharacter* OldCharacter, AWDCharacter* NewCharacter) override;
	virtual void OnScoreboardShownChanged() override;
	virtual void NativeDestruct() override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "0", Units = "s"))
	float HitMarkerLifetime = 0.25f;

	/** 퍼짐이 변하는 동안 읽는 주기. */
	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "0.005", Units = "s"))
	float SpreadUpdateInterval = 1.f / 60.f;

	/** 퍼짐이 멈춰 있을 때 읽는 주기. 이동 · 점프는 이벤트가 없어 이 주기로 알아챈다. */
	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "0.005", Units = "s"))
	float SpreadIdleInterval = 0.1f;

private:
	void BindWeapon(AWDWeapon* NewWeapon);
	void HandleWeaponChanged(AWDWeapon* NewWeapon, AWDWeapon* OldWeapon);
	void HandleCharacterStateChanged(AWDCharacter* ChangedCharacter);
	void HandleSpreadMayChange();
	void HandleShotFired(AWDWeapon* Weapon);
	void HandleHitConfirmed(bool bKilled);

	/** 퍼짐, 시야각, 조준을 읽는다. 퍼짐이 변하는 동안은 빠르게, 멈추면 느리게 다시 읽는다. */
	void UpdateSpread();
	void SetSpreadTimer(float Interval);

	TWeakObjectPtr<AWDWeapon> BoundWeapon;
	FDelegateHandle AimMovingHandle;
	FTimerHandle SpreadTimer;
	float SpreadTimerInterval = 0.f;

	bool bShowCrosshair = false;
	bool bDot = false;
	float SpreadAngle = 0.f;
	float HalfFOV = 45.f;
	float Opacity = 1.f;

	double LastHitTime = -1.0;
	bool bLastHitKilled = false;
};

/**
 * 스코프 무기를 들면 화면을 덮는 스코프: 렌즈 밖은 검게, 안에는 조준선과 눈금. Paint에서 그린다.
 * 1인칭 애니메이션의 스코프 상태가 바뀔 때만 켜고 끄며, 켤 때 검은 화면에서 짧게 밝아진다.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDScopeWidget : public UWDHUDElementWidget
{
	GENERATED_BODY()

protected:
	virtual void NativeOnInitialized() override;
	virtual void OnCharacterChanged(AWDCharacter* OldCharacter, AWDCharacter* NewCharacter) override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

	/** 화면 높이 대비 렌즈 지름. */
	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "0.1", ClampMax = "1"))
	float LensDiameter = 0.95f;

	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "0", Units = "s"))
	float FadeInTime = 0.15f;

private:
	void HandleScopedChanged();

	double ScopedTime = -1.0;
};

/** 조준선 둘레에서 피해가 온 방향을 가리키는 호. 시야에 따라 돈다. Paint에서 그린다. */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDDamageIndicatorWidget : public UWDHUDElementWidget
{
	GENERATED_BODY()

protected:
	virtual void NativeOnInitialized() override;
	virtual void BindController(AWDPlayerController& Controller) override;
	virtual void UnbindController(AWDPlayerController& Controller) override;
	virtual void NativeDestruct() override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "0", Units = "s"))
	float IndicatorLifetime = 1.5f;

private:
	struct FIndicator
	{
		FVector SourceLocation = FVector::ZeroVector;
		double Time = 0.0;
	};

	void HandleDamageTaken(const FVector& SourceLocation, float Damage);
	/** 만료된 표시를 지우고, 남은 것이 없으면 위젯을 숨긴다. */
	void PruneIndicators();

	TArray<FIndicator> Indicators;
	FTimerHandle PruneTimer;
};

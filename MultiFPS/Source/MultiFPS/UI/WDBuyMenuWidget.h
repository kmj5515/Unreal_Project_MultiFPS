// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UI/WDMenuWidget.h"
#include "Weapon/WDWeapon.h"
#include "WDBuyMenuWidget.generated.h"

class AWDCharacter;
class AWDGameState;
class AWDPlayerController;
class AWDPlayerState;
class UAbilitySystemComponent;
class UButton;
class UImage;
class UPanelWidget;
class UTexture2D;
class UTextBlock;
class UWDAgentDefinition;
class UWDEquipmentComponent;
class UWDWeaponCatalog;
struct FOnAttributeChangeData;

/**
 * 이름과 옆에 세부 정보(예: 무기와 가격)가 있는 버튼. UWDBuyMenuWidget이 무기마다 하나씩 만들고
 * OnClicked(좌클릭, 구매) · OnRightClicked(우클릭, 되팔기)를 받는다.
 *
 * 디자이너 레이아웃이 없으면 위젯이 코드로 기본 레이아웃을 만든다. 블루프린트 서브클래스는 자체 레이아웃을 쓰고
 * BindWidgetOptional 위젯을 이름으로 바인딩할 수 있다.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDBuyButtonWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void SetLabel(const FText& Label, const FText& Detail);
	/** 마우스를 올리면 보이는 설명. 빈 글이면 없앤다. */
	void SetTip(const FText& Tip);
	/** 이름 위에 그림을 Size(px)로 보인다. 없으면 그림 자리를 접는다. */
	void SetIcon(const TSoftObjectPtr<UTexture2D>& Texture, const FVector2D& Size);
	/** 들고 있는 무기는 원래 밝기로, 나머지는 어둡게 보인다. */
	void SetOwned(bool bOwned);
	void SetDetailColor(const FLinearColor& Color);
	void SetClickable(bool bClickable);

	UButton* GetButton() const { return Button; }

	FSimpleDelegate OnClicked;
	/** UButton은 좌클릭만 처리하고 우클릭은 이 위젯으로 올려 보낸다. 버튼이 꺼져 있어도 온다. */
	FSimpleDelegate OnRightClicked;

protected:
	virtual void NativeOnInitialized() override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

	UPROPERTY(BlueprintReadOnly, Category = "Buy", meta = (BindWidgetOptional))
	TObjectPtr<UButton> Button;

	UPROPERTY(BlueprintReadOnly, Category = "Buy", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> LabelText;

	UPROPERTY(BlueprintReadOnly, Category = "Buy", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> DetailText;

	UPROPERTY(BlueprintReadOnly, Category = "Buy", meta = (BindWidgetOptional))
	TObjectPtr<UImage> IconImage;

private:
	void BuildDefaultLayout();

	UFUNCTION()
	void HandleClicked();
};

/**
 * 구매 메뉴: 게임 상태의 무기 카탈로그를 슬롯별 행으로, 방어구를 별도 행으로 보여주고 잔액과 병사가 든 것도 보여준다.
 * 무기를 좌클릭하면 그 슬롯의 무기를 대체해 즉시 구매하고(AWDGameMode::BuyWeapon), 방어구는 기존 방어구를
 * 대체해 구매한다(AWDGameMode::BuyArmor). 같은 구매 단계에 산 것을 우클릭하면 되판다. 요원의 살 수 있는 능력은
 * 좌클릭마다 충전 1회를 사고(AWDGameMode::BuyAbilityCharge), 우클릭마다 이번에 산 충전을 1회 되판다.
 * 구매는 구매 단계에만 열리며 그 밖에는 가격만 보여준다.
 *
 * 상점 키로 열고 구매 단계가 끝나면 스스로 닫는다. Tick은 쓰지 않는다. 열려 있는 동안 카탈로그, 단계, 잔액, 병사의
 * 무기, 방어구 이벤트로 화면을 갱신한다.
 *
 * 디자이너 레이아웃이 없으면 위젯이 코드로 기본 레이아웃을 만든다. 블루프린트 서브클래스는 자체 레이아웃을 쓰고
 * BindWidgetOptional 위젯을 이름으로 바인딩할 수 있다. 슬롯 행은 SlotList에 들어간다.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDBuyMenuWidget : public UWDMenuWidget
{
	GENERATED_BODY()

public:
	UWDBuyMenuWidget(const FObjectInitializer& ObjectInitializer);

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeOnActivated() override;
	virtual void NativeOnDeactivated() override;
	virtual UWidget* NativeGetDesiredFocusTarget() const override;
	virtual const UInputAction* GetToggleAction(const UWDPlayerInputConfig& Config) const override;

	/** 무기마다 만든다. */
	UPROPERTY(EditDefaultsOnly, Category = "Buy")
	TSubclassOf<UWDBuyButtonWidget> ButtonClass;

	UPROPERTY(BlueprintReadOnly, Category = "Buy", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> MoneyText;

	/** 구매가 열려 있는지와 되팔기 방식. */
	UPROPERTY(BlueprintReadOnly, Category = "Buy", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> StatusText;

	/** 아이템이 있는 무기 슬롯마다 행을 만들고, 이어서 방어구 행을 만든다. */
	UPROPERTY(BlueprintReadOnly, Category = "Buy", meta = (BindWidgetOptional))
	TObjectPtr<UPanelWidget> SlotList;

private:
	struct FWeaponButton
	{
		TWeakObjectPtr<UWDBuyButtonWidget> Widget;
		TSubclassOf<AWDWeapon> WeaponClass;
		int32 Price = 0;
	};

	struct FAbilityButton
	{
		TWeakObjectPtr<UWDBuyButtonWidget> Widget;
		EWDWeaponSlot Slot = EWDWeaponSlot::Ability1;
	};

	void BuildDefaultLayout();

	void Bind();
	void Unbind();
	/** 현재 플레이어가 조종하는 병사의 무기를 따라간다. */
	void BindEquipment();

	void HandleCatalogChanged(AWDGameState* InGameState);
	void HandlePhaseChanged(AWDGameState* InGameState);
	void HandleMoneyChanged(AWDPlayerState* InPlayerState);
	void HandleWeaponsChanged();
	void HandleArmorChanged(const FOnAttributeChangeData& Data);
	void HandleArmorPurchaseChanged(AWDPlayerState* InPlayerState);
	void HandleAgentsChanged(AWDGameState* InGameState);
	void HandleAbilityAmmoChanged(AWDWeapon* Weapon);
	/** 병사의 능력 무기 충전 변화를 따라간다. 무기가 바뀔 때마다 다시 묶는다. */
	void BindAbilityWeapons();
	void UnbindAbilityWeapons();

	/** 카탈로그가 현재 목록과 다르면 슬롯마다 무기 버튼 행을 만든다. */
	void RebuildButtons();
	/** 든 것을 표시하고 나머지는 잔액에 맞춰 가격을 표시한다. */
	void Refresh();

	/** 병사가 그 슬롯에 든 무기가 WeaponClass면 그 무기. */
	const AWDWeapon* FindCarried(TSubclassOf<AWDWeapon> WeaponClass) const;
	void BuyWeapon(TSubclassOf<AWDWeapon> WeaponClass);
	/** 든 WeaponClass가 이번 구매 단계에 산 것이면 되판다. */
	void SellWeapon(TSubclassOf<AWDWeapon> WeaponClass);
	/** 카탈로그의 Armors[Index]를 구매한다. */
	void BuyArmor(int32 Index);
	/** Armors[Index]가 이번 구매 단계에 산 방어구면 되판다. */
	void SellArmor(int32 Index);
	void BuyAbility(EWDWeaponSlot AbilitySlot);
	/** 이번 구매 단계에 산 AbilitySlot 충전을 1회 되판다. */
	void SellAbility(EWDWeaponSlot AbilitySlot);
	/** 요원의 살 수 있는 능력마다 버튼을 둔 행. */
	void BuildAbilityRow();

	bool IsBuyOpen() const;
	UWDBuyButtonWidget* MakeButton(UPanelWidget& Parent, const FText& Label, const FText& Detail, float Width, const TSoftObjectPtr<UTexture2D>& Icon, const FVector2D& IconSize);

	TWeakObjectPtr<AWDGameState> GameState;
	TWeakObjectPtr<AWDPlayerState> PlayerState;
	TWeakObjectPtr<AWDPlayerController> Controller;
	TWeakObjectPtr<UWDEquipmentComponent> Equipment;
	TWeakObjectPtr<const UWDWeaponCatalog> ListedCatalog;
	TWeakObjectPtr<const UWDAgentDefinition> ListedAgent;
	TArray<TWeakObjectPtr<AWDWeapon>> AbilityWeapons;

	TWeakObjectPtr<UAbilitySystemComponent> AbilitySystem;
	FDelegateHandle ArmorHandle;

	TArray<FWeaponButton> WeaponButtons;
	/** 카탈로그 방어구마다 하나, 인덱스 순. */
	TArray<TWeakObjectPtr<UWDBuyButtonWidget>> ArmorButtons;
	TArray<FAbilityButton> AbilityButtons;
	bool bBound = false;
};

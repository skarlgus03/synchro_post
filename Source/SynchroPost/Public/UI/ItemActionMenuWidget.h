#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "ItemActionMenuWidget.generated.h"

class UButton;
class UPanelWidget;
class UItemDataAsset;
class UItemDetailWidget;
class UUnitSlotTabWidget;
class ASPPlayerState;
class AUnit;

DECLARE_MULTICAST_DELEGATE(FOnItemMenuButtonClicked);
DECLARE_MULTICAST_DELEGATE_OneParam(FOnItemMenuGiveTargetChosen, int32 /*ToUnitSlotIndex*/);
DECLARE_MULTICAST_DELEGATE(FOnItemMenuLayoutChanged);

// 넘기기 메뉴의 받을 슬롯 한 줄
struct FItemGiveTarget
{
	int32 UnitSlotIndex = INDEX_NONE;
	TWeakObjectPtr<AUnit> Unit;
	TWeakObjectPtr<const ASPPlayerState> OwnerPlayerState;
	bool bIsMine = false;
};

/**
 * 아이템 칸을 좌클릭하면 뜨는 메뉴 (WBP_ItemActionMenu의 부모). 3-4.
 * 위: 정보 카드(ItemDetail_Card). 아래: 장착 또는 해제 / 넘기기. 넘기기를 누르면 받을 슬롯 목록으로 바뀐다.
 * 버튼이 눌렸다는 것만 알린다. 무엇을 요청할지, 어디에 띄울지는 UEquipmentWindowWidget이 정한다.
 * 그래서 배치(버튼 순서, 카드 위치)는 WBP만 고치면 된다.
 */
UCLASS()
class SYNCHROPOST_API UItemActionMenuWidget : public UUserWidget
{
	GENERATED_BODY()

	// ========================================== EVENTS ==========================================
public:
	FOnItemMenuButtonClicked OnEquipClickedEvent;
	FOnItemMenuButtonClicked OnUnequipClickedEvent;
	FOnItemMenuButtonClicked OnCloseClickedEvent;
	FOnItemMenuGiveTargetChosen OnGiveTargetChosenEvent;

	// 보이는 것이 바뀌어 크기가 달라질 수 있을 때 (버튼 목록 ↔ 받을 슬롯 목록, 받을 슬롯 수).
	// 띄운 쪽이 화면 안으로 다시 맞춘다 (3-4 리뷰)
	FOnItemMenuLayoutChanged OnLayoutChangedEvent;

	// ========================================= FUNCTIONS ========================================
public:
	// 보여 줄 내용을 맞춘다. 지금 화면(버튼 목록 / 받을 슬롯 목록)은 그대로 둔다 → 열린 채 다시 그려도 안전.
	// bIsEquipped: 장비 칸의 아이템이면 해제, 아니면 장착 버튼. bCanChange가 false면 버튼은 잠기고 정보만 보인다
	void SetMenu(const UItemDataAsset* ItemData, const UItemDataAsset* ComparedItemData, bool bIsEquipped, bool bCanChange, const TArray<FItemGiveTarget>& GiveTargets);

	// 버튼 목록 화면으로 (새 아이템으로 열 때)
	void ShowActions();

protected:
	virtual void NativeOnInitialized() override;

	// 메뉴 안의 빈 곳을 눌러도 창까지 올라가 메뉴가 닫히지 않게 막는다
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

	// 화면이 바뀔 때 (버튼 목록 ↔ 받을 슬롯 목록). 패널 표시는 C++이 하고, 애니메이션 등은 여기서
	UFUNCTION(BlueprintImplementableEvent, Category = "Item")
	void BP_OnMenuModeChanged(bool bIsGiveTargetShown);

private:
	UFUNCTION()
	void HandleEquipClicked();

	UFUNCTION()
	void HandleUnequipClicked();

	UFUNCTION()
	void HandleGiveClicked();

	UFUNCTION()
	void HandleBackClicked();

	UFUNCTION()
	void HandleCloseClicked();

	void HandleGiveTargetClicked(int32 ToUnitSlotIndex);

	void SetIsChoosingGiveTarget(bool bValue);
	void RefreshGiveTargets();

	// ======================================== PROPERTIES ========================================
protected:
	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UItemDetailWidget> ItemDetail_Card;

	// 장착·해제·넘기기 버튼을 담은 상자. 받을 슬롯을 고르는 동안 숨긴다
	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UPanelWidget> Panel_Actions;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UButton> Button_Equip;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UButton> Button_Unequip;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UButton> Button_Give;

	// 받을 슬롯 목록. 이 상자의 자식은 C++이 다시 만든다 → 다른 위젯을 넣지 않는다
	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UPanelWidget> Panel_GiveTargets;

	// 받을 슬롯 목록에서 버튼 목록으로. 받을 슬롯을 고르는 동안만 보인다
	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UButton> Button_Back;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UButton> Button_Close;

	// 받을 슬롯 한 줄. 장비 창의 슬롯 탭(WBP_UnitSlotTab)을 그대로 써도 된다
	UPROPERTY(EditDefaultsOnly, Category = "Item")
	TSubclassOf<UUnitSlotTabWidget> GiveTargetClass;

private:
	TArray<FItemGiveTarget> GiveTargets;
	bool bIsChoosingGiveTarget = false;
	bool bMenuCanChange = false;
};

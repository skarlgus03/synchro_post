#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "GameplayTagContainer.h"
#include "ItemCellWidget.generated.h"

class UButton;
class UTextBlock;
class UItemBase;
class UItemDataAsset;
class UItemCellWidget;

DECLARE_MULTICAST_DELEGATE_OneParam(FOnItemCellClicked, UItemCellWidget* /*Cell*/);

/**
 * 장비 창의 아이템 칸 하나 (WBP_ItemCell의 부모). 장비 칸과 인벤토리 칸이 같이 쓴다.
 * 보여 주기와 클릭 전달만 한다. 누르면 무엇을 할지는 UEquipmentWindowWidget이 정한다.
 * 좌클릭은 Button_Item, 우클릭은 이 위젯이 받는다 (버튼은 왼쪽만 처리하고 나머지는 부모로 넘긴다, 엔진 SButton::OnMouseButtonDown).
 */
UCLASS()
class SYNCHROPOST_API UItemCellWidget : public UUserWidget
{
	GENERATED_BODY()

	// ========================================== EVENTS ==========================================
public:
	FOnItemCellClicked OnItemCellClickedEvent;

	// 아이템이 있는 칸을 우클릭했을 때 (3-4: 바로 장착·해제). 빈칸은 알리지 않는다
	FOnItemCellClicked OnItemCellRightClickedEvent;

	// ========================================= FUNCTIONS ========================================
public:
	// 장비 칸: EquipmentTag·EquipSlotIndex가 칸 위치다. 인벤토리 칸: EquipSlotIndex = INDEX_NONE.
	// Item이 없으면 빈칸이고 EmptyLabel(부위 이름)을 보인다
	void SetCell(UItemBase* InItem, FGameplayTag InEquipmentTag, int32 InEquipSlotIndex, const FText& EmptyLabel, bool bIsCellEnabled, bool bIsHighlighted);

	UItemBase* GetItem() const { return Item.Get(); }
	FGameplayTag GetEquipmentTag() const { return EquipmentTag; }
	int32 GetEquipSlotIndex() const { return EquipSlotIndex; }
	bool IsEquipmentCell() const { return EquipSlotIndex != INDEX_NONE; }

protected:
	virtual void NativeOnInitialized() override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

	// 아이콘·등급 색·강조 테두리. 보여 줄 값이 바뀔 때만 불린다. ItemData가 nullptr이면 빈칸
	UFUNCTION(BlueprintImplementableEvent, Category = "Item")
	void BP_OnCellSet(UItemDataAsset* ItemData, bool bIsHighlighted);

private:
	UFUNCTION()
	void HandleClicked();

	// ======================================== PROPERTIES ========================================
protected:
	UPROPERTY(BlueprintReadOnly, meta = (BindWidget))
	TObjectPtr<UButton> Button_Item;

	// 아이템 이름. 빈칸이면 부위 이름
	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> TextBlock_ItemName;

private:
	TWeakObjectPtr<UItemBase> Item;
	FGameplayTag EquipmentTag;
	int32 EquipSlotIndex = INDEX_NONE;

	// BP 이벤트를 바뀔 때만 부르려고 기억한다
	TWeakObjectPtr<const UItemDataAsset> ShownItemData;
	bool bShownIsHighlighted = false;
	bool bHasShown = false;
};

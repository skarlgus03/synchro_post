#include "UI/ItemCellWidget.h"

#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Item/ItemBase.h"
#include "Item/ItemDataAsset.h"

void UItemCellWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	if (Button_Item)
	{
		Button_Item->OnClicked.AddDynamic(this, &UItemCellWidget::HandleClicked);
	}
}

void UItemCellWidget::SetCell(UItemBase* InItem, FGameplayTag InEquipmentTag, int32 InEquipSlotIndex, const FText& EmptyLabel, bool bIsCellEnabled, bool bIsHighlighted)
{
	Item = InItem;
	EquipmentTag = InEquipmentTag;
	EquipSlotIndex = InEquipSlotIndex;

	const UItemDataAsset* ItemData = InItem ? InItem->GetItemDataAsset() : nullptr;

	if (Button_Item)
	{
		// 설명은 툴팁이 아니라 클릭하면 뜨는 정보 카드에 보인다 (3-4 TL 결정)
		Button_Item->SetIsEnabled(bIsCellEnabled);
	}
	if (TextBlock_ItemName)
	{
		TextBlock_ItemName->SetText(ItemData ? ItemData->ItemName : EmptyLabel);
	}

	if (bHasShown == false || ShownItemData.Get() != ItemData || bShownIsHighlighted != bIsHighlighted)
	{
		bHasShown = true;
		ShownItemData = ItemData;
		bShownIsHighlighted = bIsHighlighted;
		BP_OnCellSet(const_cast<UItemDataAsset*>(ItemData), bIsHighlighted);
	}
}

FReply UItemCellWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (InMouseEvent.GetEffectingButton() == EKeys::RightMouseButton && Item.IsValid())
	{
		OnItemCellRightClickedEvent.Broadcast(this);
		return FReply::Handled();
	}
	return Super::NativeOnMouseButtonDown(InGeometry, InMouseEvent);
}

void UItemCellWidget::HandleClicked()
{
	OnItemCellClickedEvent.Broadcast(this);
}

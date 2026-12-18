#include "UI/ItemActionMenuWidget.h"

#include "Components/Button.h"
#include "Components/PanelWidget.h"
#include "Framework/SPPlayerState.h"
#include "UI/ItemDetailWidget.h"
#include "UI/UnitSlotTabWidget.h"
#include "Unit/Unit.h"

namespace ItemActionMenuWidgetPrivate
{
	void SetWidgetShown(UWidget* Widget, bool bShow)
	{
		if (Widget)
		{
			Widget->SetVisibility(bShow ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
		}
	}
}

void UItemActionMenuWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	if (Button_Equip)
	{
		Button_Equip->OnClicked.AddDynamic(this, &UItemActionMenuWidget::HandleEquipClicked);
	}
	if (Button_Unequip)
	{
		Button_Unequip->OnClicked.AddDynamic(this, &UItemActionMenuWidget::HandleUnequipClicked);
	}
	if (Button_Give)
	{
		Button_Give->OnClicked.AddDynamic(this, &UItemActionMenuWidget::HandleGiveClicked);
	}
	if (Button_Back)
	{
		Button_Back->OnClicked.AddDynamic(this, &UItemActionMenuWidget::HandleBackClicked);
	}
	if (Button_Close)
	{
		Button_Close->OnClicked.AddDynamic(this, &UItemActionMenuWidget::HandleCloseClicked);
	}
	SetIsChoosingGiveTarget(false);
}

FReply UItemActionMenuWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	Super::NativeOnMouseButtonDown(InGeometry, InMouseEvent);
	return FReply::Handled();
}

void UItemActionMenuWidget::SetMenu(const UItemDataAsset* ItemData, const UItemDataAsset* ComparedItemData, bool bIsEquipped, bool bCanChange, const TArray<FItemGiveTarget>& InGiveTargets)
{
	GiveTargets = InGiveTargets;
	bMenuCanChange = bCanChange;

	if (ItemDetail_Card)
	{
		ItemDetail_Card->SetItem(ItemData, ComparedItemData);
	}

	ItemActionMenuWidgetPrivate::SetWidgetShown(Button_Equip, bIsEquipped == false);
	ItemActionMenuWidgetPrivate::SetWidgetShown(Button_Unequip, bIsEquipped);
	if (Button_Equip)
	{
		Button_Equip->SetIsEnabled(bCanChange);
	}
	if (Button_Unequip)
	{
		Button_Unequip->SetIsEnabled(bCanChange);
	}
	if (Button_Give)
	{
		Button_Give->SetIsEnabled(bCanChange && GiveTargets.IsEmpty() == false);
	}

	// 고르는 사이에 못 바꾸게 됐으면 (전투 시작, 추첨, 담당자 바뀜) 버튼 목록으로 돌아간다
	if (bIsChoosingGiveTarget && (bCanChange == false || GiveTargets.IsEmpty()))
	{
		SetIsChoosingGiveTarget(false);
	}
	RefreshGiveTargets();
}

void UItemActionMenuWidget::ShowActions()
{
	SetIsChoosingGiveTarget(false);
}

void UItemActionMenuWidget::HandleEquipClicked()
{
	OnEquipClickedEvent.Broadcast();
}

void UItemActionMenuWidget::HandleUnequipClicked()
{
	OnUnequipClickedEvent.Broadcast();
}

void UItemActionMenuWidget::HandleGiveClicked()
{
	if (bMenuCanChange && GiveTargets.IsEmpty() == false)
	{
		SetIsChoosingGiveTarget(true);
	}
}

void UItemActionMenuWidget::HandleBackClicked()
{
	SetIsChoosingGiveTarget(false);
}

void UItemActionMenuWidget::HandleCloseClicked()
{
	OnCloseClickedEvent.Broadcast();
}

void UItemActionMenuWidget::HandleGiveTargetClicked(int32 ToUnitSlotIndex)
{
	OnGiveTargetChosenEvent.Broadcast(ToUnitSlotIndex);
}

void UItemActionMenuWidget::SetIsChoosingGiveTarget(bool bValue)
{
	const bool bChanged = bIsChoosingGiveTarget != bValue;
	bIsChoosingGiveTarget = bValue;

	ItemActionMenuWidgetPrivate::SetWidgetShown(Panel_Actions, bValue == false);
	ItemActionMenuWidgetPrivate::SetWidgetShown(Panel_GiveTargets, bValue);
	ItemActionMenuWidgetPrivate::SetWidgetShown(Button_Back, bValue);

	if (bChanged)
	{
		BP_OnMenuModeChanged(bValue);
		OnLayoutChangedEvent.Broadcast();
	}
}

void UItemActionMenuWidget::RefreshGiveTargets()
{
	if (Panel_GiveTargets == nullptr || GiveTargetClass == nullptr)
	{
		return;
	}
	const int32 OldRowCount = Panel_GiveTargets->GetChildrenCount();

	while (Panel_GiveTargets->GetChildrenCount() < GiveTargets.Num())
	{
		UUnitSlotTabWidget* TargetRow = CreateWidget<UUnitSlotTabWidget>(this, GiveTargetClass);
		TargetRow->OnUnitSlotTabClickedEvent.AddUObject(this, &UItemActionMenuWidget::HandleGiveTargetClicked);
		Panel_GiveTargets->AddChild(TargetRow);
	}
	while (Panel_GiveTargets->GetChildrenCount() > GiveTargets.Num())
	{
		Panel_GiveTargets->RemoveChildAt(Panel_GiveTargets->GetChildrenCount() - 1);
	}

	for (int32 ChildIndex = 0; ChildIndex < GiveTargets.Num(); ++ChildIndex)
	{
		if (UUnitSlotTabWidget* TargetRow = Cast<UUnitSlotTabWidget>(Panel_GiveTargets->GetChildAt(ChildIndex)))
		{
			const FItemGiveTarget& Target = GiveTargets[ChildIndex];
			TargetRow->SetTab(Target.UnitSlotIndex, Target.Unit.Get(), Target.OwnerPlayerState.Get(), Target.bIsMine, false);
		}
	}
	if (OldRowCount != GiveTargets.Num())
	{
		OnLayoutChangedEvent.Broadcast();
	}
}

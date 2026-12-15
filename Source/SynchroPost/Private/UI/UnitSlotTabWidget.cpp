#include "UI/UnitSlotTabWidget.h"

#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "UI/PlayerMarkerWidget.h"
#include "Unit/Unit.h"
#include "Unit/UnitDataAsset.h"

void UUnitSlotTabWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	if (Button_Tab)
	{
		Button_Tab->OnClicked.AddDynamic(this, &UUnitSlotTabWidget::HandleClicked);
	}
}

void UUnitSlotTabWidget::SetTab(int32 InUnitSlotIndex, AUnit* Unit, const ASPPlayerState* OwnerPlayerState, bool bIsMine, bool bIsSelected)
{
	UnitSlotIndex = InUnitSlotIndex;

	if (TextBlock_UnitName)
	{
		const UUnitDataAsset* UnitData = Unit ? Unit->GetUnitData() : nullptr;
		TextBlock_UnitName->SetText(UnitData ? UnitData->UnitName : FText::GetEmpty());
	}
	if (PlayerMarker_Owner)
	{
		PlayerMarker_Owner->SetPlayer(OwnerPlayerState);
	}

	if (bHasShown == false || ShownUnit.Get() != Unit || bShownIsMine != bIsMine || bShownIsSelected != bIsSelected)
	{
		bHasShown = true;
		ShownUnit = Unit;
		bShownIsMine = bIsMine;
		bShownIsSelected = bIsSelected;
		BP_OnTabSet(Unit, bIsMine, bIsSelected);
	}
}

void UUnitSlotTabWidget::HandleClicked()
{
	OnUnitSlotTabClickedEvent.Broadcast(UnitSlotIndex);
}

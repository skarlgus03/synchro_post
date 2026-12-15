#include "UI/RewardSlotButtonWidget.h"

#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "UI/PlayerMarkerWidget.h"
#include "Unit/Unit.h"
#include "Unit/UnitDataAsset.h"

void URewardSlotButtonWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	if (Button_Claim)
	{
		Button_Claim->OnPressed.AddDynamic(this, &URewardSlotButtonWidget::HandlePressed);
		Button_Claim->OnClicked.AddDynamic(this, &URewardSlotButtonWidget::HandleClicked);
	}
}

void URewardSlotButtonWidget::SetSlot(int32 InUnitSlotIndex, AUnit* Unit, const ASPPlayerState* OwnerPlayerState, bool bIsMine, bool bIsClaimable)
{
	UnitSlotIndex = InUnitSlotIndex;

	if (Button_Claim)
	{
		Button_Claim->SetIsEnabled(bIsClaimable);
	}
	if (PlayerMarker_Owner)
	{
		PlayerMarker_Owner->SetPlayer(OwnerPlayerState);
	}
	if (TextBlock_SlotNumber)
	{
		TextBlock_SlotNumber->SetText(FText::Format(NSLOCTEXT("Reward", "SlotNumber", "슬롯 {0}"), UnitSlotIndex + 1));
	}
	if (TextBlock_UnitName)
	{
		const UUnitDataAsset* UnitData = Unit ? Unit->GetUnitData() : nullptr;
		TextBlock_UnitName->SetText(UnitData ? UnitData->UnitName : FText::GetEmpty());
	}

	if (bHasShown == false || ShownUnit.Get() != Unit || bShownIsMine != bIsMine)
	{
		bHasShown = true;
		ShownUnit = Unit;
		bShownIsMine = bIsMine;
		BP_OnSlotSet(Unit, bIsMine);
	}
}

void URewardSlotButtonWidget::HandlePressed()
{
	OnRewardSlotPressedEvent.Broadcast(UnitSlotIndex);
}

void URewardSlotButtonWidget::HandleClicked()
{
	OnRewardSlotClickedEvent.Broadcast(UnitSlotIndex);
}

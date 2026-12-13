#include "Item/ItemBase.h"

#include "Net/UnrealNetwork.h"
#include "Slot/UnitSlotComponent.h"
#include "SynchroPost.h"

void UItemBase::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME_CONDITION(UItemBase, ItemData, COND_InitialOnly);
	DOREPLIFETIME(UItemBase, UpgradeLevel);
}

void UItemBase::OnRep_ItemData()
{
	// 장비 목록의 OnRep이 먼저 와서 DA 없이 보정을 계산했을 수 있다
	if (UUnitSlotComponent* SlotComponent = GetTypedOuter<UUnitSlotComponent>())
	{
		SlotComponent->NotifyItemDataReplicated(this);
	}
}

void UItemBase::OnEquipped_Implementation(UUnitSlot* Slot, AUnit* TargetUnit)
{
	OwnerSlot = Slot;
	EquippedUnit = TargetUnit;
}

void UItemBase::OnUnequipped_Implementation()
{
	OwnerSlot = nullptr;
	EquippedUnit = nullptr;
}

TArray<FStatModifierEntry> UItemBase::GetStatModifierEntries() const
{
	TArray<FStatModifierEntry> Entries;

	if (ItemData)
	{
		for (const FStatModifier& Modifier : ItemData->ItemStatModifiers)
		{
			FStatModifierEntry Entry;
			Entry.StatModifier = Modifier;
			Entry.Source = const_cast<UItemBase*>(this);
			Entries.Add(Entry);
		}
		return Entries;
	}

	return Entries;
}

void UItemBase::InitializeItem(UItemDataAsset* NewItemData)
{
	if (NewItemData == nullptr)
	{
		UE_LOG(LogSP, Warning, TEXT("[Item] InitializeItem: DA가 없다 | Item=%s"), *GetName());
		return;
	}
	ItemData = NewItemData;
}

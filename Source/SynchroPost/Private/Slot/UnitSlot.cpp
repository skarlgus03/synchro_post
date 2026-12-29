
#include "Slot/UnitSlot.h"
#include "Unit/Unit.h"
#include "Item/ItemDataAsset.h"
#include "Engine/ActorChannel.h"
#include "Net/UnrealNetwork.h"
#include "Item/ItemBase.h"
#include "Unit/StatComponent.h"
#include "Unit/SkillComponent.h"
#include "Skill/SkillUpgradeDataAsset.h"
#include "Skill/SkillUpgradeMerge.h"
#include "Slot/UnitSlotComponent.h"
#include "SynchroPost.h"

UUnitSlot::UUnitSlot()
{

}

EEquipItemResult UUnitSlot::S_EquipItem(UItemBase* Item, int32 EquipSlotIndex)
{
	if (HasAuthorityFromOuter() == false)
	{
		return EEquipItemResult::NotAuthority;
	}
	if (Item == nullptr || Item->GetItemDataAsset() == nullptr)
	{
		UE_LOG(LogSP, Warning, TEXT("[Item] 장착 거부: 아이템이나 DA가 없다 | Slot=%s"), *GetName());
		return EEquipItemResult::InvalidItem;
	}
	if (IsInInventory(Item) == false)
	{
		UE_LOG(LogSP, Warning, TEXT("[Item] 장착 거부: 이 슬롯 인벤토리에 없다 | Slot=%s Item=%s"), *GetName(), *Item->GetName());
		return EEquipItemResult::NotInInventory;
	}

	const EEquipItemResult CheckResult = CanEquipAt(Item, EquipSlotIndex);
	if (CheckResult != EEquipItemResult::Success)
	{
		UE_LOG(LogSP, Warning, TEXT("[Item] 장착 거부: %s | Slot=%s Item=%s Index=%d"),
			*UEnum::GetValueAsString(CheckResult), *GetName(), *Item->GetName(), EquipSlotIndex);
		return CheckResult;
	}

	const FGameplayTag EquipmentTag = Item->GetItemDataAsset()->EquipmentTag;
	UItemBase* ReplacedItem = GetEquippedItemByTag(EquipmentTag, EquipSlotIndex);
	if (ReplacedItem)
	{
		EquippedItem.RemoveItem(EquipmentTag, EquipSlotIndex);
		ReplacedItem->OnUnequipped();
		SlotInventory.AddItem(ReplacedItem);
	}

	SlotInventory.RemoveItem(Item);
	EquippedItem.AddItem(EquipmentTag, Item, EquipSlotIndex);
	Item->OnEquipped(this, CurrentUnit);

	UE_LOG(LogSP, Log, TEXT("[Item] 장착 | Slot=%s Item=%s %s[%d] 교체=%s"),
		*GetName(), *Item->GetName(), *EquipmentTag.ToString(), EquipSlotIndex, *GetNameSafe(ReplacedItem));

	RefreshEquipmentStatModifiers();
	BroadcastItemsChanged();
	return EEquipItemResult::Success;
}

EEquipItemResult UUnitSlot::S_EquipItemToEmptySlot(UItemBase* Item)
{
	if (HasAuthorityFromOuter() == false)
	{
		return EEquipItemResult::NotAuthority;
	}
	if (Item == nullptr || Item->GetItemDataAsset() == nullptr)
	{
		return EEquipItemResult::InvalidItem;
	}

	const FGameplayTag EquipmentTag = Item->GetItemDataAsset()->EquipmentTag;
	const int32 SlotCount = GetEquipmentSlotCount(EquipmentTag);
	if (SlotCount == 0)
	{
		return S_EquipItem(Item, 0);	// 거부 로그는 S_EquipItem이 남긴다
	}

	for (int32 EquipSlotIndex = 0; EquipSlotIndex < SlotCount; ++EquipSlotIndex)
	{
		if (GetEquippedItemByTag(EquipmentTag, EquipSlotIndex) == nullptr)
		{
			return S_EquipItem(Item, EquipSlotIndex);
		}
	}

	UE_LOG(LogSP, Log, TEXT("[Item] 빈칸 없음, 인벤토리에 둔다 | Slot=%s Item=%s"), *GetName(), *Item->GetName());
	return EEquipItemResult::NoEmptySlot;
}

EEquipItemResult UUnitSlot::S_UnequipItem(FGameplayTag EquipmentTag, int32 EquipSlotIndex)
{
	if (HasAuthorityFromOuter() == false)
	{
		return EEquipItemResult::NotAuthority;
	}

	UItemBase* ItemToUnequip = GetEquippedItemByTag(EquipmentTag, EquipSlotIndex);
	if (ItemToUnequip == nullptr)
	{
		UE_LOG(LogSP, Warning, TEXT("[Item] 해제 거부: 빈칸 | Slot=%s %s[%d]"), *GetName(), *EquipmentTag.ToString(), EquipSlotIndex);
		return EEquipItemResult::NotEquipped;
	}

	EquippedItem.RemoveItem(EquipmentTag, EquipSlotIndex);
	ItemToUnequip->OnUnequipped();
	SlotInventory.AddItem(ItemToUnequip);

	UE_LOG(LogSP, Log, TEXT("[Item] 해제 | Slot=%s Item=%s %s[%d]"), *GetName(), *ItemToUnequip->GetName(), *EquipmentTag.ToString(), EquipSlotIndex);

	RefreshEquipmentStatModifiers();
	BroadcastItemsChanged();
	return EEquipItemResult::Success;
}

void UUnitSlot::S_AddItemToInventory(UItemBase* NewItem)
{
	if (HasAuthorityFromOuter() == false || NewItem == nullptr)
	{
		return;
	}
	if (ContainsItem(NewItem))
	{
		UE_LOG(LogSP, Warning, TEXT("[Item] 인벤토리 추가 거부: 이미 있다 | Slot=%s Item=%s"), *GetName(), *NewItem->GetName());
		return;
	}
	SlotInventory.AddItem(NewItem);
	BroadcastItemsChanged();
}

void UUnitSlot::S_RemoveItem(UItemBase* Item)
{
	if (HasAuthorityFromOuter() == false || Item == nullptr)
	{
		return;
	}

	for (const FEquippedItemEntry& Entry : EquippedItem.Entries)
	{
		if (Entry.Item == Item)
		{
			const FGameplayTag EquipmentTag = Entry.SlotTag;
			const int32 EquipSlotIndex = Entry.SlotIndex;
			EquippedItem.RemoveItem(EquipmentTag, EquipSlotIndex);
			Item->OnUnequipped();
			RefreshEquipmentStatModifiers();
			BroadcastItemsChanged();
			return;
		}
	}
	SlotInventory.RemoveItem(Item);
	BroadcastItemsChanged();
}

bool UUnitSlot::ContainsItem(const UItemBase* Item) const
{
	if (Item == nullptr)
	{
		return false;
	}
	if (IsInInventory(Item))
	{
		return true;
	}
	for (const FEquippedItemEntry& Entry : EquippedItem.Entries)
	{
		if (Entry.Item == Item)
		{
			return true;
		}
	}
	return false;
}

bool UUnitSlot::IsInInventory(const UItemBase* Item) const
{
	if (Item == nullptr)
	{
		return false;
	}
	for (const FInventoryEntry& Entry : SlotInventory.Entries)
	{
		if (Entry.Item == Item)
		{
			return true;
		}
	}
	return false;
}

EEquipItemResult UUnitSlot::CanEquipAt(const UItemBase* Item, int32 EquipSlotIndex) const
{
	const UItemDataAsset* ItemData = Item ? Item->GetItemDataAsset() : nullptr;
	if (ItemData == nullptr)
	{
		return EEquipItemResult::InvalidItem;
	}

	const int32 SlotCount = GetEquipmentSlotCount(ItemData->EquipmentTag);
	if (SlotCount == 0)
	{
		return EEquipItemResult::NoSlotForTag;
	}
	if (EquipSlotIndex < 0 || EquipSlotIndex >= SlotCount)
	{
		return EEquipItemResult::SlotIndexOutOfRange;
	}

	if (ItemData->UniqueTags.IsEmpty() == false)
	{
		for (const FEquippedItemEntry& Entry : EquippedItem.Entries)
		{
			// 교체될 장비는 빼고 본다 → 같은 계열 상위 장비로 갈아낄 수 있다
			const bool bWillBeReplaced = Entry.SlotTag == ItemData->EquipmentTag && Entry.SlotIndex == EquipSlotIndex;
			if (bWillBeReplaced || Entry.Item == nullptr || Entry.Item == Item || Entry.Item->GetItemDataAsset() == nullptr)
			{
				continue;
			}
			if (Entry.Item->GetItemDataAsset()->UniqueTags.HasAnyExact(ItemData->UniqueTags))
			{
				return EEquipItemResult::UniqueTagConflict;
			}
		}
	}

	return EEquipItemResult::Success;
}

int32 UUnitSlot::GetEquipmentSlotCount(const FGameplayTag& EquipmentTag) const
{
	const UUnitSlotComponent* SlotComponent = GetTypedOuter<UUnitSlotComponent>();
	return SlotComponent ? SlotComponent->GetEquipmentSlotCount(EquipmentTag) : 0;
}

void UUnitSlot::SetUnit(AUnit* NewUnit)
{
	if (HasAuthorityFromOuter() == false)
	{
		UE_LOG(LogTemp, Warning, TEXT("SetUnit called on non-authority object"));
		return;
	}
	if (NewUnit == nullptr)
	{
		UE_LOG(LogTemp, Warning, TEXT("SetUnit called with null NewUnit"));
		return;
	}
	if (CurrentUnit == NewUnit)
	{
		UE_LOG(LogTemp, Warning, TEXT("SetUnit called with the same unit: %s"), *NewUnit->GetName());
		return;
	}

	// 슬롯의 장비는 슬롯에 남는다. 떠나는 유닛에게서는 보정을 걷는다
	if (CurrentUnit && CurrentUnit->GetStatComponent())
	{
		CurrentUnit->GetStatComponent()->SetSlotModifiers(TArray<FStatModifierEntry>());
	}
	if (CurrentUnit && CurrentUnit->GetSkillComponent())
	{
		CurrentUnit->GetSkillComponent()->SetSkillUpgrades({});
	}
	if (CurrentUnit && CurrentUnit->GetUnitData() != NewUnit->GetUnitData())
	{
		SkillUpgrades.Reset();
	}

	CurrentUnit = NewUnit;
	OnRep_CurrentUnit();
}

bool UUnitSlot::S_AddSkillUpgrade(const USkillUpgradeDataAsset* Upgrade)
{
	if (HasAuthorityFromOuter() == false)
	{
		return false;
	}
	if (Upgrade == nullptr || Upgrade->TargetSkill == nullptr)
	{
		UE_LOG(LogSP, Warning, TEXT("[Upgrade] 추가 거부: DA나 대상 스킬이 없다 | Slot=%s 업그레이드=%s"), *GetName(), *GetNameSafe(Upgrade));
		return false;
	}

	for (const USkillUpgradeDataAsset* Existing : SkillUpgrades)
	{
		if (Existing != nullptr && SkillUpgradeMerge::FindConflict(*Existing, *Upgrade) == ESkillUpgradeConflict::Rules)
		{
			UE_LOG(LogSP, Warning, TEXT("[Upgrade] 규칙이 충돌하는 업그레이드 → 뒤에 있는 것을 쓴다 | Slot=%s 앞=%s 뒤=%s"),
				*GetName(), *GetNameSafe(Existing), *GetNameSafe(Upgrade));
		}
	}
	SkillUpgrades.Add(Upgrade);
	OnRep_SkillUpgrades();
	return true;
}

void UUnitSlot::S_ClearSkillUpgrades()
{
	if (HasAuthorityFromOuter() == false)
	{
		return;
	}
	SkillUpgrades.Reset();
	OnRep_SkillUpgrades();
}

void UUnitSlot::PushSkillUpgradesToSkillComponent()
{
	if (CurrentUnit != nullptr && CurrentUnit->GetSkillComponent() != nullptr)
	{
		CurrentUnit->GetSkillComponent()->SetSkillUpgrades(CollectSkillUpgrades());
	}
}

void UUnitSlot::RefreshEquipmentStatModifiers()
{
	EquipmentStatModifiers.Reset();

	for (const FEquippedItemEntry& Entry : EquippedItem.Entries)
	{
		if (Entry.Item)
		{
			EquipmentStatModifiers.Append(Entry.Item->GetStatModifierEntries());
		}
	}

	PushStatModifiersToStatComponent();
}

void UUnitSlot::PushStatModifiersToStatComponent()
{
	if (CurrentUnit == nullptr)
	{
		return;
	}
	if (CurrentUnit->GetStatComponent() == nullptr)
	{
		UE_LOG(LogSP, Warning, TEXT("[Item] 유닛에 StatComponent가 없다 | Unit=%s"), *CurrentUnit->GetName());
		return;
	}
	TArray<FStatModifierEntry> NewModifiers;
	NewModifiers.Append(SlotBonusStatModifiers);
	NewModifiers.Append(EquipmentStatModifiers);

	CurrentUnit->GetStatComponent()->SetSlotModifiers(NewModifiers);

}

void UUnitSlot::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(UUnitSlot, SlotInventory);
	DOREPLIFETIME(UUnitSlot, EquippedItem);
	DOREPLIFETIME(UUnitSlot, CurrentUnit);
	DOREPLIFETIME(UUnitSlot, SlotGrowthData);
	DOREPLIFETIME(UUnitSlot, SlotEconomyData);
	DOREPLIFETIME(UUnitSlot, OwnerPlayerState);
	DOREPLIFETIME(UUnitSlot, SkillUpgrades);
}

void UUnitSlot::SetOwnerPlayerState(APlayerState* NewOwner)
{
	if (OwnerPlayerState == NewOwner)
	{
		return;
	}
	OwnerPlayerState = NewOwner;
	BroadcastOwnerChanged();
}

void UUnitSlot::OnRep_SlotInventory()
{
	BroadcastItemsChanged();
}

void UUnitSlot::OnRep_EquippedItem()
{
	RefreshEquipmentStatModifiers();
	BroadcastItemsChanged();
}

void UUnitSlot::OnRep_OwnerPlayerState()
{
	BroadcastOwnerChanged();
}

void UUnitSlot::OnRep_CurrentUnit()
{
	if (CurrentUnit)
	{
		CurrentUnit->SetCurrentSlot(this);
	}
	RefreshEquipmentStatModifiers();
	PushSkillUpgradesToSkillComponent();
	BroadcastItemsChanged();
}

void UUnitSlot::OnRep_SkillUpgrades()
{
	PushSkillUpgradesToSkillComponent();
}

bool UUnitSlot::HasAuthorityFromOuter() const
{
	UObject* OuterObj = GetOuter();
	if (OuterObj == nullptr)
	{
		return false;
	}

	if (UActorComponent* OuterComp = Cast<UActorComponent>(OuterObj))
	{
		if (AActor* OwnerActor = OuterComp->GetOwner())
		{
			return OwnerActor->HasAuthority();
		}
	}
	else if (AActor* OuterActor = Cast<AActor>(OuterObj))
	{
		return OuterActor->HasAuthority();
	}
	return false;
}

void UUnitSlot::BroadcastOwnerChanged()
{
	if (UUnitSlotComponent* SlotComp = GetTypedOuter<UUnitSlotComponent>())
	{
		SlotComp->NotifySlotOwnerChanged(this);
	}
	else
	{
		UE_LOG(LogSP, Warning, TEXT("[Slot] %s: Outer에 UnitSlotComponent 없음 — 소유권 변경 알림 불가"), *GetName());
	}
}

void UUnitSlot::BroadcastItemsChanged()
{
	if (UUnitSlotComponent* SlotComp = GetTypedOuter<UUnitSlotComponent>())
	{
		SlotComp->NotifySlotItemsChanged(this);
	}
}

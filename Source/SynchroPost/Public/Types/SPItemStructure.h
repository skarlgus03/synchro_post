
#pragma once

#include "CoreMinimal.h"
#include "Net/Serialization/FastArraySerializer.h"
#include "Item/ItemBase.h"
#include "GameplayTagContainer.h"
#include "SynchroPost.h"
#include "SPItemStructure.generated.h"


struct FInventoryList;
struct FEquippedItemList;

// 부위 하나의 칸 수. UUnitSlotComponent::EquipmentSlotRules에 둔다
USTRUCT(BlueprintType)
struct FEquipmentSlotRule
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Equipment", meta = (Categories = "Item.Equipment"))
	FGameplayTag EquipmentTag;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Equipment", meta = (ClampMin = "1"))
	int32 SlotCount = 1;
};

// 장착·해제·지급 요청의 결과. 3-3 UI가 거부 이유를 보여 줄 때 쓴다
UENUM(BlueprintType)
enum class EEquipItemResult : uint8
{
	Success,
	NotAuthority,
	InvalidItem,
	NotInInventory,
	NoSlotForTag,			// 칸 구성에 없는 부위
	SlotIndexOutOfRange,	// 그 부위의 칸 수를 넘는 번호
	UniqueTagConflict,		// 같은 슬롯에 같은 고유 태그 장비가 이미 있다 (교체될 장비는 빼고 본다)
	NoEmptySlot,			// 바로 장착: 빈칸이 없어 인벤토리에만 넣었다
	NotEquipped,			// 해제: 그 칸이 비어 있다
	// 아래는 클라 요청(3-3)에서만 나온다
	InvalidSlot,			// 그런 유닛 슬롯이 없다
	NotSlotOwner,			// 요청자가 그 슬롯의 담당자가 아니다
	WrongPhase,				// 준비 단계(배치, 노드 선택)가 아니다. 노드 선택에서 추첨이 끝난 뒤도 여기
	// 넘기기(3-4)에서만 나온다
	InvalidTargetSlot,		// 받을 슬롯이 없거나, 보낼 슬롯과 같거나, 유닛이 없다
};

USTRUCT(BlueprintType)
struct FInventoryEntry : public FFastArraySerializerItem
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UItemBase> Item = nullptr;

	// 클라에서 항목이 아이템 객체보다 먼저 올 수 있다 (아이템은 슬롯보다 늦게 등록된 서브오브젝트).
	// 그때 Item은 null이고, 객체가 만들어져 참조가 풀리면 PostReplicatedChange가 다시 불린다 (엔진 FastArraySerializer.h, 미해결 GUID 처리)
	void PostReplicatedAdd(const FFastArraySerializer& InArraySerializer)
	{
		UE_LOG(LogSP, Verbose, TEXT("[Item] (Client) 인벤토리 추가: %s"), Item ? *Item->GetName() : TEXT("아이템 객체 도착 대기"));
	}
	void PostReplicatedChange(const FFastArraySerializer& InArraySerializer)
	{
		UE_LOG(LogSP, Verbose, TEXT("[Item] (Client) 인벤토리 변경: %s"), Item ? *Item->GetName() : TEXT("아이템 객체 도착 대기"));
	}
	void PreReplicatedRemove(const FFastArraySerializer& InArraySerializer)
	{
		UE_LOG(LogSP, Verbose, TEXT("[Item] (Client) 인벤토리 제거: %s"), *GetNameSafe(Item));
	}
}; 

USTRUCT(BlueprintType)
struct FInventoryList : public FFastArraySerializer
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<FInventoryEntry> Entries;

	bool NetDeltaSerialize(FNetDeltaSerializeInfo& DeltaParams) 
	{
		return FFastArraySerializer::FastArrayDeltaSerialize<FInventoryEntry, FInventoryList>(Entries, DeltaParams, *this);
	}

	void AddItem(UItemBase* NewItem)
	{
		if (NewItem)
		{
			FInventoryEntry& NewEntry = Entries.AddDefaulted_GetRef();
			NewEntry.Item = NewItem;
			MarkItemDirty(NewEntry);
		}
	}

	void RemoveItem(UItemBase* Item)
	{
		for (int32 i = 0; i < Entries.Num(); ++i)
		{
			if (Entries[i].Item == Item)
			{
				Entries.RemoveAt(i);
				MarkArrayDirty();
				return;
			}
		}
	}
};

template<>
struct TStructOpsTypeTraits<FInventoryList> : public TStructOpsTypeTraitsBase2<FInventoryList>
{
	enum { WithNetDeltaSerializer = true };
};

USTRUCT(BlueprintType)
struct FEquippedItemEntry : public FFastArraySerializerItem
{
	GENERATED_BODY()

	UPROPERTY()
	FGameplayTag SlotTag;

	UPROPERTY()
	TObjectPtr<UItemBase> Item = nullptr;

	UPROPERTY()
	int32 SlotIndex = 0;

	// 인벤토리 항목과 같다: Item이 null이면 곧 PostReplicatedChange로 채워진다
	void PostReplicatedAdd(const FFastArraySerializer& InArraySerializer)
	{
		UE_LOG(LogSP, Verbose, TEXT("[Item] (Client) 장비 추가: %s[%d] %s"), *SlotTag.ToString(), SlotIndex, Item ? *Item->GetName() : TEXT("아이템 객체 도착 대기"));
	}
	void PostReplicatedChange(const FFastArraySerializer& InArraySerializer)
	{
		UE_LOG(LogSP, Verbose, TEXT("[Item] (Client) 장비 변경: %s[%d] %s"), *SlotTag.ToString(), SlotIndex, Item ? *Item->GetName() : TEXT("아이템 객체 도착 대기"));
	}
	void PreReplicatedRemove(const FFastArraySerializer& InArraySerializer)
	{
		UE_LOG(LogSP, Verbose, TEXT("[Item] (Client) 장비 제거: %s[%d] %s"), *SlotTag.ToString(), SlotIndex, *GetNameSafe(Item));
	}
};

USTRUCT(BlueprintType)
struct FEquippedItemList : public FFastArraySerializer
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<FEquippedItemEntry> Entries;

	bool NetDeltaSerialize(FNetDeltaSerializeInfo& DeltaParams) 
	{
		return FFastArraySerializer::FastArrayDeltaSerialize<FEquippedItemEntry, FEquippedItemList>(Entries, DeltaParams, *this);
	}

	void AddItem(FGameplayTag SlotTag, UItemBase* NewItem, int32 SlotIndex = 0)
	{
		if (NewItem)
		{
			for (FEquippedItemEntry& Entry : Entries)
			{
				if (Entry.SlotTag == SlotTag && Entry.SlotIndex == SlotIndex)
				{
					Entry.Item = NewItem;
					MarkItemDirty(Entry);
					return;
				}
			}

			FEquippedItemEntry& NewEntry = Entries.AddDefaulted_GetRef();
			NewEntry.SlotTag = SlotTag;
			NewEntry.SlotIndex = SlotIndex;
			NewEntry.Item = NewItem;
			MarkItemDirty(NewEntry);
		}
	}

	void RemoveItem(const FGameplayTag& SlotTag , int32 SlotIndex = 0)
	{
		for (int32 i = 0; i < Entries.Num(); ++i)
		{
			if (Entries[i].SlotTag == SlotTag && Entries[i].SlotIndex == SlotIndex)
			{

				Entries[i].Item = nullptr;
				Entries.RemoveAt(i);
				MarkArrayDirty();
				return;
			}
		}
	}

};

template<>
struct TStructOpsTypeTraits<FEquippedItemList> : public TStructOpsTypeTraitsBase2<FEquippedItemList>
{
	enum { WithNetDeltaSerializer = true };
};
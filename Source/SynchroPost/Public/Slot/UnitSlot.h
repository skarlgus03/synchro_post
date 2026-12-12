#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "Types/SynchroPostTypes.h"
#include "Types/SPItemStructure.h"
#include "UnitSlot.generated.h"

class AUnit;
class UItemDataAsset;
class UItemBase;
class UActorChannel;

UCLASS()
class SYNCHROPOST_API UUnitSlot : public UObject
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	UUnitSlot();

	// Replication
	void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	virtual bool IsSupportedForNetworking() const override { return true; }

	// Item Fucntions

	UFUNCTION(BlueprintCallable, Category = "Slot")
	void EquipItemFromInventoryIndex(UItemBase* ItemBase, int32 SlotIndex = 0);

	UFUNCTION(BlueprintCallable, Category = "Slot")
	void EquipItemDirect(UItemBase* ItemBase);

	UFUNCTION(BlueprintCallable, Category = "Slot")
	void UnequipItemToInventory(FGameplayTag SlotTag, int32 SlotIndex = 0);

	UFUNCTION(BlueprintCallable, Category = "Slot")
	void AddItemToInventory(UItemBase* NewItem);

	UFUNCTION(BlueprintCallable, Category = "Slot")
	void SetUnit(AUnit* NewUnit);

	// 장착아이템 리스트를 훑어 스탯 모디파이어를 재계산한다.
	void RefreshEquipmentStatModifiers();

	// 장착 아이템 스탯모디파이어를 스탯 컴포넌트에게 전달한다.
	void PushStatModifiersToStatComponent();

	void SetOwnerPlayerState(APlayerState* NewOwner);

	UItemBase* GetEquippedItemByTag(FGameplayTag SlotTag, int32 SlotIndex = 0) const
	{
		for (const FEquippedItemEntry& Entry : EquippedItem.Entries)
		{
			if (Entry.SlotTag == SlotTag && Entry.SlotIndex == SlotIndex)
			{
				return Entry.Item;
			}
		}
		return nullptr;
	}

	FORCEINLINE AUnit* GetCurrentUnit() const { return CurrentUnit; }
	FORCEINLINE APlayerState* GetOwnerPlayerState() const { return OwnerPlayerState; }

	// 원래 주인의 플레이어 번호. 서버에만 있다. INDEX_NONE = 주인 없음
	int32 GetHomePlayerNumber() const { return HomePlayerNumber; }
	void S_SetHomePlayerNumber(int32 NewNumber) { HomePlayerNumber = NewNumber; }

protected:
	UFUNCTION()
	void OnRep_EquippedItem();

	UFUNCTION()
	void OnRep_OwnerPlayerState();

private:
	bool HasAuthorityFromOuter() const;

	void BroadcastOwnerChanged();

	// ======================================== PROPERTIES ========================================
protected:
	// The current unit occupying this slot
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Slot|Unit")
	TObjectPtr<AUnit> CurrentUnit;

	UPROPERTY()
	TArray<FStatModifierEntry> EquipmentStatModifiers;

	UPROPERTY()
	TArray<FStatModifierEntry> SlotBonusStatModifiers;

	// Slot Growth Datas
	UPROPERTY(Replicated, VisibleAnywhere, BlueprintReadOnly, Category = "Slot|Growth")
	FSlotGrowthData SlotGrowthData;

	// Slot Economy Datas
	UPROPERTY(Replicated, VisibleAnywhere, BlueprintReadOnly, Category = "Slot|Economy")
	FSlotEconomyData SlotEconomyData;

	// The inventory of items in this slot
	UPROPERTY(Replicated)
	FInventoryList SlotInventory;

	UPROPERTY(Replicated, ReplicatedUsing=OnRep_EquippedItem)
	FEquippedItemList EquippedItem;

	// 이 슬롯의 유닛을 조종하는 플레이어
	UPROPERTY(ReplicatedUsing = OnRep_OwnerPlayerState, BlueprintReadOnly, Category = "Slot|OwnerShip")
	TObjectPtr<APlayerState> OwnerPlayerState;

	// 재접속하면 PS가 다른 객체로 되살아나므로(AGameMode::FindInactivePlayer) 원래 주인은 포인터가 아니라 번호로 기억한다.
	// OwnerPlayerState는 지금 조종하는 사람(주인이 없으면 호스트). 복제하지 않는다.
	int32 HomePlayerNumber = INDEX_NONE;
};

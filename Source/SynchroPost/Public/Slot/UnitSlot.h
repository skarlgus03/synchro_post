#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "Types/SynchroPostTypes.h"
#include "Types/SPItemStructure.h"
#include "UnitSlot.generated.h"

class AUnit;
class UItemDataAsset;
class UItemBase;
class USkillUpgradeDataAsset;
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

	// ----- 아이템 -----
	// 아이템을 새로 만드는 것은 UUnitSlotComponent::S_GiveItem. 여기는 이미 이 슬롯에 있는 아이템만 다룬다

	// 인벤토리의 아이템을 그 부위의 EquipSlotIndex번 칸에 낀다. 칸에 있던 장비는 인벤토리로 돌아간다
	EEquipItemResult S_EquipItem(UItemBase* Item, int32 EquipSlotIndex);

	// 인벤토리의 아이템을 그 부위의 첫 빈칸에 낀다. 빈칸이 없으면 NoEmptySlot이고 인벤토리에 그대로 둔다
	EEquipItemResult S_EquipItemToEmptySlot(UItemBase* Item);

	EEquipItemResult S_UnequipItem(FGameplayTag EquipmentTag, int32 EquipSlotIndex);

	void S_AddItemToInventory(UItemBase* NewItem);

	// 인벤토리나 장비 칸에서 뺀다 (복제 등록은 UUnitSlotComponent::S_DestroyItem이 푼다)
	void S_RemoveItem(UItemBase* Item);

	bool ContainsItem(const UItemBase* Item) const;
	bool IsInInventory(const UItemBase* Item) const;

	const TArray<FInventoryEntry>& GetInventoryEntries() const { return SlotInventory.Entries; }
	const TArray<FEquippedItemEntry>& GetEquippedItemEntries() const { return EquippedItem.Entries; }

	UFUNCTION(BlueprintCallable, Category = "Slot")
	void SetUnit(AUnit* NewUnit);

	// 장착아이템 리스트를 훑어 스탯 모디파이어를 재계산한다.
	void RefreshEquipmentStatModifiers();

	// 장착 아이템 스탯모디파이어를 스탯 컴포넌트에게 전달한다.
	void PushStatModifiersToStatComponent();

	// ----- 스킬 업그레이드 -----
	// 언제 얻고 바꿀 수 있는지는 얻는 경로가 검사한다. 여기는 목록만 다룬다

	// 같은 것을 여러 번 넣으면 수치 수정이 쌓인다. 이미 가진 것과 규칙이 충돌하면 경고만 남긴다
	bool S_AddSkillUpgrade(const USkillUpgradeDataAsset* Upgrade);
	void S_ClearSkillUpgrades();

	// 이 슬롯의 스킬에 적용할 업그레이드 전부. 순서도 모든 기기에서 같아야 한다 (충돌하면 뒤에 있는 것을 쓴다).
	// 얻는 경로가 늘면 여기에 모은다: 로드아웃 → 찍은 빌드 → 장비
	TArray<TObjectPtr<const USkillUpgradeDataAsset>> CollectSkillUpgrades() const { return SkillUpgrades; }

	void PushSkillUpgradesToSkillComponent();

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
	void OnRep_SlotInventory();

	UFUNCTION()
	void OnRep_EquippedItem();

	UFUNCTION()
	void OnRep_OwnerPlayerState();

	UFUNCTION()
	void OnRep_CurrentUnit();

	UFUNCTION()
	void OnRep_SkillUpgrades();

private:
	bool HasAuthorityFromOuter() const;

	// 칸 구성 검사와 고유 태그 검사. 교체될 장비(같은 부위·같은 칸)는 고유 태그 검사에서 뺀다
	EEquipItemResult CanEquipAt(const UItemBase* Item, int32 EquipSlotIndex) const;

	int32 GetEquipmentSlotCount(const FGameplayTag& EquipmentTag) const;

	void BroadcastOwnerChanged();

	// 인벤토리·장비·유닛이 바뀐 뒤 창이 다시 그리게 한다. 스탯 보정을 다시 계산한 뒤에 부른다
	void BroadcastItemsChanged();

	// ======================================== PROPERTIES ========================================
protected:
	// The current unit occupying this slot
	// 클라에서는 장비 목록보다 늦게 올 수 있다 → OnRep에서 장비 보정을 다시 넣는다
	UPROPERTY(ReplicatedUsing = OnRep_CurrentUnit, BlueprintReadOnly, Category = "Slot|Unit")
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
	// FastArray도 RepNotify가 불린다. 항목의 아이템 객체가 늦게 풀려도 다시 불린다 (엔진 RepLayout.cpp QueueRepNotifyForCustomDeltaProperty)
	UPROPERTY(ReplicatedUsing = OnRep_SlotInventory)
	FInventoryList SlotInventory;

	UPROPERTY(Replicated, ReplicatedUsing=OnRep_EquippedItem)
	FEquippedItemList EquippedItem;

	// 이 슬롯의 유닛을 조종하는 플레이어
	UPROPERTY(ReplicatedUsing = OnRep_OwnerPlayerState, BlueprintReadOnly, Category = "Slot|OwnerShip")
	TObjectPtr<APlayerState> OwnerPlayerState;

	// 고른 업그레이드. 합친 결과는 복제하지 않고 각 기기가 만든다. 유닛의 캐릭터가 바뀌면 비운다
	UPROPERTY(ReplicatedUsing = OnRep_SkillUpgrades)
	TArray<TObjectPtr<const USkillUpgradeDataAsset>> SkillUpgrades;

	// 재접속하면 PS가 다른 객체로 되살아나므로(AGameMode::FindInactivePlayer) 원래 주인은 포인터가 아니라 번호로 기억한다.
	// OwnerPlayerState는 지금 조종하는 사람(주인이 없으면 호스트). 복제하지 않는다.
	int32 HomePlayerNumber = INDEX_NONE;
};

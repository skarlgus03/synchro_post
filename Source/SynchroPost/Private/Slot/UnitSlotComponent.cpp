#include "Slot/UnitSlotComponent.h"
#include "Slot/UnitSlot.h"
#include "Net/UnrealNetwork.h"
#include "SynchroPost.h"
#include "Framework/SPPlayerState.h"
#include "Framework/SPGameState.h"
#include "Framework/RunProgressComponent.h"
#include "Item/ItemBase.h"
#include "Item/ItemDataAsset.h"
#include "Types/SPGameplayTags.h"
#include "Slot/UnitSlot.h"
#include "Unit/Unit.h"
#include "Unit/StatComponent.h"
#include "Engine/ObjectLibrary.h"
#include "HAL/IConsoleManager.h"

// ===== 테스트용 명령 (3-1). 지급·장착·해제는 서버(리슨 서버) 창에서, Dump는 어느 창에서나 =====
namespace UnitSlotDebug
{
	static UUnitSlotComponent* GetServerSlotComponent(UWorld* World)
	{
		if (World == nullptr || World->GetNetMode() == NM_Client)
		{
			UE_LOG(LogSP, Warning, TEXT("[Item] 서버 창에서 실행할 것"));
			return nullptr;
		}
		return UUnitSlotComponent::Get(World);
	}

	// 이름(DA_WoodenSword) 또는 경로(/Game/.../DA_WoodenSword.DA_WoodenSword)
	static UItemDataAsset* FindItemDataAsset(const FString& NameOrPath)
	{
		if (NameOrPath.StartsWith(TEXT("/")))
		{
			return LoadObject<UItemDataAsset>(nullptr, *NameOrPath);
		}

		UObjectLibrary* Library = UObjectLibrary::CreateLibrary(UItemDataAsset::StaticClass(), false, true);
		Library->LoadAssetDataFromPath(TEXT("/Game"));
		TArray<FAssetData> AssetDatas;
		Library->GetAssetDataList(AssetDatas);
		for (const FAssetData& AssetData : AssetDatas)
		{
			if (AssetData.AssetName.ToString().Equals(NameOrPath, ESearchCase::IgnoreCase))
			{
				return Cast<UItemDataAsset>(AssetData.GetAsset());
			}
		}
		return nullptr;
	}

	// Item.Equipment.Weapon / Weapon / Chest / Accessory 처럼 끝 이름만 써도 된다
	static FGameplayTag FindEquipmentTag(const FString& Name)
	{
		for (const FString& Candidate : { Name, TEXT("Item.Equipment.") + Name, TEXT("Item.Equipment.Armor.") + Name })
		{
			const FGameplayTag Tag = FGameplayTag::RequestGameplayTag(FName(*Candidate), false);
			if (Tag.IsValid())
			{
				return Tag;
			}
		}
		return FGameplayTag();
	}

	static UItemBase* GetInventoryItem(UUnitSlot* Slot, int32 InventoryIndex)
	{
		const TArray<FInventoryEntry>& Entries = Slot->GetInventoryEntries();
		return Entries.IsValidIndex(InventoryIndex) ? Entries[InventoryIndex].Item.Get() : nullptr;
	}

	static void DumpSlot(UUnitSlot* Slot, int32 UnitSlotIndex, bool bIsServer)
	{
		AUnit* Unit = Slot->GetCurrentUnit();
		UE_LOG(LogSP, Display, TEXT("[Item] ===== 슬롯 %d (%s) 유닛=%s ====="), UnitSlotIndex, bIsServer ? TEXT("Server") : TEXT("Client"), *GetNameSafe(Unit));

		const TArray<FInventoryEntry>& InventoryEntries = Slot->GetInventoryEntries();
		for (int32 i = 0; i < InventoryEntries.Num(); ++i)
		{
			const UItemBase* Item = InventoryEntries[i].Item;
			UE_LOG(LogSP, Display, TEXT("[Item]  인벤 %d: %s DA=%s"), i, *GetNameSafe(Item), Item ? *GetNameSafe(Item->GetItemDataAsset()) : TEXT("-"));
		}
		for (const FEquippedItemEntry& Entry : Slot->GetEquippedItemEntries())
		{
			const UItemBase* Item = Entry.Item;
			UE_LOG(LogSP, Display, TEXT("[Item]  장착 %s[%d]: %s DA=%s"), *Entry.SlotTag.ToString(), Entry.SlotIndex,
				*GetNameSafe(Item), Item ? *GetNameSafe(Item->GetItemDataAsset()) : TEXT("-"));
		}

		const UStatComponent* Stats = Unit ? Unit->GetStatComponent() : nullptr;
		if (Stats)
		{
			UE_LOG(LogSP, Display, TEXT("[Item]  체력 %d/%d 물공 %d 행운 %d 힘 %d 얼음저항 %s%%"),
				Stats->GetCurrentHealth(),
				Stats->GetStat(SPTags::Stat::Combat::Primary::MaxHealth),
				Stats->GetStat(SPTags::Stat::Combat::Primary::AtkPhysical),
				Stats->GetGimmickStat(SPTags::Stat::Gimmick::Luck),
				Stats->GetGimmickStat(SPTags::Stat::Gimmick::Strength),
				*StatMath::PercentToString(Stats->GetResistance(SPTags::Trait::Element::Ice)));
		}
	}
}

static FAutoConsoleCommandWithWorldAndArgs GItemGive(
	TEXT("sp.Item.Give"),
	TEXT("슬롯에 아이템을 지급한다. sp.Item.Give <슬롯> <DA 이름|경로> [equip]"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		UUnitSlotComponent* SlotComponent = UnitSlotDebug::GetServerSlotComponent(World);
		if (SlotComponent == nullptr || Args.Num() < 2)
		{
			UE_LOG(LogSP, Warning, TEXT("[Item] 사용법: sp.Item.Give <슬롯> <DA 이름|경로> [equip]"));
			return;
		}
		UItemDataAsset* ItemData = UnitSlotDebug::FindItemDataAsset(Args[1]);
		if (ItemData == nullptr)
		{
			UE_LOG(LogSP, Warning, TEXT("[Item] DA를 찾지 못했다: %s"), *Args[1]);
			return;
		}
		const int32 UnitSlotIndex = FCString::Atoi(*Args[0]);
		UItemBase* NewItem = SlotComponent->S_GiveItem(UnitSlotIndex, ItemData);
		if (NewItem && Args.Num() >= 3 && Args[2].Equals(TEXT("equip"), ESearchCase::IgnoreCase))
		{
			const EEquipItemResult Result = SlotComponent->GetUnitSlotByIndex(UnitSlotIndex)->S_EquipItemToEmptySlot(NewItem);
			UE_LOG(LogSP, Display, TEXT("[Item] 바로 장착 결과: %s"), *UEnum::GetValueAsString(Result));
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GItemEquip(
	TEXT("sp.Item.Equip"),
	TEXT("인벤토리 아이템을 낀다. 칸을 빼면 첫 빈칸. sp.Item.Equip <슬롯> <인벤 순서> [칸]"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		UUnitSlotComponent* SlotComponent = UnitSlotDebug::GetServerSlotComponent(World);
		UUnitSlot* Slot = (SlotComponent && Args.Num() >= 2) ? SlotComponent->GetUnitSlotByIndex(FCString::Atoi(*Args[0])) : nullptr;
		if (Slot == nullptr)
		{
			UE_LOG(LogSP, Warning, TEXT("[Item] 사용법: sp.Item.Equip <슬롯> <인벤 순서> [칸]"));
			return;
		}
		UItemBase* Item = UnitSlotDebug::GetInventoryItem(Slot, FCString::Atoi(*Args[1]));
		const EEquipItemResult Result = (Args.Num() >= 3)
			? Slot->S_EquipItem(Item, FCString::Atoi(*Args[2]))
			: Slot->S_EquipItemToEmptySlot(Item);
		UE_LOG(LogSP, Display, TEXT("[Item] 장착 결과: %s"), *UEnum::GetValueAsString(Result));
	}));

static FAutoConsoleCommandWithWorldAndArgs GItemUnequip(
	TEXT("sp.Item.Unequip"),
	TEXT("장비를 인벤토리로 뺀다. sp.Item.Unequip <슬롯> <부위: Weapon|Head|Chest|Hands|Feet|Accessory|Artifact> [칸]"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		UUnitSlotComponent* SlotComponent = UnitSlotDebug::GetServerSlotComponent(World);
		UUnitSlot* Slot = (SlotComponent && Args.Num() >= 2) ? SlotComponent->GetUnitSlotByIndex(FCString::Atoi(*Args[0])) : nullptr;
		const FGameplayTag EquipmentTag = (Args.Num() >= 2) ? UnitSlotDebug::FindEquipmentTag(Args[1]) : FGameplayTag();
		if (Slot == nullptr || EquipmentTag.IsValid() == false)
		{
			UE_LOG(LogSP, Warning, TEXT("[Item] 사용법: sp.Item.Unequip <슬롯> <부위> [칸]"));
			return;
		}
		const int32 EquipSlotIndex = (Args.Num() >= 3) ? FCString::Atoi(*Args[2]) : 0;
		const EEquipItemResult Result = Slot->S_UnequipItem(EquipmentTag, EquipSlotIndex);
		UE_LOG(LogSP, Display, TEXT("[Item] 해제 결과: %s"), *UEnum::GetValueAsString(Result));
	}));

static FAutoConsoleCommandWithWorldAndArgs GItemDump(
	TEXT("sp.Item.Dump"),
	TEXT("슬롯의 인벤토리·장비·주요 스탯을 로그로 찍는다. 클라 창에서도 된다. sp.Item.Dump [슬롯]"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		UUnitSlotComponent* SlotComponent = World ? UUnitSlotComponent::Get(World) : nullptr;
		if (SlotComponent == nullptr)
		{
			UE_LOG(LogSP, Warning, TEXT("[Item] 슬롯 컴포넌트가 없다"));
			return;
		}
		const bool bIsServer = World->GetNetMode() != NM_Client;
		TArray<UUnitSlot*>& UnitSlots = SlotComponent->GetUnitSlots();
		for (int32 i = 0; i < UnitSlots.Num(); ++i)
		{
			if (UnitSlots[i] && (Args.Num() == 0 || FCString::Atoi(*Args[0]) == i))
			{
				UnitSlotDebug::DumpSlot(UnitSlots[i], i, bIsServer);
			}
		}
	}));

UUnitSlotComponent* UUnitSlotComponent::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	const ASPGameState* GS = World ? World->GetGameState<ASPGameState>() : nullptr;
	return GS ? GS->GetUnitSlotComponent() : nullptr;
}

UUnitSlotComponent::UUnitSlotComponent()
{
	PrimaryComponentTick.bCanEverTick = false;

	SetIsReplicatedByDefault(true);

	bReplicateUsingRegisteredSubObjectList = true;

	// 기본 칸 구성 (아이템 기획 4장): 무기 1, 머리·몸·손·발 1, 장신구 2, 아티팩트 1
	auto AddEquipmentSlotRule = [this](const FGameplayTag& EquipmentTag, int32 SlotCount)
	{
		FEquipmentSlotRule& Rule = EquipmentSlotRules.AddDefaulted_GetRef();
		Rule.EquipmentTag = EquipmentTag;
		Rule.SlotCount = SlotCount;
	};
	AddEquipmentSlotRule(SPTags::Item::Equipment::Weapon, 1);
	AddEquipmentSlotRule(SPTags::Item::Equipment::Armor::Head, 1);
	AddEquipmentSlotRule(SPTags::Item::Equipment::Armor::Chest, 1);
	AddEquipmentSlotRule(SPTags::Item::Equipment::Armor::Hands, 1);
	AddEquipmentSlotRule(SPTags::Item::Equipment::Armor::Feet, 1);
	AddEquipmentSlotRule(SPTags::Item::Equipment::Accessory, 2);
	AddEquipmentSlotRule(SPTags::Item::Equipment::Artifact, 1);
}

// Called when the game starts
void UUnitSlotComponent::BeginPlay()
{
	Super::BeginPlay();
		

	EnsureSlotsInitialized();
}

void UUnitSlotComponent::EnsureSlotsInitialized()
{
	// 이미 만들어져 있으면 통과
	if (UnitSlots.Num() > 0)
	{
		return;
	}

	if (GetOwner() && GetOwner()->HasAuthority())
	{
		for (int32 i = 0; i < MaxSlots; ++i)
		{
			UUnitSlot* NewUnitSlot = NewObject<UUnitSlot>(this, UUnitSlot::StaticClass());
			if (NewUnitSlot)
			{
				AddReplicatedSubObject(NewUnitSlot);
				UnitSlots.Add(NewUnitSlot);
			}
		}
		UE_LOG(LogTemp, Log, TEXT("[UnitSlotComponent] EnsureSlotsInitialized: Spawn Slots for Owner: %s"), *GetOwner()->GetName());
	}
}

void UUnitSlotComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(UUnitSlotComponent, UnitSlots);
}


UUnitSlot* UUnitSlotComponent::GetUnitSlotByIndex(int32 Index) 
{
	if (UnitSlots.IsValidIndex(Index))
	{
		return UnitSlots[Index];
	}
	return nullptr;
}

 void UUnitSlotComponent::OnRep_UnitSlots()
 {
	 UE_LOG(LogTemp, Log, TEXT("[UnitSlotComponent] OnRep_UnitSlots Called! UnitSlots Count: %d"), UnitSlots.Num());

	 for (UUnitSlot* UnitSlot : UnitSlots)
	 {
		 if (UnitSlot)
		 {
			 UE_LOG(LogTemp, Log, TEXT("[UnitSlotComponent] UnitSlot: %s"), *UnitSlot->GetName());
		 }
		 else
		 {
			 UE_LOG(LogTemp, Warning, TEXT("[UnitSlotComponent] Null UnitSlot in UnitSlots array"));
		 }
	 }
	 
 }


 UUnitSlot* UUnitSlotComponent::FindSlotOfUnit(const AUnit* Unit) const
 {
	 if (Unit == nullptr)
	 {
		 return nullptr;
	 }

	 for (UUnitSlot* Slot : UnitSlots)
	 {
		 if (Slot && Slot->GetCurrentUnit() == Unit)
		 {
			 return Slot;
		 }
	 }
	 return nullptr;
 }

 APlayerState* UUnitSlotComponent::GetOwnerOfUnit(const AUnit* Unit) const
 {
	 const UUnitSlot* Slot = FindSlotOfUnit(Unit);
	 return Slot ? Slot->GetOwnerPlayerState() : nullptr;
 }

 void UUnitSlotComponent::S_SetSlotOwner(int32 SlotIndex, APlayerState* NewOwner)
 {
	 if (GetOwner() == nullptr || GetOwner()->HasAuthority() == false)
	 {
		 UE_LOG(LogSP, Warning, TEXT("[Slot] SetSlotOwner는 서버 전용이다. (Index=%d)"), SlotIndex);
		 return;
	 }

	 if (UnitSlots.IsValidIndex(SlotIndex) == false || UnitSlots[SlotIndex] == nullptr)
	 {
		 UE_LOG(LogSP, Warning, TEXT("[Slot] S_SetSlotOwner: 유효하지 않은 슬롯 %d"), SlotIndex);
		 return;
	 }

	 UnitSlots[SlotIndex]->SetOwnerPlayerState(NewOwner);

	 UE_LOG(LogSP, Log, TEXT("[Slot] %d번 슬롯 담당 → Id=%d (%s)"),
		 SlotIndex,
		 NewOwner ? NewOwner->GetPlayerId() : -1,
		 NewOwner ? *NewOwner->GetPlayerName() : TEXT("없음"));
 }

 void UUnitSlotComponent::S_RebalanceHomePlayerNumbers(const TArray<int32>& PlayerNumbers)
 {
	 if (GetOwner() == nullptr || GetOwner()->HasAuthority() == false)
	 {
		 return;
	 }

	 EnsureSlotsInitialized();

	 // 번호 순서로 돈다 → 같은 상태면 항상 같은 결과, 동점은 번호가 작은 사람
	 TArray<int32> SortedPlayerNumbers = PlayerNumbers;
	 SortedPlayerNumbers.Sort();

	 TMap<int32, TArray<UUnitSlot*>> HomeSlotsByPlayerNumber;
	 for (const int32 PlayerNumber : SortedPlayerNumbers)
	 {
		 HomeSlotsByPlayerNumber.Add(PlayerNumber);
	 }

	 // 1) 주인 번호가 목록에 있으면 유지, 아니면 새 주인을 찾을 슬롯
	 TArray<UUnitSlot*> SlotsWithoutListedHome;
	 for (UUnitSlot* Slot : UnitSlots)
	 {
		 if (Slot == nullptr)
		 {
			 continue;
		 }
		 if (Slot->GetCurrentUnit() == nullptr)
		 {
			 Slot->S_SetHomePlayerNumber(INDEX_NONE);	// 빈 슬롯까지 나누면 유닛 없는 슬롯만 받는 사람이 생긴다
			 continue;
		 }
		 if (TArray<UUnitSlot*>* HomeSlots = HomeSlotsByPlayerNumber.Find(Slot->GetHomePlayerNumber()))
		 {
			 HomeSlots->Add(Slot);
		 }
		 else
		 {
			 SlotsWithoutListedHome.Add(Slot);
		 }
	 }

	 if (SortedPlayerNumbers.Num() == 0)
	 {
		 for (UUnitSlot* Slot : SlotsWithoutListedHome)
		 {
			 Slot->S_SetHomePlayerNumber(INDEX_NONE);
		 }
		 return;
	 }

	 auto FindPlayerNumberWithFewestSlots = [&]()
	 {
		 int32 FewestPlayerNumber = SortedPlayerNumbers[0];
		 for (const int32 PlayerNumber : SortedPlayerNumbers)
		 {
			 if (HomeSlotsByPlayerNumber[PlayerNumber].Num() < HomeSlotsByPlayerNumber[FewestPlayerNumber].Num())
			 {
				 FewestPlayerNumber = PlayerNumber;
			 }
		 }
		 return FewestPlayerNumber;
	 };
	 auto FindPlayerNumberWithMostSlots = [&]()
	 {
		 int32 MostPlayerNumber = SortedPlayerNumbers[0];
		 for (const int32 PlayerNumber : SortedPlayerNumbers)
		 {
			 if (HomeSlotsByPlayerNumber[PlayerNumber].Num() > HomeSlotsByPlayerNumber[MostPlayerNumber].Num())
			 {
				 MostPlayerNumber = PlayerNumber;
			 }
		 }
		 return MostPlayerNumber;
	 };

	 // 2) 주인이 없거나 목록에 없는(재접속 대기가 끝난) 슬롯 → 가장 적게 가진 사람
	 for (UUnitSlot* Slot : SlotsWithoutListedHome)
	 {
		 HomeSlotsByPlayerNumber[FindPlayerNumberWithFewestSlots()].Add(Slot);
	 }

	 // 3) 차이가 2 이상이면 많이 가진 사람의 마지막 슬롯을 적게 가진 사람에게 (새로 들어온 사람도 몫을 받는다)
	 while (true)
	 {
		 const int32 MostPlayerNumber = FindPlayerNumberWithMostSlots();
		 const int32 FewestPlayerNumber = FindPlayerNumberWithFewestSlots();
		 if (HomeSlotsByPlayerNumber[MostPlayerNumber].Num() - HomeSlotsByPlayerNumber[FewestPlayerNumber].Num() <= 1)
		 {
			 break;
		 }
		 HomeSlotsByPlayerNumber[FewestPlayerNumber].Add(HomeSlotsByPlayerNumber[MostPlayerNumber].Pop());
	 }

	 for (const TPair<int32, TArray<UUnitSlot*>>& Pair : HomeSlotsByPlayerNumber)
	 {
		 for (UUnitSlot* Slot : Pair.Value)
		 {
			 Slot->S_SetHomePlayerNumber(Pair.Key);
		 }
	 }
 }

 void UUnitSlotComponent::S_SyncSlotOwners(const TMap<int32, APlayerState*>& PlayerStateByNumber, APlayerState* FallbackPlayerState)
 {
	 if (GetOwner() == nullptr || GetOwner()->HasAuthority() == false)
	 {
		 return;
	 }

	 for (int32 i = 0; i < UnitSlots.Num(); ++i)
	 {
		 const UUnitSlot* Slot = UnitSlots[i];
		 if (Slot == nullptr)
		 {
			 continue;
		 }
		 APlayerState* const* FoundHomeOwner = PlayerStateByNumber.Find(Slot->GetHomePlayerNumber());
		 APlayerState* NewOwner = FoundHomeOwner ? *FoundHomeOwner : FallbackPlayerState;
		 if (Slot->GetOwnerPlayerState() != NewOwner)
		 {
			 S_SetSlotOwner(i, NewOwner);
		 }
	 }
 }

 UItemBase* UUnitSlotComponent::S_GiveItem(int32 UnitSlotIndex, UItemDataAsset* ItemData)
 {
	 if (GetOwner() == nullptr || GetOwner()->HasAuthority() == false)
	 {
		 return nullptr;
	 }
	 UUnitSlot* Slot = GetUnitSlotByIndex(UnitSlotIndex);
	 if (Slot == nullptr || ItemData == nullptr)
	 {
		 UE_LOG(LogSP, Warning, TEXT("[Item] 지급 거부: 슬롯이나 DA가 없다 | Slot=%d Item=%s"), UnitSlotIndex, *GetNameSafe(ItemData));
		 return nullptr;
	 }

	 TSubclassOf<UItemBase> ItemClass = ItemData->ItemBaseClass;
	 if (ItemClass == nullptr)
	 {
		 ItemClass = UItemBase::StaticClass();
	 }

	 UItemBase* NewItem = NewObject<UItemBase>(this, ItemClass);
	 NewItem->InitializeItem(ItemData);

	 // 등록하지 않으면 복제되지 않는다 (bReplicateUsingRegisteredSubObjectList)
	 AddReplicatedSubObject(NewItem);
	 Slot->S_AddItemToInventory(NewItem);

	 UE_LOG(LogSP, Log, TEXT("[Item] 지급 | Slot=%d Item=%s (%s)"), UnitSlotIndex, *NewItem->GetName(), *ItemData->GetName());
	 return NewItem;
 }

 void UUnitSlotComponent::S_DestroyItem(UItemBase* Item)
 {
	 if (GetOwner() == nullptr || GetOwner()->HasAuthority() == false || Item == nullptr)
	 {
		 return;
	 }

	 if (UUnitSlot* Slot = FindSlotOfItem(Item))
	 {
		 Slot->S_RemoveItem(Item);
	 }
	 RemoveReplicatedSubObject(Item);
 }

 void UUnitSlotComponent::NotifyItemDataReplicated(UItemBase* Item)
 {
	 if (UUnitSlot* Slot = FindSlotOfItem(Item))
	 {
		 Slot->RefreshEquipmentStatModifiers();
		 NotifySlotItemsChanged(Slot);
	 }
 }

 EEquipItemResult UUnitSlotComponent::CanPlayerChangeEquipment(const APlayerState* PlayerState, int32 UnitSlotIndex) const
 {
	 // 장비는 준비 단계에서만 바꾼다. 전투 중 사용(소모품)은 M3 밖 (아이템 기획 3장)
	 const URunProgressComponent* RunProgress = URunProgressComponent::Get(this);
	 const ERunPhase Phase = RunProgress ? RunProgress->GetRunPhase() : ERunPhase::None;
	 if (Phase != ERunPhase::Deploy && Phase != ERunPhase::NodeSelect)
	 {
		 return EEquipItemResult::WrongPhase;
	 }
	 // 추첨·발표 중에는 아무것도 바꾸지 않는다 (3-4 TL 결정). 결과가 이미 났고 곧 다음 노드로 들어간다
	 if (Phase == ERunPhase::NodeSelect && RunProgress->IsVoteResolved())
	 {
		 return EEquipItemResult::WrongPhase;
	 }
	 const UUnitSlot* Slot = UnitSlots.IsValidIndex(UnitSlotIndex) ? UnitSlots[UnitSlotIndex] : nullptr;
	 if (Slot == nullptr)
	 {
		 return EEquipItemResult::InvalidSlot;
	 }
	 // 담당자 기준: 끊긴 사람의 슬롯은 호스트가, 유닛이 죽은 슬롯도 바꿀 수 있다 (장비는 슬롯 것, 0029)
	 if (PlayerState == nullptr || Slot->GetOwnerPlayerState() != PlayerState)
	 {
		 return EEquipItemResult::NotSlotOwner;
	 }
	 return EEquipItemResult::Success;
 }

 EEquipItemResult UUnitSlotComponent::S_RequestEquipItem(const APlayerState* Requester, int32 UnitSlotIndex, UItemBase* Item, int32 EquipSlotIndex)
 {
	 if (GetOwner() == nullptr || GetOwner()->HasAuthority() == false)
	 {
		 return EEquipItemResult::NotAuthority;
	 }

	 EEquipItemResult Result = CanPlayerChangeEquipment(Requester, UnitSlotIndex);
	 if (Result == EEquipItemResult::Success)
	 {
		 // 아이템이 이 슬롯 것이 아니면 S_EquipItem이 NotInInventory로 거부한다
		 UUnitSlot* Slot = UnitSlots[UnitSlotIndex];
		 Result = (EquipSlotIndex == INDEX_NONE) ? Slot->S_EquipItemToEmptySlot(Item) : Slot->S_EquipItem(Item, EquipSlotIndex);
	 }

	 UE_LOG(LogSP, Log, TEXT("[Item] 장착 요청: %s | 요청자=%s Slot=%d Item=%s Index=%d"),
		 *UEnum::GetValueAsString(Result), *GetNameSafe(Requester), UnitSlotIndex, *GetNameSafe(Item), EquipSlotIndex);
	 return Result;
 }

 EEquipItemResult UUnitSlotComponent::S_RequestUnequipItem(const APlayerState* Requester, int32 UnitSlotIndex, UItemBase* Item)
 {
	 if (GetOwner() == nullptr || GetOwner()->HasAuthority() == false)
	 {
		 return EEquipItemResult::NotAuthority;
	 }

	 EEquipItemResult Result = CanPlayerChangeEquipment(Requester, UnitSlotIndex);
	 const FEquippedItemEntry* Entry = nullptr;
	 if (Result == EEquipItemResult::Success)
	 {
		 Entry = (Item == nullptr) ? nullptr : UnitSlots[UnitSlotIndex]->GetEquippedItemEntries().FindByPredicate(
			 [Item](const FEquippedItemEntry& Candidate) { return Candidate.Item == Item; });
		 Result = (Entry == nullptr)
			 ? EEquipItemResult::NotEquipped
			 : UnitSlots[UnitSlotIndex]->S_UnequipItem(Entry->SlotTag, Entry->SlotIndex);	// Entry는 여기서 바뀌므로 뒤에서 쓰지 않는다
	 }

	 UE_LOG(LogSP, Log, TEXT("[Item] 해제 요청: %s | 요청자=%s Slot=%d Item=%s"),
		 *UEnum::GetValueAsString(Result), *GetNameSafe(Requester), UnitSlotIndex, *GetNameSafe(Item));
	 return Result;
 }

 EEquipItemResult UUnitSlotComponent::S_RequestTransferItem(const APlayerState* Requester, int32 FromUnitSlotIndex, UItemBase* Item, int32 ToUnitSlotIndex)
 {
	 if (GetOwner() == nullptr || GetOwner()->HasAuthority() == false)
	 {
		 return EEquipItemResult::NotAuthority;
	 }

	 // 보내는 쪽은 장비 변경과 같은 규칙 (단계 → 슬롯 → 담당자)
	 EEquipItemResult Result = CanPlayerChangeEquipment(Requester, FromUnitSlotIndex);
	 UUnitSlot* ToSlot = GetUnitSlotByIndex(ToUnitSlotIndex);
	 if (Result == EEquipItemResult::Success)
	 {
		 // 받는 쪽은 유닛만 있으면 누구 슬롯이든 된다 (받는 사람 수락 없음, 0030)
		 if (ToSlot == nullptr || ToUnitSlotIndex == FromUnitSlotIndex || ToSlot->GetCurrentUnit() == nullptr)
		 {
			 Result = EEquipItemResult::InvalidTargetSlot;
		 }
		 else if (Item == nullptr || UnitSlots[FromUnitSlotIndex]->ContainsItem(Item) == false)
		 {
			 Result = EEquipItemResult::NotInInventory;
		 }
	 }

	 if (Result != EEquipItemResult::Success)
	 {
		 UE_LOG(LogSP, Warning, TEXT("[Item] 넘기기 거부: %s | 요청자=%s %d → %d Item=%s"),
			 *UEnum::GetValueAsString(Result), *GetNameSafe(Requester), FromUnitSlotIndex, ToUnitSlotIndex, *GetNameSafe(Item));
		 return Result;
	 }

	 // 장착 중이면 S_RemoveItem이 해제하고 보정을 다시 계산한다. 받는 쪽은 인벤토리로만 받는다 (자동 장착 없음).
	 // 아이템의 Outer·복제 등록은 이 컴포넌트라 그대로 둔다 (0029)
	 UnitSlots[FromUnitSlotIndex]->S_RemoveItem(Item);
	 ToSlot->S_AddItemToInventory(Item);

	 UE_LOG(LogSP, Log, TEXT("[Item] 넘기기 | 요청자=%s %d → %d (담당 %s) Item=%s"),
		 *GetNameSafe(Requester), FromUnitSlotIndex, ToUnitSlotIndex, *GetNameSafe(ToSlot->GetOwnerPlayerState()), *Item->GetName());
	 return EEquipItemResult::Success;
 }

 UUnitSlot* UUnitSlotComponent::FindSlotOfItem(const UItemBase* Item) const
 {
	 if (Item == nullptr)
	 {
		 return nullptr;
	 }
	 for (UUnitSlot* Slot : UnitSlots)
	 {
		 if (Slot && Slot->ContainsItem(Item))
		 {
			 return Slot;
		 }
	 }
	 return nullptr;
 }

 int32 UUnitSlotComponent::GetEquipmentSlotCount(const FGameplayTag& EquipmentTag) const
 {
	 for (const FEquipmentSlotRule& Rule : EquipmentSlotRules)
	 {
		 if (Rule.EquipmentTag == EquipmentTag)
		 {
			 return FMath::Max(Rule.SlotCount, 0);
		 }
	 }
	 return 0;
 }

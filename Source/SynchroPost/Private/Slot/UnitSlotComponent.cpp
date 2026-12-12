#include "Slot/UnitSlotComponent.h"
#include "Slot/UnitSlot.h"
#include "Net/UnrealNetwork.h"
#include "SynchroPost.h"
#include "Framework/SPPlayerState.h"
#include "Framework/SPGameState.h"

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

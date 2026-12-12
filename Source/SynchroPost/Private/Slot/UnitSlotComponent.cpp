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

 void UUnitSlotComponent::S_AssignHomePlayerNumbers(TArray<int32> PlayerNumbers)
 {
	 if (GetOwner() == nullptr || GetOwner()->HasAuthority() == false)
	 {
		 return;
	 }

	 EnsureSlotsInitialized();

	 // 접속 순서가 아니라 번호 순서로 나눈다 → 같은 번호 집합이면 항상 같은 배분
	 PlayerNumbers.Sort();

	 for (int32 i = 0; i < UnitSlots.Num(); ++i)
	 {
		 if (UnitSlots[i] == nullptr)
		 {
			 continue;
		 }
		 const int32 HomePlayerNumber = PlayerNumbers.Num() > 0 ? PlayerNumbers[i % PlayerNumbers.Num()] : INDEX_NONE;
		 UnitSlots[i]->S_SetHomePlayerNumber(HomePlayerNumber);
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

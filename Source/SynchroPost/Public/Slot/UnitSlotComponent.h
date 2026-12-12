#pragma once

#include "CoreMinimal.h"
#include "Types/SynchroPostTypes.h"
#include "Components/ActorComponent.h"
#include "UnitSlotComponent.generated.h"

class UUnitSlot;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnSlotOwnerChanged, UUnitSlot*, Slot);

UCLASS( ClassGroup=(Custom), meta=(BlueprintSpawnableComponent) )
class SYNCHROPOST_API UUnitSlotComponent : public UActorComponent
{
	GENERATED_BODY()

	// ========================================== EVENTS ==========================================
public:
	// 슬롯 담당 플레이어가 바뀌었을때
	UPROPERTY(BlueprintAssignable, Category = "UnitSlot")
	FOnSlotOwnerChanged OnSlotOwnerChangedEvent;

	// ========================================= FUNCTIONS ========================================
public:
	UUnitSlotComponent();

	// Replication
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	static UUnitSlotComponent* Get(const UObject* WorldContext);

	// 슬롯이 초기화되어 있는지 확인하고, 초기화되지 않았다면 슬롯을 생성합니다.
	UFUNCTION(BlueprintCallable, Category = "UnitSlot")
	void EnsureSlotsInitialized();

	/* 이 유닛이 배정된 슬롯을 찾는다. 서버 클라 양쪽에서 동작함
	*/
	UUnitSlot* FindSlotOfUnit(const AUnit* Unit) const;

	// 이 유닛을 조종하는 플레이어. 없으면 nullptr
	UFUNCTION(BlueprintCallable, Category = "UnitSlot")
	APlayerState* GetOwnerOfUnit(const AUnit* Unit) const;

	// 서버 전용. 슬롯의 담당자를 바꿈
	void S_SetSlotOwner(int32 SlotIndex, APlayerState* NewOwner);

	// 유닛 있는 슬롯의 원래 주인을 PlayerNumbers끼리 고르게 맞춘다. 지금 배정을 최대한 유지한다:
	// 1) 주인 번호가 목록에 있는 슬롯은 그대로 2) 주인이 없거나 목록에 없는 슬롯은 가장 적게 가진 사람에게
	// 3) 가장 많이 가진 사람과 가장 적게 가진 사람의 차이가 2 이상이면 1개씩 옮긴다.
	// 동점은 번호가 작은 사람. 유닛 없는 슬롯은 주인 없음. 담당자는 바꾸지 않는다 → 이어서 S_SyncSlotOwners.
	void S_RebalanceHomePlayerNumbers(const TArray<int32>& PlayerNumbers);

	// 원래 주인 번호로 담당자를 맞춘다. 주인이 접속해 있지 않으면 FallbackPlayerState(호스트)가 맡는다.
	// 여러 번 불러도 안전하다. 담당자가 그대로인 슬롯은 알림도 없다.
	void S_SyncSlotOwners(const TMap<int32, APlayerState*>& PlayerStateByNumber, APlayerState* FallbackPlayerState);

	void NotifySlotOwnerChanged(UUnitSlot* Slot) {OnSlotOwnerChangedEvent.Broadcast(Slot); }

	TArray<UUnitSlot*>& GetUnitSlots()  { return UnitSlots; }
	UUnitSlot* GetUnitSlotByIndex(int32 Index) ;

protected:
	// Called when the game starts
	virtual void BeginPlay() override;

	UFUNCTION()
	void OnRep_UnitSlots();

	// ======================================== PROPERTIES ========================================
protected:
	UPROPERTY(Replicated, ReplicatedUsing = OnRep_UnitSlots, VisibleAnywhere, BlueprintReadOnly, Category = "UnitSlot")
	TArray<UUnitSlot*> UnitSlots;

	// 유닛 슬롯의 최대 슬롯수를 설정합니다. 기본값 6
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "UnitSlot")
	int32 MaxSlots = 6;
};

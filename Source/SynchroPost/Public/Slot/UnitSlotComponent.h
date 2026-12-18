#pragma once

#include "CoreMinimal.h"
#include "Types/SynchroPostTypes.h"
#include "Types/SPItemStructure.h"
#include "Components/ActorComponent.h"
#include "UnitSlotComponent.generated.h"

class UUnitSlot;
class UItemBase;
class UItemDataAsset;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnSlotOwnerChanged, UUnitSlot*, Slot);
DECLARE_MULTICAST_DELEGATE_OneParam(FOnSlotItemsChanged, UUnitSlot* /*Slot*/);

UCLASS( ClassGroup=(Custom), meta=(BlueprintSpawnableComponent) )
class SYNCHROPOST_API UUnitSlotComponent : public UActorComponent
{
	GENERATED_BODY()

	// ========================================== EVENTS ==========================================
public:
	// 슬롯 담당 플레이어가 바뀌었을때
	UPROPERTY(BlueprintAssignable, Category = "UnitSlot")
	FOnSlotOwnerChanged OnSlotOwnerChangedEvent;

	// 슬롯의 인벤토리·장비·유닛이 바뀌었을 때 (서버는 바꾼 직후, 클라는 복제 도착 시).
	// 장비 보정은 이미 다시 계산된 뒤라 유닛 스탯을 바로 읽어도 된다
	FOnSlotItemsChanged OnSlotItemsChangedEvent;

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
	void NotifySlotItemsChanged(UUnitSlot* Slot) { OnSlotItemsChangedEvent.Broadcast(Slot); }

	// 플레이어의 장착·해제 요청 (ASPPlayerController::Server_EquipItem / Server_UnequipItem).
	// 검사: 준비 단계(배치, 노드 선택) → 슬롯 → 요청자가 슬롯 담당자 → UUnitSlot의 장착 검사.
	// EquipSlotIndex가 INDEX_NONE이면 그 부위의 첫 빈칸
	EEquipItemResult S_RequestEquipItem(const APlayerState* Requester, int32 UnitSlotIndex, UItemBase* Item, int32 EquipSlotIndex);

	// 해제는 칸이 아니라 아이템으로 받는다. 지금 끼워진 칸을 서버가 찾고, 끼워져 있지 않으면 NotEquipped.
	// 클라 화면이 늦어도 그 칸에 새로 들어온 다른 장비를 빼지 않는다 (3-4 리뷰)
	EEquipItemResult S_RequestUnequipItem(const APlayerState* Requester, int32 UnitSlotIndex, UItemBase* Item);

	// 플레이어가 자기 슬롯의 아이템(인벤토리 또는 장착 중)을 다른 슬롯 인벤토리로 넘긴다 (ASPPlayerController::Server_TransferItem, 3-4).
	// 검사: 보내는 슬롯은 CanPlayerChangeEquipment → 받는 슬롯이 있고 다르고 유닛이 있음 → 아이템이 보내는 슬롯에 있음.
	// 받는 사람 수락은 없고 누구의 준비도 풀지 않는다 (3-4 TL 결정)
	EEquipItemResult S_RequestTransferItem(const APlayerState* Requester, int32 FromUnitSlotIndex, UItemBase* Item, int32 ToUnitSlotIndex);

	// 이 플레이어가 지금 이 슬롯의 장비를 바꿀 수 있나 (장착·해제·넘기기 공통). 서버 검사와 같은 규칙이라 창의 버튼 잠금에도 쓴다.
	// 노드 선택에서 추첨이 끝났으면 WrongPhase
	EEquipItemResult CanPlayerChangeEquipment(const APlayerState* PlayerState, int32 UnitSlotIndex) const;

	TArray<UUnitSlot*>& GetUnitSlots()  { return UnitSlots; }
	UUnitSlot* GetUnitSlotByIndex(int32 Index) ;

	// ----- 아이템 -----

	// 아이템을 만들어 그 슬롯의 인벤토리에 넣는다. 아이템의 Outer와 복제 등록은 이 컴포넌트가 맡는다
	// (슬롯은 UObject라 서브오브젝트 목록이 없다. 슬롯 사이로 옮겨도 등록은 그대로다)
	UItemBase* S_GiveItem(int32 UnitSlotIndex, UItemDataAsset* ItemData);

	// 아이템을 슬롯에서 빼고 복제 등록을 푼다. 장착 중이면 해제부터 한다
	void S_DestroyItem(UItemBase* Item);

	// 클라: 아이템의 DA가 늦게 도착했을 때. 그 아이템을 가진 슬롯의 장비 보정을 다시 계산한다
	void NotifyItemDataReplicated(UItemBase* Item);

	UUnitSlot* FindSlotOfItem(const UItemBase* Item) const;

	// 부위의 칸 수. 칸 구성에 없는 부위면 0
	int32 GetEquipmentSlotCount(const FGameplayTag& EquipmentTag) const;
	const TArray<FEquipmentSlotRule>& GetEquipmentSlotRules() const { return EquipmentSlotRules; }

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

	// 슬롯 하나의 장비 칸 구성. 복제하지 않는다: 클래스 기본값이라 모든 기기가 같다.
	// 바꾸려면 GameState BP의 이 컴포넌트 기본값을 고친다
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "UnitSlot|Equipment")
	TArray<FEquipmentSlotRule> EquipmentSlotRules;
};

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameplayTagContainer.h"
#include "Types/SPStateStructure.h"
#include "StateComponent.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnStateTagRefreshed);

class AUnit;
class UStatusEffectDataAsset;
struct FCombatIncident;
struct FEffectExecution;
struct FStateRecord;

// 상태를 거는 요청 하나
struct FStateApplySpec
{
	const UStatusEffectDataAsset* StateData = nullptr;
	int32 Stacks = 1;

	// 몇 턴. StatusEffectConst::Infinite면 무한
	int32 Duration = 1;

	// 건 사람. 없을 수 있다
	AActor* Instigator = nullptr;

	TArray<FStateParamOverride> ParamOverrides;
};

UCLASS( ClassGroup=(Custom), meta=(BlueprintSpawnableComponent) )
class SYNCHROPOST_API UStateComponent : public UActorComponent
{
	GENERATED_BODY()

	// ========================================== EVENTS ==========================================
public:
	UPROPERTY(BlueprintAssignable, Category = "State")
	FOnStateTagRefreshed OnStateTagRefreshedEvent;

	// ========================================= FUNCTIONS ========================================
public:
	UStateComponent();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// 외부에서 조회할 때 사용
	UFUNCTION(BlueprintPure, Category = "State")
	FGameplayTagContainer GetStateTags() const;

	// 특정 태그를 가진 상태이상이 있는지 확인. (부모가 있는 태그도 포함)
	UFUNCTION(BlueprintPure, Category = "State")
	bool HasStateTag(const FGameplayTag& Tag) const;

	// 이 태그의 스택 수. 묶음이 여럿이면 전부 더한다
	UFUNCTION(BlueprintPure, Category = "State")
	int32 GetStatusEffectCount(const FGameplayTag& Tag) const;

	// 걸린 순서대로 (클라에서는 순서를 보장하지 않는다)
	const TArray<FStateTagEntry>& GetStates() const { return StateTagList.Entries; }

	// 겹치는 규칙(DA)에 따라 새로 걸거나 있던 것을 갱신한다.
	// 반환: 새로 걸렸거나 갱신된 상태. 비어 있으면 걸리지 않았다 (잘못된 요청, 더 센 것이 이미 있음)
	TArray<FStateTagEntry> S_ApplyState(const FStateApplySpec& Spec);

	// 이 태그의 스택을 오래된 묶음부터 줄인다. MaxStacks가 0 이하면 전부.
	// OnlyStateId를 주면 그 상태 하나만 본다.
	// 반환: 스택이 0이 되어 완전히 풀린 상태
	TArray<FStateTagEntry> S_RemoveStacks(const FGameplayTag& Tag, int32 MaxStacks = 0, int32 OnlyStateId = 0);

	// 줄 서 있던 발동을 실행한다: 기준 → 맞는 대상 → 조건. 막히거나 그 사이에 상태가 풀렸으면 false.
	// bIsRemoved면 이미 풀린 상태의 "풀릴 때" 발동이라 QueuedState의 값으로 실행한다
	bool S_TryExecuteTrigger(const FStateTagEntry& QueuedState, int32 TriggerIndex, bool bIsRemoved, const FCombatIncident& Incident);

	// 전투가 끝났다. 풀림 사건이나 연출 없이 전부 지운다
	void S_ClearAllStates();

	// 턴 끝이 시작됐다. 지금 걸려 있는 상태만 이번 턴 끝에 지속 시간이 줄어든다
	void S_BeginTurnEnd();

	// 턴 끝 반응이 다 끝난 뒤에 부른다
	void S_ReduceDurationByOneTurn();

protected:
	virtual void BeginPlay() override;

	UFUNCTION()
	void OnRep_StateTags();

private:
	// 이 상태가 무언가를 실행하거나 계산할 때 쓰는 정보. 대상은 채우지 않는다. State보다 오래 두지 말 것
	FEffectExecution MakeExecution(const FStateTagEntry& State) const;

	FStateTagEntry* FindGroup(const UStatusEffectDataAsset& StateData, const AActor* Instigator);

	// 있던 묶음에 새로 건 것을 합친다. 더 약해서 무시했으면 false
	static bool MergeState(FStateTagEntry& Existing, const FStateTagEntry& Incoming, int32 AddedStacks);

	void S_PushExpiredEvent(const FStateTagEntry& ExpiredState, const FStateRecord& StateRecord);

	// 상태 목록이 바뀌면 부른다: 스탯 보정을 다시 넣고 알린다. 서버와 클라가 같은 계산을 한다
	void HandleStatesChanged();

	// ======================================== PROPERTIES ========================================
protected:
	UPROPERTY(ReplicatedUsing = OnRep_StateTags)
	FStateTagList StateTagList;

private:
	UPROPERTY()
	TObjectPtr<AUnit> OwnerUnit;

	// 서버 전용. 마지막으로 매긴 번호
	int32 LastStateId = 0;
};

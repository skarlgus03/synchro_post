#pragma once

#include "CoreMinimal.h"
#include "Skill/CombatEffect.h"
#include "GameplayTagContainer.h"
#include "Effect_State.generated.h"

class UStatusEffectDataAsset;

/** 유닛에게 상태를 건다. 장애물과 죽은 유닛은 건너뛴다. 주된 숫자 = 늘어난 스택 수 */
UCLASS(meta = (DisplayName = "상태 걸기"))
class SYNCHROPOST_API UEffect_ApplyState : public UCombatEffect
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
protected:
	virtual int32 Apply(FEffectExecution& Execution, const FAffectedTarget& Target) const override;

	// ======================================== PROPERTIES ========================================
public:
	UPROPERTY(EditAnywhere, Category = "State")
	TObjectPtr<const UStatusEffectDataAsset> StateData;

	// 몇 번 겹쳐 거는가. 스택이 없는 상태는 1과 같다
	UPROPERTY(EditAnywhere, Category = "State")
	FEffectNumber Stacks = 1;

	// 몇 턴. -1이면 무한
	UPROPERTY(EditAnywhere, Category = "State")
	FEffectNumber Duration = 1;

	// 상태 DA의 파라미터 중 이번에만 다르게 걸 것 (상태의 파라미터 이름 → 값). 거는 순간 정해지고, 안 적은 것은 상태 DA의 기본값을 쓴다
	UPROPERTY(EditAnywhere, Category = "State")
	TMap<FName, FEffectNumber> ParamOverrides;

	// 켜면 이미 걸려 있을 때 거는 대신 전부 제거한다 (토글)
	UPROPERTY(EditAnywhere, Category = "State")
	bool bRemoveIfPresent = false;
};

/** 유닛의 상태를 제거하거나 스택을 소모한다. 주된 숫자 = 줄어든 스택 수 */
UCLASS(meta = (DisplayName = "상태 제거"))
class SYNCHROPOST_API UEffect_RemoveState : public UCombatEffect
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
protected:
	virtual int32 Apply(FEffectExecution& Execution, const FAffectedTarget& Target) const override;

	// ======================================== PROPERTIES ========================================
public:
	// 켜면 이 본체를 실행한 상태 자신만 줄인다. Target Type을 State Bearer로 둔다. 상태이상 DA에서만 쓴다. 예: 한 번 쓰면 사라지는 버프, 턴마다 1스택씩 줄기
	UPROPERTY(EditAnywhere, Category = "State")
	bool bOnlyThisState = false;

	// 하위 태그도 포함한다. 예: StatusEffect.DoT = 독·화상·출혈 전부
	UPROPERTY(EditAnywhere, Category = "State", meta = (Categories = "StatusEffect", EditCondition = "bOnlyThisState == false"))
	FGameplayTagContainer StateTags;

	// 상태마다 최대 몇 스택을 줄이나. 먼저 걸린 것부터 줄인다. 0 이하면 전부
	UPROPERTY(EditAnywhere, Category = "State")
	FEffectNumber Stacks;
};

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "Math/StatMath.h"
#include "Skill/EffectExecution.h"
#include "CombatEffect.generated.h"

class UCombatCondition;

/** Effect 한 줄이 누구에게 적용되는가. */
UENUM(BlueprintType)
enum class ECombatEffectTarget : uint8
{
	/** 출처가 모은 대상 전부 (스킬이면 범위 안 대상). */
	Targets UMETA(DisplayName = "Targets"),

	/** 효과를 일으킨 쪽 하나 (스킬이면 시전자). 없으면 건너뛴다. */
	Instigator UMETA(DisplayName = "Instigator"),

	/** 이 본체를 실행한 상태가 걸린 유닛 하나. 상태이상 DA에서만 쓴다. */
	StateBearer UMETA(DisplayName = "State Bearer"),
};

/**
 * 효과 한 줄: 대상마다 조건 → 확률 → 적용(자식) → 기록.
 * DA에 들어 있어 여러 유닛이 공유하므로 실행 중에 자기 멤버를 바꾸지 않는다.
 */
UCLASS(Abstract, EditInlineNew, DefaultToInstanced)
class SYNCHROPOST_API UCombatEffect : public UObject
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	void Execute(FEffectExecution& Execution) const;

	FName GetEffectName() const { return EffectName; }

protected:
	// 대상 하나에 적용하고 실제로 한 일을 AddRecord로 남긴다. 반환: 이 줄의 주된 숫자 ("기록 이름"에 쌓임)
	virtual int32 Apply(FEffectExecution& Execution, const FAffectedTarget& Target) const PURE_VIRTUAL(UCombatEffect::Apply, return 0;);

	void AddRecord(FEffectExecution& Execution, const FAffectedTarget& Target, FInstancedStruct Data) const;

private:
	bool PassesChance(const FEffectExecution& Execution) const;

	// ======================================== PROPERTIES ========================================
public:
	UPROPERTY(EditAnywhere, Category = "Effect")
	ECombatEffectTarget TargetType = ECombatEffectTarget::Targets;

	// 비우면 항상 적용. 여러 조건은 "모두"로 묶는다
	UPROPERTY(EditAnywhere, Instanced, Category = "Effect")
	TObjectPtr<UCombatCondition> Condition;

	// 대상마다 따로 굴린다. 0.1% 단위 (1000 = 100%)
	UPROPERTY(EditAnywhere, Category = "Effect", meta = (EffectUnit = "Percent"))
	FEffectNumber Chance = StatMath::PercentScale;

	// 다른 줄·연출·업그레이드가 이 줄을 가리키는 이름. 비워도 되고, DA 안에서 겹치면 안 된다
	UPROPERTY(EditAnywhere, Category = "Effect")
	FName EffectName;

	// 적으면 이 줄의 주된 숫자를 모든 대상에 걸쳐 더해 남긴다. 뒤 줄이 "기록값"으로 읽는다.
	// 피해·회복 = 실제로 바뀐 체력(초과분 제외), 상태 = 늘거나 줄어든 스택 수
	UPROPERTY(EditAnywhere, Category = "Effect")
	FName RecordName;
};

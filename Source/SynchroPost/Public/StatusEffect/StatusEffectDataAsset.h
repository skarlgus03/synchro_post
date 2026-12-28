#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "Skill/EffectExecution.h"
#include "Types/SPSkillStructure.h"
#include "Types/SPStateStructure.h"
#include "StatusEffectDataAsset.generated.h"

class UCombatValue;
class UTexture2D;

/** 상태가 걸려 있는 동안 바꾸는 스탯 하나. 스택 수를 곱한다. 어느 칸을 읽는지는 스탯 종류마다 다르다 (EStatModifierTarget) */
USTRUCT(BlueprintType)
struct FStateStatModifier
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Stat Modifier")
	FGameplayTag StatTag;

	UPROPERTY(EditAnywhere, Category = "Stat Modifier")
	FEffectNumber FlatValue;

	// 0.1% 단위. 100 = 10%
	UPROPERTY(EditAnywhere, Category = "Stat Modifier", meta = (EffectUnit = "Percent"))
	FEffectNumber PercentValue;
};

/**
 * 상태이상 하나의 정의. 코드나 BP로 자식을 만들지 않는다. 특별한 동작은 Effect·값·조건 부품으로 만든다.
 */
UCLASS()
class SYNCHROPOST_API UStatusEffectDataAsset : public UPrimaryDataAsset
{
	GENERATED_BODY()

	// ======================================== PROPERTIES ========================================
public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "StatusEffect", meta = (Categories = "StatusEffect"))
	FGameplayTag StatusEffectTag;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "StatusEffect|Display")
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "StatusEffect|Display")
	TSoftObjectPtr<UTexture2D> Icon;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "StatusEffect|Display", meta = (MultiLine = true))
	FText Description;

	// 이름으로 가리켜 쓰는 수치. 거는 쪽이 이 이름으로 값을 바꿀 수 있다
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "StatusEffect|Params")
	TMap<FName, FSkillParam> Params;

	// 이미 걸려 있을 때 무엇과 합치나
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "StatusEffect|Stacking")
	EStateStackGrouping StackGrouping = EStateStackGrouping::PerTarget;

	// 합쳐진 묶음마다의 최대 스택. 1이면 스택이 쌓이지 않고, -1이면 무제한
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "StatusEffect|Stacking", meta = (ClampMin = "-1"))
	int32 MaxStackCount = 1;

	// 합칠 때 누구의 수치를 남기나
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "StatusEffect|Stacking")
	EStateReapplyRule ReapplyRule = EStateReapplyRule::Latest;

	// 무엇이 더 센지 비교할 값. 거는 순간 한 번 계산한다. 예: 약화 = 감소량
	UPROPERTY(EditAnywhere, Instanced, Category = "StatusEffect|Stacking", meta = (EditCondition = "ReapplyRule == EStateReapplyRule::Strongest"))
	TObjectPtr<UCombatValue> Strength;

	// 걸려 있는 동안 바꾸는 스탯
	UPROPERTY(EditAnywhere, Category = "StatusEffect|Stat")
	TArray<FStateStatModifier> StatModifiers;

	// 계산식이 건 사람의 스탯을 언제 것으로 읽나
	UPROPERTY(EditAnywhere, Category = "StatusEffect|Stat")
	EInstigatorStatBasis InstigatorStatBasis = EInstigatorStatBasis::Snapshot;
};

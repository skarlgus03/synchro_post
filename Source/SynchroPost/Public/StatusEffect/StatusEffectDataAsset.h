#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "Skill/AutoTrigger.h"
#include "Skill/CombatEffectSet.h"
#include "Skill/EffectExecution.h"
#include "Types/SPSkillStructure.h"
#include "Types/SPStateStructure.h"
#include "StatusEffectDataAsset.generated.h"

class UCombatHitArea;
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

/** 상태가 걸려 있는 동안 어떤 일이 벌어지면 저절로 하는 일. "나" = 걸린 유닛, 일으킨 쪽(Instigator) = 건 사람. */
USTRUCT(BlueprintType)
struct FStatusEffectTrigger
{
	GENERATED_BODY()

	// 언제. 예: 화상 피해 = Turn End + Victim + Self
	UPROPERTY(EditAnywhere, Category = "Trigger")
	FAutoTrigger Trigger;

	// 상태 걸림·풀림 사건에서만 본다. 켜면 이 상태 자신이 걸리거나 완전히 풀렸을 때만, 끄면 다른 상태에도 발동한다.
	// 스택만 줄었을 때 발동하려면 끄고 조건에 "이번에 스택이 N을 넘었음"을 쓴다
	UPROPERTY(EditAnywhere, Category = "Trigger")
	bool bOnlyThisState = true;

	// 기준 유닛의 칸에서 누가 맞나. 비우면 기준 유닛 하나. 적·아군은 건 사람 기준이다
	UPROPERTY(EditAnywhere, Instanced, Category = "Trigger")
	TObjectPtr<UCombatHitArea> HitArea;

	// 행동 하나에 뒤따르는 발동까지 합쳐 최대 몇 번. 0 이하면 제한 없음
	UPROPERTY(EditAnywhere, Category = "Trigger")
	FEffectNumber MaxUsesPerAction;

	UPROPERTY(EditAnywhere, Category = "Trigger")
	FCombatEffectSet EffectSet;
};

/**
 * 상태이상 하나의 정의. 코드나 BP로 자식을 만들지 않는다. 특별한 동작은 Effect·값·조건 부품으로 만든다.
 */
UCLASS()
class SYNCHROPOST_API UStatusEffectDataAsset : public UPrimaryDataAsset
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif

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

	// 걸려 있는 동안 저절로 하는 일. 스킬의 자동 발동과 같은 줄에 서고, 한 유닛 안에서는 스킬보다 먼저 나간다
	UPROPERTY(EditAnywhere, Category = "StatusEffect|Trigger")
	TArray<FStatusEffectTrigger> Triggers;
};

#pragma once

#include "CoreMinimal.h"
#include "Skill/CombatEffect.h"
#include "GameplayTagContainer.h"
#include "Types/SynchroPostTypes.h"
#include "Effect_HealthChange.generated.h"

class UCombatValue;

/** 피해 조각 하나의 설정: 어떤 방어로 깎이고(DamageType), 어떤 저항을 받고(TraitTags), 얼마인가(Amount) */
USTRUCT(BlueprintType)
struct FDamagePartSpec
{
	GENERATED_BODY()

	// 물리 / 마법 / 고정 중 하나. 방어 계산이 읽는다
	UPROPERTY(EditAnywhere, Category = "Damage", meta = (Categories = "Action.Damage"))
	FGameplayTag DamageType;

	// 피해 성질 (Trait.DamageType.* / Trait.Element.*). 저항 계산이 읽는다
	UPROPERTY(EditAnywhere, Category = "Damage", meta = (Categories = "Trait"))
	FGameplayTagContainer TraitTags;

	// 방어·저항을 받기 전 피해량
	UPROPERTY(EditAnywhere, Instanced, Category = "Damage")
	TObjectPtr<UCombatValue> Amount;
};

/**
 * 체력을 바꾸는 Effect의 공통 흐름: 타격 하나 만들기(자식) → 대상에 적용 → 기록.
 * Effect 한 줄 = 대상마다 타격 한 번. 이미 체력이 0인 대상은 건너뛴다.
 */
UCLASS(Abstract)
class SYNCHROPOST_API UEffect_HealthChange : public UCombatEffect
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
protected:
	virtual int32 Apply(FEffectExecution& Execution, const FAffectedTarget& Target) const override;

	// 이 대상에게 줄 타격 하나 (양·태그). 방어·저항 적용 전
	virtual FSPHealthActionData BuildHit(const FEffectExecution& Execution, const AActor* Target) const PURE_VIRTUAL(UEffect_HealthChange::BuildHit, return FSPHealthActionData(););

	// 음수면 0 (피해가 회복으로 뒤집히지 않게)
	static int32 ResolveAmount(const UCombatValue* Amount, const FEffectExecution& Execution, const AActor* Target);
};


UCLASS(meta = (DisplayName = "피해"))
class SYNCHROPOST_API UEffect_Damage : public UEffect_HealthChange
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
protected:
	virtual FSPHealthActionData BuildHit(const FEffectExecution& Execution, const AActor* Target) const override final;

	// ======================================== PROPERTIES ========================================
public:
	// 한 타격 안의 피해 조각들. 조각마다 방어·저항을 따로 받고, 체력은 한 번에 깎인다
	UPROPERTY(EditAnywhere, Category = "Damage")
	TArray<FDamagePartSpec> Parts;
};

UCLASS(meta = (DisplayName = "회복"))
class SYNCHROPOST_API UEffect_Heal : public UEffect_HealthChange
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
protected:
	virtual FSPHealthActionData BuildHit(const FEffectExecution& Execution, const AActor* Target) const override final;

	// ======================================== PROPERTIES ========================================
public:
	UPROPERTY(EditAnywhere, Instanced, Category = "Heal")
	TObjectPtr<UCombatValue> Amount;
};

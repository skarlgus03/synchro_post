#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "GameplayTagContainer.h"
#include "Skill/EffectExecution.h"
#include "CombatCondition.generated.h"

class UCombatValue;

/**
 * 참·거짓을 돌려주는 부품. 서로 끼워 조건식을 만든다. 서버의 전투 판정에서만 쓴다.
 * 게임 상태를 바꾸지 않는다.
 */
UCLASS(Abstract, EditInlineNew, DefaultToInstanced)
class SYNCHROPOST_API UCombatCondition : public UObject
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	virtual bool Check(const FEffectExecution& Execution, const AActor* Target) const PURE_VIRTUAL(UCombatCondition::Check, return false;);

	// 빈 칸은 "조건 없음"이라 통과
	static bool CheckOrPass(const UCombatCondition* Condition, const FEffectExecution& Execution, const AActor* Target);
};

/** 두 값을 비교하는 방법 (A 연산자 B). */
UENUM(BlueprintType)
enum class ECombatCompare : uint8
{
	/** A가 B보다 크거나 같다. */
	GreaterOrEqual UMETA(DisplayName = ">="),

	/** A가 B보다 크다. */
	Greater UMETA(DisplayName = ">"),

	/** A가 B보다 작거나 같다. */
	LessOrEqual UMETA(DisplayName = "<="),

	/** A가 B보다 작다. */
	Less UMETA(DisplayName = "<"),

	/** A와 B가 같다. */
	Equal UMETA(DisplayName = "=="),

	/** A와 B가 다르다. */
	NotEqual UMETA(DisplayName = "!="),
};

/** 반올림하지 않은 값끼리 비교한다. 예: 대상 체력 <= 최대 체력의 30% */
UCLASS(meta = (DisplayName = "비교"))
class SYNCHROPOST_API UCombatCondition_Compare : public UCombatCondition
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	virtual bool Check(const FEffectExecution& Execution, const AActor* Target) const override;

	// ======================================== PROPERTIES ========================================
public:
	UPROPERTY(EditAnywhere, Instanced, Category = "Condition")
	TObjectPtr<UCombatValue> A;

	UPROPERTY(EditAnywhere, Category = "Condition")
	ECombatCompare Compare = ECombatCompare::GreaterOrEqual;

	UPROPERTY(EditAnywhere, Instanced, Category = "Condition")
	TObjectPtr<UCombatValue> B;
};

/** 걸려 있는 상태의 태그로 판단한다. 유닛이 아니면 태그가 없는 것으로 본다 */
UCLASS(meta = (DisplayName = "태그"))
class SYNCHROPOST_API UCombatCondition_Tag : public UCombatCondition
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	virtual bool Check(const FEffectExecution& Execution, const AActor* Target) const override;

	// ======================================== PROPERTIES ========================================
public:
	UPROPERTY(EditAnywhere, Category = "Condition")
	ECombatValueOwner Owner = ECombatValueOwner::Target;

	UPROPERTY(EditAnywhere, Category = "Condition")
	FGameplayTagQuery Query;
};

/** 대상이 원인 제공자에게 무엇인가. 죽은 유닛도 진영으로 판단한다. 원인 제공자가 없으면 거짓 */
UCLASS(meta = (DisplayName = "관계"))
class SYNCHROPOST_API UCombatCondition_Relation : public UCombatCondition
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	virtual bool Check(const FEffectExecution& Execution, const AActor* Target) const override;

	// ======================================== PROPERTIES ========================================
public:
	// 하나라도 해당하면 참. EmptyTile은 의미 없음
	UPROPERTY(EditAnywhere, Category = "Condition", meta = (Bitmask, BitmaskEnum = "/Script/SynchroPost.ESkillTargetFlags"))
	int32 RelationMask = static_cast<int32>(ESkillTargetFlags::Enemy);
};

/** 전부 참이어야 참 (AND) */
UCLASS(meta = (DisplayName = "모두"))
class SYNCHROPOST_API UCombatCondition_All : public UCombatCondition
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	virtual bool Check(const FEffectExecution& Execution, const AActor* Target) const override;

	// ======================================== PROPERTIES ========================================
public:
	UPROPERTY(EditAnywhere, Instanced, Category = "Condition")
	TArray<TObjectPtr<UCombatCondition>> Conditions;
};

/** 하나라도 참이면 참 (OR). 목록이 비어 있으면 거짓 */
UCLASS(meta = (DisplayName = "하나라도"))
class SYNCHROPOST_API UCombatCondition_Any : public UCombatCondition
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	virtual bool Check(const FEffectExecution& Execution, const AActor* Target) const override;

	// ======================================== PROPERTIES ========================================
public:
	UPROPERTY(EditAnywhere, Instanced, Category = "Condition")
	TArray<TObjectPtr<UCombatCondition>> Conditions;
};

UCLASS(meta = (DisplayName = "아님"))
class SYNCHROPOST_API UCombatCondition_Not : public UCombatCondition
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	virtual bool Check(const FEffectExecution& Execution, const AActor* Target) const override;

	// ======================================== PROPERTIES ========================================
public:
	UPROPERTY(EditAnywhere, Instanced, Category = "Condition")
	TObjectPtr<UCombatCondition> Condition;
};

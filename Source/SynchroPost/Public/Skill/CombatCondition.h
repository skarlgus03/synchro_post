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

/**
 * 지금 걸려 있는 상태(독, 기절 등)를 태그로 검사한다. 같은 스킬의 앞 Effect가 방금 건 것도 포함한다.
 * 유닛이 아니면 태그가 없는 것으로 본다
 */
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

/**
 * 스킬을 쓰는 순간 이 조건이 참이었나. 지금 상태를 다시 보지 않으므로 앞 Effect가 독을 걸거나 풀어도 결과가 같다.
 * 지금 상태를 보려면 "태그" 조건을 쓴다.
 */
UCLASS(meta = (DisplayName = "시전 시 조건이 참이었음"))
class SYNCHROPOST_API UCombatCondition_CastConditionMet : public UCombatCondition
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	virtual bool Check(const FEffectExecution& Execution, const AActor* Target) const override { return Execution.MetCastConditions.Contains(CastConditionName); }

	// ======================================== PROPERTIES ========================================
public:
	// Cast Conditions에 적은 이름. 발동 방식의 이름도 된다 (예: Manual = 직접 쓴 스킬)
	UPROPERTY(EditAnywhere, Category = "Condition")
	FName CastConditionName;
};

/** 사건을 일으킨 것의 종류. */
UENUM(BlueprintType)
enum class ECombatIncidentSource : uint8
{
	/** 스킬. 직접 쓴 것과 자동 발동 둘 다. */
	Skill UMETA(DisplayName = "Skill"),

	/** 걸려 있는 상태이상. 화상 피해, 가시 갑옷 등. */
	State UMETA(DisplayName = "State"),
};

/** 자동 발동을 일으킨 사건이 무엇에서 났나. 예: 화상 피해에는 반격하지 않음 = Skill. 직접 쓴 스킬과 턴 사건이면 거짓 */
UCLASS(meta = (DisplayName = "사건의 출처"))
class SYNCHROPOST_API UCombatCondition_IncidentSource : public UCombatCondition
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	virtual bool Check(const FEffectExecution& Execution, const AActor* Target) const override;

	// ======================================== PROPERTIES ========================================
public:
	UPROPERTY(EditAnywhere, Category = "Condition")
	ECombatIncidentSource IncidentSource = ECombatIncidentSource::Skill;
};

/** 기준값을 어느 쪽으로 넘어야 하나. */
UENUM(BlueprintType)
enum class ECombatCrossDirection : uint8
{
	/** 기준보다 작다가 기준 이상이 됐다. */
	Rise UMETA(DisplayName = "Rise"),

	/** 기준보다 크다가 기준 이하가 됐다. */
	Fall UMETA(DisplayName = "Fall"),
};

/**
 * 자동 발동을 일으킨 사건으로 당한 쪽의 스택이 기준을 넘었나. 이미 넘어 있었으면 거짓이라 "됐을 때 한 번"이 된다.
 * 예: 화상이 5스택이 되면 폭발. 직접 쓴 스킬이면 거짓
 */
UCLASS(meta = (DisplayName = "이번에 스택이 N을 넘었음"))
class SYNCHROPOST_API UCombatCondition_StackCrossed : public UCombatCondition
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	virtual bool Check(const FEffectExecution& Execution, const AActor* Target) const override;

	// ======================================== PROPERTIES ========================================
public:
	// 정확히 이 태그만 센다 (하위 태그 제외)
	UPROPERTY(EditAnywhere, Category = "Condition", meta = (Categories = "StatusEffect"))
	FGameplayTag StateTag;

	UPROPERTY(EditAnywhere, Category = "Condition")
	ECombatCrossDirection Direction = ECombatCrossDirection::Rise;

	UPROPERTY(EditAnywhere, Category = "Condition")
	FEffectNumber Threshold = 1;
};

/**
 * 자동 발동을 일으킨 사건으로 당한 쪽의 체력이 최대 체력의 N%를 넘었나. 이미 넘어 있었으면 거짓이다.
 * 예: 체력이 30% 이하가 되면 보호막. 유닛이 아니거나 직접 쓴 스킬이면 거짓
 */
UCLASS(meta = (DisplayName = "이번에 체력이 N%를 넘었음"))
class SYNCHROPOST_API UCombatCondition_HealthCrossed : public UCombatCondition
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	virtual bool Check(const FEffectExecution& Execution, const AActor* Target) const override;

	// ======================================== PROPERTIES ========================================
public:
	UPROPERTY(EditAnywhere, Category = "Condition")
	ECombatCrossDirection Direction = ECombatCrossDirection::Fall;

	// 최대 체력의 비율. 0.1% 단위 (300 = 30%)
	UPROPERTY(EditAnywhere, Category = "Condition", meta = (EffectUnit = "Percent"))
	FEffectNumber Threshold = 300;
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

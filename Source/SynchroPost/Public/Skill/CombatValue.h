#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "GameplayTagContainer.h"
#include "Math/StatMath.h"
#include "Skill/EffectExecution.h"
#include "CombatValue.generated.h"

/**
 * 숫자를 돌려주는 부품. 서로 끼워 계산식을 만든다. 서버의 전투 판정에서만 쓴다.
 * DA에 들어 있어 여러 유닛이 공유하므로 실행 중에 자기 멤버를 바꾸지 않는다.
 */
UCLASS(Abstract, EditInlineNew, DefaultToInstanced)
class SYNCHROPOST_API UCombatValue : public UObject
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	// 부품을 쓰는 쪽(Effect)이 부른다. 반올림은 여기서 한 번만 한다
	int32 Resolve(const FEffectExecution& Execution, const AActor* Target) const;

	// 반올림하지 않은 값. 부품끼리와 비교 조건이 부른다
	virtual double Evaluate(const FEffectExecution& Execution, const AActor* Target) const PURE_VIRTUAL(UCombatValue::Evaluate, return 0.0;);

	// 칸이 비어 있으면 경고하고 0
	static double EvaluateOrZero(const UCombatValue* Value, const FEffectExecution& Execution, const AActor* Target);
};

UCLASS(meta = (DisplayName = "고정"))
class SYNCHROPOST_API UCombatValue_Fixed : public UCombatValue
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	virtual double Evaluate(const FEffectExecution& Execution, const AActor* Target) const override;

	// ======================================== PROPERTIES ========================================
public:
	UPROPERTY(EditAnywhere, Category = "Value")
	FEffectNumber Number;
};

/** 파라미터의 숫자를 단위와 상관없이 그대로 읽는다. 피해량이 아니라 비교에 쓴다. 예: 약화의 세기 = 감소율 */
UCLASS(meta = (DisplayName = "파라미터 그대로"))
class SYNCHROPOST_API UCombatValue_RawParam : public UCombatValue
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	virtual double Evaluate(const FEffectExecution& Execution, const AActor* Target) const override;

	// ======================================== PROPERTIES ========================================
public:
	UPROPERTY(EditAnywhere, Category = "Value", meta = (EffectUnit = "Any"))
	FEffectNumber Number;
};

UCLASS(meta = (DisplayName = "스탯 비례"))
class SYNCHROPOST_API UCombatValue_Stat : public UCombatValue
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	virtual double Evaluate(const FEffectExecution& Execution, const AActor* Target) const override;

	// ======================================== PROPERTIES ========================================
public:
	UPROPERTY(EditAnywhere, Category = "Value")
	ECombatValueOwner Owner = ECombatValueOwner::Instigator;

	UPROPERTY(EditAnywhere, Category = "Value", meta = (Categories = "Stat"))
	FGameplayTag StatTag;

	// 0.1% 단위. 1000 = 100%
	UPROPERTY(EditAnywhere, Category = "Value", meta = (EffectUnit = "Percent"))
	FEffectNumber Percent = StatMath::PercentScale;
};

/** 체력 부품이 읽는 값. */
UENUM(BlueprintType)
enum class ECombatHealthType : uint8
{
	/** 지금 체력. */
	Current UMETA(DisplayName = "Current"),

	/** 최대 체력에서 모자란 만큼. 유닛이 아니면 0이다. */
	Missing UMETA(DisplayName = "Missing"),
};

// 최대 체력 비례는 스탯 비례(MaxHealth)로 한다
UCLASS(meta = (DisplayName = "체력"))
class SYNCHROPOST_API UCombatValue_Health : public UCombatValue
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	virtual double Evaluate(const FEffectExecution& Execution, const AActor* Target) const override;

	// ======================================== PROPERTIES ========================================
public:
	UPROPERTY(EditAnywhere, Category = "Value")
	ECombatValueOwner Owner = ECombatValueOwner::Target;

	UPROPERTY(EditAnywhere, Category = "Value")
	ECombatHealthType HealthType = ECombatHealthType::Current;

	// 0.1% 단위. 1000 = 100%
	UPROPERTY(EditAnywhere, Category = "Value", meta = (EffectUnit = "Percent"))
	FEffectNumber Percent = StatMath::PercentScale;
};

UCLASS(meta = (DisplayName = "상태 스택"))
class SYNCHROPOST_API UCombatValue_StateStack : public UCombatValue
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	virtual double Evaluate(const FEffectExecution& Execution, const AActor* Target) const override;

	// 상태이상을 가질 수 없는 액터는 0
	static int32 GetStacks(const AActor* Actor, const FGameplayTag& StateTag);

	// ======================================== PROPERTIES ========================================
public:
	UPROPERTY(EditAnywhere, Category = "Value")
	ECombatValueOwner Owner = ECombatValueOwner::Target;

	// 정확히 이 태그만 센다 (하위 태그 제외)
	UPROPERTY(EditAnywhere, Category = "Value", meta = (Categories = "StatusEffect"))
	FGameplayTag StateTag;
};

/**
 * 이 본체를 실행한 상태 자신의 스택 수. 상태이상 DA에서만 쓴다 (스킬이면 0).
 * 두 사람이 건 화상이 각자 자기 스택만큼 피해를 주려면 "상태 스택"이 아니라 이것을 쓴다: 상태 스택은 둘을 합친 수다
 */
UCLASS(meta = (DisplayName = "이 상태의 스택"))
class SYNCHROPOST_API UCombatValue_SourceStateStack : public UCombatValue
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	virtual double Evaluate(const FEffectExecution& Execution, const AActor* Target) const override;
};

USTRUCT(BlueprintType)
struct FCombatStatePercent
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Value", meta = (Categories = "StatusEffect"))
	FGameplayTag StateTag;

	// 이 상태가 걸려 있으면 더하는 비율. 0.1% 단위 (1000 = 100%)
	UPROPERTY(EditAnywhere, Category = "Value", meta = (EffectUnit = "Percent"))
	FEffectNumber Percent;

	// 켜면 비율에 스택 수를 곱한다
	UPROPERTY(EditAnywhere, Category = "Value")
	bool bPerStack = false;
};

/** 기준 값 × (걸려 있는 상태들의 비율 합) */
UCLASS(meta = (DisplayName = "상태별 표"))
class SYNCHROPOST_API UCombatValue_StateTable : public UCombatValue
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	virtual double Evaluate(const FEffectExecution& Execution, const AActor* Target) const override;

	// ======================================== PROPERTIES ========================================
public:
	// 누구에게 걸린 상태를 보는가
	UPROPERTY(EditAnywhere, Category = "Value")
	ECombatValueOwner Owner = ECombatValueOwner::Target;

	UPROPERTY(EditAnywhere, Instanced, Category = "Value")
	TObjectPtr<UCombatValue> Base;

	UPROPERTY(EditAnywhere, Category = "Value")
	TArray<FCombatStatePercent> States;
};

/** 앞 Effect 줄이 "기록 이름"으로 남긴 값. 아직 없으면 0 */
UCLASS(meta = (DisplayName = "기록값"))
class SYNCHROPOST_API UCombatValue_Recorded : public UCombatValue
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	virtual double Evaluate(const FEffectExecution& Execution, const AActor* Target) const override;

	// ======================================== PROPERTIES ========================================
public:
	UPROPERTY(EditAnywhere, Category = "Value")
	FName RecordName;

	// 0.1% 단위. 1000 = 100%. 예: 준 피해의 절반만큼 회복 = 500
	UPROPERTY(EditAnywhere, Category = "Value", meta = (EffectUnit = "Percent"))
	FEffectNumber Percent = StatMath::PercentScale;
};

/** 앞 Effect 줄의 결과 개수 */
UCLASS(meta = (DisplayName = "결과 수"))
class SYNCHROPOST_API UCombatValue_ResultCount : public UCombatValue
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	virtual double Evaluate(const FEffectExecution& Execution, const AActor* Target) const override;

	// ======================================== PROPERTIES ========================================
public:
	// 비우면 앞의 모든 줄을 센다
	UPROPERTY(EditAnywhere, Category = "Value")
	FName EffectName;

	UPROPERTY(EditAnywhere, Category = "Value")
	EEffectResultCount CountType = EEffectResultCount::All;
};

/** 맞는 범위 안의 대상 수. 자동 발동의 조건에 쓰면 "맞을 적이 있을 때만"을 만든다 (>= 1) */
UCLASS(meta = (DisplayName = "맞는 대상 수"))
class SYNCHROPOST_API UCombatValue_TargetCount : public UCombatValue
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	virtual double Evaluate(const FEffectExecution& Execution, const AActor* Target) const override;
};

/** 자동 발동을 일으킨 사건에서 실제로 바뀐 체력이나 스택의 크기. 예: 받은 피해의 절반을 돌려줌. 직접 쓴 스킬이면 0 */
UCLASS(meta = (DisplayName = "사건의 결과 값"))
class SYNCHROPOST_API UCombatValue_IncidentAmount : public UCombatValue
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	virtual double Evaluate(const FEffectExecution& Execution, const AActor* Target) const override;

	// ======================================== PROPERTIES ========================================
public:
	// 상태 사건에서 이 상태의 스택만 센다. 비우면 그 사건의 모든 상태. 체력 사건은 이 칸을 보지 않는다
	UPROPERTY(EditAnywhere, Category = "Value", meta = (Categories = "StatusEffect"))
	FGameplayTag StateTag;

	// 0.1% 단위. 1000 = 100%
	UPROPERTY(EditAnywhere, Category = "Value", meta = (EffectUnit = "Percent"))
	FEffectNumber Percent = StatMath::PercentScale;
};

UCLASS(meta = (DisplayName = "합"))
class SYNCHROPOST_API UCombatValue_Sum : public UCombatValue
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	virtual double Evaluate(const FEffectExecution& Execution, const AActor* Target) const override;

	// ======================================== PROPERTIES ========================================
public:
	UPROPERTY(EditAnywhere, Instanced, Category = "Value")
	TArray<TObjectPtr<UCombatValue>> Values;
};

/** 목록이 비어 있으면 0 */
UCLASS(meta = (DisplayName = "곱"))
class SYNCHROPOST_API UCombatValue_Multiply : public UCombatValue
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	virtual double Evaluate(const FEffectExecution& Execution, const AActor* Target) const override;

	// ======================================== PROPERTIES ========================================
public:
	UPROPERTY(EditAnywhere, Instanced, Category = "Value")
	TArray<TObjectPtr<UCombatValue>> Values;
};

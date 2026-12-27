#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "Skill/EffectExecution.h"
#include "PresentationCondition.generated.h"

struct FEffectSetNames;

/**
 * 연출 분기의 조건. 각 기기에서 돌기 때문에 서버가 보낸 이벤트 내용만 읽고 지금 게임 상태는 읽지 않는다.
 * 쓰기 전 상황은 시전 시 조건으로, 쓴 뒤 결과는 결과 수로 가른다.
 */
UCLASS(Abstract, EditInlineNew, DefaultToInstanced)
class SYNCHROPOST_API UPresentationCondition : public UObject
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	virtual bool Check(const FEffectEventPayload& Payload) const PURE_VIRTUAL(UPresentationCondition::Check, return false;);

	// DA를 저장할 때의 검사. KnownNames = 이 DA에 있는 이름
	virtual void CollectErrors(const FEffectSetNames& KnownNames, TArray<FText>& OutErrors) const {}
};

/** 스킬을 쓰는 순간 이 조건이 참이었나. 서버가 검사한 결과를 읽는다. */
UCLASS(DisplayName = "시전 시 조건이 참이었음")
class SYNCHROPOST_API UPresentationCondition_CastConditionMet : public UPresentationCondition
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	virtual bool Check(const FEffectEventPayload& Payload) const override { return Payload.MetCastConditions.Contains(CastConditionName); }
	virtual void CollectErrors(const FEffectSetNames& KnownNames, TArray<FText>& OutErrors) const override;

	// ======================================== PROPERTIES ========================================
public:
	// Cast Conditions에 적은 이름. 발동 방식의 이름도 된다 (예: Manual = 직접 쓴 스킬)
	UPROPERTY(EditAnywhere, Category = "Condition")
	FName CastConditionName;
};

/** Effect의 결과가 N개 이상인가. 대상이 여럿이면 합쳐서 센다. */
UCLASS(DisplayName = "결과 수")
class SYNCHROPOST_API UPresentationCondition_ResultCount : public UPresentationCondition
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	virtual bool Check(const FEffectEventPayload& Payload) const override
	{
		return EffectRecords::CountResults(Payload.Records, EffectName, CountType) >= MinCount;
	}
	virtual void CollectErrors(const FEffectSetNames& KnownNames, TArray<FText>& OutErrors) const override;

	// ======================================== PROPERTIES ========================================
public:
	// 비우면 모든 줄
	UPROPERTY(EditAnywhere, Category = "Condition")
	FName EffectName;

	UPROPERTY(EditAnywhere, Category = "Condition")
	EEffectResultCount CountType = EEffectResultCount::All;

	UPROPERTY(EditAnywhere, Category = "Condition", meta = (ClampMin = "1"))
	int32 MinCount = 1;
};

/** 안쪽 조건의 반대. */
UCLASS(DisplayName = "아님")
class SYNCHROPOST_API UPresentationCondition_Not : public UPresentationCondition
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	virtual bool Check(const FEffectEventPayload& Payload) const override
	{
		return Condition != nullptr && Condition->Check(Payload) == false;
	}
	virtual void CollectErrors(const FEffectSetNames& KnownNames, TArray<FText>& OutErrors) const override;

	// ======================================== PROPERTIES ========================================
public:
	UPROPERTY(EditAnywhere, Instanced, Category = "Condition")
	TObjectPtr<UPresentationCondition> Condition;
};

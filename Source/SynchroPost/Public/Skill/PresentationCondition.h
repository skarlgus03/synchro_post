#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "Skill/EffectExecution.h"
#include "PresentationCondition.generated.h"

/**
 * 연출 분기의 조건. 각 기기에서 돌기 때문에 서버가 보낸 이벤트 내용만 읽고 지금 게임 상태는 읽지 않는다.
 * 쓰기 전 상황은 시전 표시로, 쓴 뒤 결과는 결과 수로 가른다.
 */
UCLASS(Abstract, EditInlineNew, DefaultToInstanced)
class SYNCHROPOST_API UPresentationCondition : public UObject
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	virtual bool Check(const FEffectEventPayload& Payload) const PURE_VIRTUAL(UPresentationCondition::Check, return false;);

	// DA를 저장할 때의 검사. KnownEffectNames = 이 DA의 Effect 줄 이름
	virtual void CollectErrors(const TSet<FName>& KnownEffectNames, TArray<FText>& OutErrors) const {}
};

/** 서버가 시전할 때 이 표시를 남겼나. */
UCLASS(DisplayName = "시전 표시 있음")
class SYNCHROPOST_API UPresentationCondition_CastMark : public UPresentationCondition
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	virtual bool Check(const FEffectEventPayload& Payload) const override { return Payload.CastMarks.Contains(Mark); }

	// ======================================== PROPERTIES ========================================
public:
	UPROPERTY(EditAnywhere, Category = "Condition")
	FName Mark;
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
	virtual void CollectErrors(const TSet<FName>& KnownEffectNames, TArray<FText>& OutErrors) const override;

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
	virtual void CollectErrors(const TSet<FName>& KnownEffectNames, TArray<FText>& OutErrors) const override;

	// ======================================== PROPERTIES ========================================
public:
	UPROPERTY(EditAnywhere, Instanced, Category = "Condition")
	TObjectPtr<UPresentationCondition> Condition;
};

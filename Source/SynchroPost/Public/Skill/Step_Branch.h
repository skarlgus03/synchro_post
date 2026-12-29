#pragma once

#include "CoreMinimal.h"
#include "Skill/PresentationStep.h"
#include "Step_Branch.generated.h"

class UPresentationCondition;

USTRUCT()
struct FPresentationBranchCase
{
	GENERATED_BODY()

	// 비어 있으면 고르지 않는다
	UPROPERTY(EditAnywhere, Instanced, Category = "Branch")
	TObjectPtr<UPresentationCondition> Condition;

	UPROPERTY(EditAnywhere, Instanced, Category = "Branch")
	TArray<TObjectPtr<UPresentationStep>> Steps;
};

/**
 * 갈래 중 위에서부터 처음 맞는 하나만 실행한다. 맞는 것이 없으면 "그 외".
 * 대본을 시작할 때 대본이 고른 갈래의 Step으로 바꿔 넣으므로 이 Step 자체는 실행되지 않는다.
 * 고르지 않은 갈래의 결과 표시 Step은 결과를 맡지 않는다.
 */
UCLASS(DisplayName = "분기")
class SYNCHROPOST_API UStep_Branch : public UPresentationStep
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	const TArray<TObjectPtr<UPresentationStep>>& ChooseSteps(const FEffectEventPayload& Payload) const;

	// 모든 갈래의 Step. 안쪽 분기와 그 안까지 들어간다
	void CollectNestedSteps(TArray<const UPresentationStep*>& OutSteps) const;

	virtual void CollectErrors(const FEffectSetNames& KnownNames, TArray<FText>& OutErrors) const override;

	// ======================================== PROPERTIES ========================================
public:
	UPROPERTY(EditAnywhere, Category = "Branch")
	TArray<FPresentationBranchCase> Cases;

	// 그 외. 비우면 건너뛴다
	UPROPERTY(EditAnywhere, Instanced, Category = "Branch")
	TArray<TObjectPtr<UPresentationStep>> ElseSteps;
};

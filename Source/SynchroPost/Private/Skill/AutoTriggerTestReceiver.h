#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Grid/GridTrigger.h"
#include "Types/SPGameFlowStructure.h"
#include "AutoTriggerTestReceiver.generated.h"

/** 자동화 테스트 전용. 그리드 트리거가 발동하면 정해 둔 일을 하고, 전투 결과를 기억한다. */
UCLASS(NotBlueprintable, NotPlaceable, Transient, HideDropdown)
class AAutoTriggerTestReceiver : public AActor, public IGridTriggerReceiver
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	virtual bool ReceiveGridTrigger_Implementation(const FGridTriggerContext& Context) override
	{
		return OnTriggered && OnTriggered();
	}

	UFUNCTION()
	void HandleCombatEnd(ECombatResult Result) { CombatResult = Result; }

	// ======================================== PROPERTIES ========================================
public:
	TFunction<bool()> OnTriggered;
	TOptional<ECombatResult> CombatResult;
};

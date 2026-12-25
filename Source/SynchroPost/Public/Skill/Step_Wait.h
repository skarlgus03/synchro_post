#pragma once

#include "CoreMinimal.h"
#include "Skill/PresentationStep.h"
#include "Step_Wait.generated.h"

/** N초 기다린다. 연출 템포 조절용. */
UCLASS(DisplayName = "대기")
class SYNCHROPOST_API UStep_Wait : public UPresentationStep
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	virtual void Abort() override;
	virtual float GetExpectedSeconds() const override { return Seconds; }

protected:
	virtual void Start() override;

	// ======================================== PROPERTIES ========================================
public:
	// 몇 초 기다릴지 정합니다. 최소 0.0초. 0이면 바로 다음 스텝으로 넘어갑니다.
	UPROPERTY(EditAnywhere, Category = "대기", meta = (ClampMin = "0.0"))
	float Seconds = 0.5f;

private:
	FTimerHandle TimerHandle;
};

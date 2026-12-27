#pragma once

#include "CoreMinimal.h"
#include "CombatEffectSet.generated.h"

class AActor;
class UCombatCondition;
class UCombatEffect;
class UPresentationStep;
struct FEffectExecution;

/** 스킬을 쓰는 순간 한 번만 검사하는 조건. 참이었으면 이름이 남고, 뒤의 Effect와 연출이 그 이름을 읽는다. */
USTRUCT(BlueprintType)
struct FCombatCastCondition
{
	GENERATED_BODY()

	// 이 조건을 부르는 이름 (예: Poisoned). "시전 시 조건이 참이었음"에 이 이름을 적어서 쓴다. 발동 방식의 이름(Manual 등)과 겹치면 안 된다
	UPROPERTY(EditAnywhere, Category = "Cast Condition")
	FName Name;

	// 검사할 내용 (예: 대상에게 독이 있음).
	// 대상(Target)은 첫 번째로 찍은 칸의 유닛 하나다. 광역기에서 맞은 적마다 따로 보려면 여기 말고 Effect의 조건에 적는다.
	// 빈 칸을 찍으면 대상이 없다
	UPROPERTY(EditAnywhere, Instanced, Category = "Cast Condition")
	TObjectPtr<UCombatCondition> Condition;
};

/**
 * 한 번 발동했을 때 벌어지는 일 한 벌. 스킬·상태이상·설치물 DA가 같이 쓴다.
 * 셋은 이름으로 서로를 가리키므로 같이 다닌다: 연출은 EffectName을, Effect 조건과 연출 분기는 시전 시 조건을 읽는다.
 */
USTRUCT(BlueprintType)
struct SYNCHROPOST_API FCombatEffectSet
{
	GENERATED_BODY()

	// 시전 시 조건을 검사하고 Effect를 위에서부터 실행한다. 서버 전용. BaseTarget은 없을 수 있다
	void S_Execute(FEffectExecution& Execution, const AActor* BaseTarget) const;

	// 스킬을 쓰는 순간, Effect를 실행하기 전에 한 번만 검사한다. 이번 스킬이 건 독 때문에 결과가 바뀌지 않는다.
	// 예: "이미 독에 걸려 있던 적이면 추가 피해". 쓰기 전 상황으로 갈라야 할 때만 적는다
	UPROPERTY(EditAnywhere, Category = "Effect Set")
	TArray<FCombatCastCondition> CastConditions;

	// 무엇을 하나. 위에서부터 차례대로
	UPROPERTY(EditAnywhere, Instanced, Category = "Effect Set")
	TArray<TObjectPtr<UCombatEffect>> Effects;

	// 무엇을 보여주나. 위에서부터 차례대로. 비우면 결과만 바로 보여준다
	UPROPERTY(EditAnywhere, Instanced, Category = "Effect Set")
	TArray<TObjectPtr<UPresentationStep>> PresentationSteps;
};

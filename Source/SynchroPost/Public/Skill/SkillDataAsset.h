
#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Types/SPSkillStructure.h"
#include "SkillDataAsset.generated.h"

class UCombatPresentation;
class UCombatEffect;
class USkillActivation;

/*
* 스킬 하나의 정의. 데이터 + 효과 + 연출 대본
*/
UCLASS()
class SYNCHROPOST_API USkillDataAsset : public UPrimaryDataAsset
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif

	// ======================================== PROPERTIES ========================================
public:
	// 이름, 타게팅
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skill|Data")
	FSkillData SkillData;

	// 어떻게 발동하나. 수동은 하나까지
	UPROPERTY(EditAnywhere, Instanced, BlueprintReadOnly, Category = "Skill|Activation")
	TArray<TObjectPtr<USkillActivation>> Activations;

	// 무엇을 하는지, 위에서부터 차례대로 실행됨.
	UPROPERTY(EditAnywhere, Instanced, BlueprintReadOnly, Category = "Skill|Effect")
	TArray<TObjectPtr<UCombatEffect>> Effects;

	// 스킬 연출 대본
	UPROPERTY(EditAnywhere, Instanced, BlueprintReadOnly, Category = "Skill|Presentation")
	TObjectPtr<UCombatPresentation> Presentation;
};

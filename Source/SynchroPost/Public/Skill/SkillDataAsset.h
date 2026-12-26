
#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Types/SPSkillStructure.h"
#include "SkillDataAsset.generated.h"

class UCombatPresentation;
class UCombatEffect;
class UCombatHitArea;
class USkillActivation;
class UTexture2D;

/*
* 스킬 하나의 정의: 표시 정보, 발동 방식, 맞는 범위, 효과, 연출 대본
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
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skill|Display")
	FText SkillName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skill|Display")
	TObjectPtr<UTexture2D> SkillIcon;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skill|Display", meta = (MultiLine = true))
	FText Description;

	// 이름으로 가리켜 쓰는 수치. 업그레이드로 바꿀 값, 여러 칸이 같이 쓰는 값만 적는다
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skill|Params")
	TMap<FName, FSkillParam> Params;

	// 어떻게 발동하나. 수동은 하나까지
	UPROPERTY(EditAnywhere, Instanced, BlueprintReadOnly, Category = "Skill|Activation")
	TArray<TObjectPtr<USkillActivation>> Activations;

	// 기준 칸에서 누가 맞나. 모든 발동 방식이 같이 쓴다
	UPROPERTY(EditAnywhere, Instanced, BlueprintReadOnly, Category = "Skill|Hit Area")
	TObjectPtr<UCombatHitArea> HitArea;

	// 무엇을 하는지, 위에서부터 차례대로 실행됨.
	UPROPERTY(EditAnywhere, Instanced, BlueprintReadOnly, Category = "Skill|Effect")
	TArray<TObjectPtr<UCombatEffect>> Effects;

	// 스킬 연출 대본
	UPROPERTY(EditAnywhere, Instanced, BlueprintReadOnly, Category = "Skill|Presentation")
	TObjectPtr<UCombatPresentation> Presentation;
};

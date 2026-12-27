
#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Skill/CombatEffectSet.h"
#include "Types/SPSkillStructure.h"
#include "SkillDataAsset.generated.h"

class UCombatHitArea;
class USkillActivation;
class UTexture2D;

/*
* 스킬 하나의 정의: 표시 정보, 발동 방식, 맞는 범위, 벌어지는 일(효과 + 연출)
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

	// 발동하면 벌어지는 일. 모든 발동 방식이 같이 쓴다.
	// 카테고리는 FCombatEffectSet 안쪽과 같아야 한다. 다르면 디테일 창에 같은 내용이 두 번 나온다
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Effect Set", meta = (ShowOnlyInnerProperties))
	FCombatEffectSet EffectSet;
};

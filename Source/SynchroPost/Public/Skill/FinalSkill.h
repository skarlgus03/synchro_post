#pragma once

#include "CoreMinimal.h"
#include "Skill/CombatEffectSet.h"
#include "Types/SPSkillStructure.h"
#include "FinalSkill.generated.h"

class UCombatHitArea;
class USkillActivation;
class USkillActivation_Manual;
class USkillDataAsset;
class UTexture2D;

/**
 * 스킬의 최종 모습. 실행·조준·연출·버튼은 스킬 DA가 아니라 이것을 읽는다. DA는 여러 유닛이 같이 써서 고칠 수 없기 때문이다.
 * 부품은 DA의 것을 가리키기만 한다. 실행 중에 자기 멤버를 바꾸지 않으므로 복사하지 않아도 된다.
 */
USTRUCT()
struct SYNCHROPOST_API FFinalSkill
{
	GENERATED_BODY()

	static FFinalSkill FromAsset(const USkillDataAsset& SkillAsset);

	// 수동 발동 방식. 자동 발동만 있는 스킬이면 nullptr
	const USkillActivation_Manual* GetManualActivation() const;

	UPROPERTY(Transient)
	FText SkillName;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> SkillIcon;

	UPROPERTY(Transient)
	TMap<FName, FSkillParam> Params;

	UPROPERTY(Transient)
	TArray<TObjectPtr<USkillActivation>> Activations;

	UPROPERTY(Transient)
	TObjectPtr<UCombatHitArea> HitArea;

	UPROPERTY(Transient)
	FCombatEffectSet EffectSet;
};

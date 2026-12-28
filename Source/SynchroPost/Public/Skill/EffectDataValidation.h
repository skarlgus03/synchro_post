#pragma once

#include "CoreMinimal.h"
#include "Types/SPSkillStructure.h"

class UCombatHitArea;
struct FAutoTrigger;
struct FCombatEffectSet;

// 이 DA 안에서 이름으로 가리킬 수 있는 것. 연출 Step과 조건의 저장 검사가 읽는다
struct FEffectSetNames
{
	TSet<FName> EffectNames;
	TSet<FName> CastConditions;
};

#if WITH_EDITOR
/** Effect를 가진 DA의 저장 검사. 스킬·상태이상 DA가 같이 쓴다. */
namespace EffectDataValidation
{
	/**
	 * 이름이 비거나 겹치는지, 연출이 없는 이름을 가리키는지 본다.
	 * OutNames.CastConditions에는 발동 방식의 이름을 미리 넣어 온다. 이 함수가 Effect와 시전 시 조건의 이름을 더한다.
	 */
	void CollectEffectSetErrors(const FCombatEffectSet& EffectSet, FEffectSetNames& OutNames, TArray<FText>& OutErrors);

	// 발동할 수 없는 사건·역할·기준의 조합과, 방향이 없는데 돌리는 범위를 본다. HitArea는 없을 수 있다. TriggerName은 오류에 적을 이름
	void CollectTriggerErrors(const FAutoTrigger& Trigger, const UCombatHitArea* HitArea, const FText& TriggerName, TArray<FText>& OutErrors);

	/**
	 * Asset에 끼운 부품을 전부 따라가며 숫자 칸의 파라미터 이름과 단위, 서버 조건이 읽는 시전 시 조건을 검사한다.
	 * 부품이 자기를 끼운 객체에 속하지 않으면(저장되지 않거나 복제되지 않는다) 오류를 낸다.
	 * 퍼센트를 적는 FEffectNumber 칸에는 meta = (EffectUnit = "Percent")를 붙인다. 없으면 숫자를 그대로 쓰는 칸으로 본다. "Any"면 단위를 보지 않는다.
	 */
	void CollectReferenceErrors(const UObject& Asset, const TMap<FName, FSkillParam>& Params, const TSet<FName>& CastConditions, TArray<FText>& OutErrors);
}
#endif

#pragma once

#include "CoreMinimal.h"
#include "Skill/SkillTargetRules.h"

class UGridManager;

/**
 * 누가 어디서 겨누는가. 찍기 규칙과 맞는 범위가 읽는다.
 * 서버의 판정과 클라의 미리보기가 같은 함수를 쓰므로 복제된 값만 담는다. 한 호출 안에서 쓰고 버린다.
 */
struct SYNCHROPOST_API FCombatTargetingContext
{
	const UGridManager* Grid = nullptr;

	// 없을 수 있다 (주인 없는 함정)
	const AActor* Caster = nullptr;
	FIntPoint CasterCoordinate = FIntPoint::ZeroValue;
	EFaction CasterFaction = EFaction::Neutral;

	// 출처의 최종 파라미터. 없으면 숫자 칸에 적힌 값만 쓴다
	const TMap<FName, int32>* Params = nullptr;
	const UObject* SourceAsset = nullptr;

	int32 ResolveNumber(const FEffectNumber& Number) const;

	// 이 칸에 있는 것이 시전자에게 무엇인가. 빈 칸과 그리드 밖은 None
	ETargetRelation GetRelationAt(const FIntPoint& Coord) const;
};

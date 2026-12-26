#include "Skill/CombatTargetingContext.h"
#include "Framework/GridManager.h"

int32 FCombatTargetingContext::ResolveNumber(const FEffectNumber& Number) const
{
	return Params != nullptr ? Number.Resolve(*Params, SourceAsset) : Number.Value;
}

ETargetRelation FCombatTargetingContext::GetRelationAt(const FIntPoint& Coord) const
{
	// GetUnitAt이 아니라 GetOccupantAt — 장애물도 판정 대상
	return Grid != nullptr
		? SkillTargetRules::GetRelation(Grid->GetOccupantAt(Coord), Caster, CasterFaction)
		: ETargetRelation::None;
}

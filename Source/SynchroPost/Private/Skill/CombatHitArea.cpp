#include "Skill/CombatHitArea.h"
#include "Framework/GridManager.h"
#include "Math/GridMath.h"
#include "Skill/CombatTargetingContext.h"
#include "Skill/CombatValue.h"

bool UCombatHitArea::CanHit(ETargetRelation Relation) const
{
	// 빈 칸은 효과를 받을 대상이 없다
	return Relation != ETargetRelation::None && SkillTargetRules::Allows(TargetMask, Relation);
}

TArray<FAffectedTarget> UCombatHitArea::GatherTargets(const FCombatTargetingContext& Context, const TArray<FIntPoint>& Centers) const
{
	TArray<FAffectedTarget> Result;
	TSet<FIntPoint> Visited;
	for (const FIntPoint& Center : Centers)
	{
		for (const FIntPoint& Coord : GetTiles(Context, Center))
		{
			bool bAlreadyVisited = false;
			Visited.Add(Coord, &bAlreadyVisited);
			if (bAlreadyVisited || CanHit(Context.GetRelationAt(Coord)) == false)
			{
				continue;
			}
			FAffectedTarget& Target = Result.AddDefaulted_GetRef();
			Target.Actor = Context.Grid->GetOccupantAt(Coord);
			Target.Coordinate = Coord;
		}
	}
	return Result;
}

TArray<FIntPoint> UCombatHitArea_Pattern::GetTiles(const FCombatTargetingContext& Context, const FIntPoint& Center) const
{
	if (Offsets.IsEmpty())
	{
		return { Center };
	}

	const FIntPoint Direction = bRotateToCasterDirection
		? GridMath::ToCardinalDirection(Center - Context.CasterCoordinate)
		: FIntPoint::ZeroValue;

	TArray<FIntPoint> Result;
	Result.Reserve(Offsets.Num());
	for (const FIntPoint& Offset : Offsets)
	{
		Result.Add(Center + GridMath::RotateOffset(Offset, Direction));
	}
	return Result;
}

TArray<FIntPoint> UCombatHitArea_ByCasterStack::GetTiles(const FCombatTargetingContext& Context, const FIntPoint& Center) const
{
	const bool bReached = UCombatValue_StateStack::GetStacks(Context.Caster, StateTag) >= Context.ResolveNumber(RequiredStacks);
	const UCombatHitArea* Area = bReached ? AreaWhenReached : AreaOtherwise;
	return Area != nullptr ? Area->GetTiles(Context, Center) : TArray<FIntPoint>();
}

bool UCombatHitArea_ByCasterStack::NeedsDirection() const
{
	return (AreaWhenReached != nullptr && AreaWhenReached->NeedsDirection())
		|| (AreaOtherwise != nullptr && AreaOtherwise->NeedsDirection());
}

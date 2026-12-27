#include "Skill/SkillAimRule.h"
#include "Framework/GridManager.h"
#include "Skill/CombatTargetingContext.h"

bool USkillAimRule::CanSelectAll(const FCombatTargetingContext& Context, const TArray<FIntPoint>& SelectedTiles) const
{
	// 개수부터 본다: 클라가 보낸 큰 배열을 그대로 돌지 않게
	if (SelectedTiles.Num() != GetSelectionCount(Context))
	{
		return false;
	}

	// 없는 칸은 점유자가 없어 "빈 칸"으로 통과하므로, 실제 칸 목록에서 나온 것만 받는다
	const TSet<FIntPoint> Selectable(GetSelectableTiles(Context));
	TSet<FIntPoint> Used;
	for (const FIntPoint& Coord : SelectedTiles)
	{
		bool bAlreadyUsed = false;
		Used.Add(Coord, &bAlreadyUsed);
		if (bAlreadyUsed || Selectable.Contains(Coord) == false)
		{
			return false;
		}
	}
	return true;
}

TArray<FIntPoint> USkillAimRule::GetRangeTiles(const FCombatTargetingContext& Context) const
{
	TArray<FIntPoint> Result;
	if (Context.Grid != nullptr)
	{
		for (const FTile& Tile : Context.Grid->GetAllTiles())
		{
			if (IsInRange(Context, Tile.Coordinate))
			{
				Result.Add(Tile.Coordinate);
			}
		}
	}
	return Result;
}

TArray<FIntPoint> USkillAimRule::GetSelectableTiles(const FCombatTargetingContext& Context) const
{
	TArray<FIntPoint> Result;
	if (Context.Grid != nullptr)
	{
		for (const FTile& Tile : Context.Grid->GetAllTiles())
		{
			if (CanSelect(Context, Tile.Coordinate))
			{
				Result.Add(Tile.Coordinate);
			}
		}
	}
	return Result;
}

int32 USkillAimRule_SelectTiles::GetSelectionCount(const FCombatTargetingContext& Context) const
{
	return FMath::Max(1, Context.ResolveNumber(SelectionCount));
}

bool USkillAimRule_SelectTiles::IsInRange(const FCombatTargetingContext& Context, const FIntPoint& Coord) const
{
	const FIntPoint Delta = Coord - Context.CasterCoordinate;
	return FMath::Abs(Delta.X) + FMath::Abs(Delta.Y) <= FMath::Max(0, Context.ResolveNumber(CastRange));
}

bool USkillAimRule_SelectTiles::CanSelect(const FCombatTargetingContext& Context, const FIntPoint& Coord) const
{
	return IsInRange(Context, Coord) && SkillTargetRules::Allows(SelectionMask, Context.GetRelationAt(Coord));
}

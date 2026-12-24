
#include "Grid/GridActionMode.h"
#include "Unit/Unit.h"
#include "Framework/GridManager.h"
#include "Framework/RunProgressComponent.h"
#include "Grid/GridStateComponent.h"
#include "Unit/GridMoveComponent.h"
#include "Unit/SkillComponent.h"
#include "SynchroPost.h"
#include "Framework/SPPlayerController.h"
#include "GridVisual/GridVisualizer.h"

void UDeployActionMode::InitializeDeployment(AUnit* Unit, ASPPlayerController* Controller, int32 InStageSerial)
{
	Initialize(Unit, Controller);
	StageSerial = InStageSerial;
}

bool UDeployActionMode::CanContinue() const
{
	const URunProgressComponent* Run = URunProgressComponent::Get(OwningController);
	return Run && Run->GetDisplayPhase() == ERunPhase::Deploy && Run->CanLocalPlayerReady()
		&& Run->CanDeployUnit(OwningController, StageSerial, ActingUnit);
}

TArray<FIntPoint> UDeployActionMode::GetRangeTiles() const
{
	TArray<FIntPoint> Tiles;
	if (const UGridStateComponent* State = UGridStateComponent::Get(OwningController))
	{
		for (const FTile& Tile : State->GetTileGrid().Entries)
		{
			if (URunProgressComponent::IsDeployTile(Tile))
			{
				Tiles.Add(Tile.Coordinate);
			}
		}
	}
	return Tiles;
}

bool UDeployActionMode::IsValidTarget(const FIntPoint& HoveredCoord) const
{
	const UGridStateComponent* State = UGridStateComponent::Get(OwningController);
	const FTile* Tile = State ? State->GetTileGrid().Find(HoveredCoord) : nullptr;
	return Tile && URunProgressComponent::IsDeployTile(*Tile) && CanContinue();
}

void UDeployActionMode::ConfirmAction(const FIntPoint& HoveredCoord) const
{
	OwningController->Server_PlaceUnit(StageSerial, ActingUnit, HoveredCoord);
}

void UDeployActionMode::BuildPreview(const FIntPoint& HoverCoord, FGridPreview& Out) const
{
	// 다른 플레이어가 같은 구역을 쓰므로 전투 모드의 고정 범위 캐시를 쓰지 않는다.
	Out.RangeTiles = GetRangeTiles();
	if (Out.RangeTiles.Contains(HoverCoord))
	{
		Out.TargetTile = HoverCoord;
		// 배치는 걷지 않으므로 원래 방향을 유지한다.
		Out.Ghost = FGridGhost{ ActingUnit.Get(), HoverCoord, HoverCoord };
	}
}

TArray<FIntPoint> UMoveActionMode::GetRangeTiles() const
{
	if (ActingUnit == nullptr || ActingUnit->GetGridMoveComponent() == nullptr)
	{
		return {};
	}

	UGridManager* GridManager = ActingUnit->GetWorld()->GetSubsystem<UGridManager>();
	if (GridManager == nullptr)
	{
		return {};
	}

	const FGridReachability Reachability = GridManager->GetReachableTiles(
		ActingUnit->GetGridPosition(),
		ActingUnit->GetGridMoveComponent()->GetAvailableMovePoint());

	TArray<FIntPoint> RangeTiles;
	Reachability.DistanceFromStart.GetKeys(RangeTiles);
	RangeTiles.Remove(ActingUnit->GetGridPosition());
	return RangeTiles;
}

bool UMoveActionMode::IsValidTarget(const FIntPoint& HoveredCoord) const
{
	return GetRangeTiles().Contains(HoveredCoord);
}

TArray<FIntPoint> UMoveActionMode::ComputeRelatedTiles(const FIntPoint& HoveredCoord) const
{
	if(ActingUnit == nullptr || ActingUnit->GetGridMoveComponent() == nullptr)
	{
		return {};
	}

	UGridManager* GridManager = ActingUnit->GetWorld()->GetSubsystem<UGridManager>();
	if (GridManager == nullptr)
	{
		return {};
	}

	return GridManager->FindPath(
		ActingUnit->GetGridPosition(), HoveredCoord, 
		ActingUnit->GetGridMoveComponent()->GetAvailableMovePoint()
	);
}

void UMoveActionMode::ConfirmAction(const FIntPoint& HoveredCoord) const
{
	if (ActingUnit == nullptr || OwningController == nullptr)
	{
		UE_LOG(LogSP, Error, TEXT("[Move] ConfirmAction 실패 - Unit 또는 Controller 없음"));
		return;
	}

	OwningController->Server_RequestMove(ActingUnit, HoveredCoord);
}

TArray<FIntPoint> USkillActionMode::GetRangeTiles() const
{
	if (ActingUnit == nullptr || ActingUnit->GetSkillComponent() == nullptr)
	{
		return {};
	}

	return ActingUnit->GetSkillComponent()->GetSkillRangeTiles(SkillSlotTag);
}

bool USkillActionMode::IsValidTarget(const FIntPoint& HoveredCoord) const
{
	if (ActingUnit == nullptr || ActingUnit->GetSkillComponent() == nullptr)
	{
		return false;
	}

	return ActingUnit->GetSkillComponent()->GetValidTargetTiles(SkillSlotTag).Contains(HoveredCoord);
}

TArray<FIntPoint> USkillActionMode::ComputeRelatedTiles(const FIntPoint& HoveredCoord) const
{
	if (ActingUnit == nullptr || ActingUnit->GetSkillComponent() == nullptr)
	{
		return {};
	}

	// 범위 공격 로직 필요
	return ActingUnit->GetSkillComponent()->GetAffectedTiles(SkillSlotTag, HoveredCoord);
}

void USkillActionMode::ConfirmAction(const FIntPoint& HoveredCoord) const
{
	if (ActingUnit == nullptr || OwningController == nullptr)
	{
		UE_LOG(LogSP, Error, TEXT("[Skill] ConfirmAction 실패 - Unit 또는 Controller 없음"));
		return;
	}

	FSkillTargetData TargetData;
	TargetData.SelectedTiles = this->SelectedTiles;

	OwningController->Server_ExecuteSkill(ActingUnit, SkillSlotTag, TargetData);

}

bool USkillActionMode::RequiresMultipleSelections() const
{
	if (ActingUnit == nullptr || ActingUnit->GetSkillComponent() == nullptr)
	{
		return false;
	}
	return ActingUnit->GetSkillComponent()->GetSkillData(SkillSlotTag).TargetingRule.RequiredTileSelectionCount > 1;
}

bool USkillActionMode::RegisterSelection(const FIntPoint& SelectedCoord)
{
	SelectedTiles.AddUnique(SelectedCoord);

	if (ActingUnit == nullptr || ActingUnit->GetSkillComponent() == nullptr)
	{
		return false;
	}

	const int32 RequiredCount = ActingUnit->GetSkillComponent()->GetSkillData(SkillSlotTag).TargetingRule.RequiredTileSelectionCount;
	return SelectedTiles.Num() >= RequiredCount;
}

void UGridActionMode::BuildPreview(const FIntPoint& HoverCoord, FGridPreview& Out) const
{
	Out.RangeTiles = GetCachedRangeTiles();

	if (Out.RangeTiles.Contains(HoverCoord) && IsValidTarget(HoverCoord))
	{
		Out.TargetTile = HoverCoord;
	}

	// 칸 효과는 어떤 모드에서든 같다
	if (ActingUnit)
	{
		if (const UGridManager* Grid = ActingUnit->GetWorld()->GetSubsystem<UGridManager>())
		{
			Out.TileEffectTiles = Grid->GetTileEffectTiles();
		}
	}
}

const TArray<FIntPoint>& UGridActionMode::GetCachedRangeTiles() const
{
	if (CachedRangeTiles.IsSet() == false)
	{
		CachedRangeTiles = GetRangeTiles();
	}
	return CachedRangeTiles.GetValue();
}

void UMoveActionMode::BuildPreview(const FIntPoint& HoverCoord, FGridPreview& Out) const
{
	Super::BuildPreview(HoverCoord, Out);   // Range/Target 판정은 자기 칸 없이
	if (ActingUnit == nullptr)
	{
		return;
	}
	const FIntPoint Start = ActingUnit->GetGridPosition();

	if (Out.TargetTile.IsSet())
	{
		// FindPath 결과에는 시작 칸이 없다 → 앞에 붙여 "시작 칸 포함 경로"로
		const TArray<FIntPoint> Path = ComputeRelatedTiles(HoverCoord);
		if (Path.Num() > 0)
		{
			Out.PathTiles.Reserve(Path.Num() + 1);
			Out.PathTiles.Add(Start);
			Out.PathTiles.Append(Path);

			// 목적지 고스트
			FGridGhost Ghost;
			Ghost.Unit = ActingUnit.Get();
			Ghost.Coord = Out.PathTiles.Last();
			Ghost.FacingFrom = Out.PathTiles[Out.PathTiles.Num() - 2];
			Out.Ghost = Ghost;
		}
	}

	// 보여줄 때만: 서 있는 칸도 끝날 수 있는 위치 (발밑에 구멍이 생기지 않게)
	Out.RangeTiles.AddUnique(Start);
}

void USkillActionMode::BuildPreview(const FIntPoint& HoverCoord, FGridPreview& Out) const
{
	Super::BuildPreview(HoverCoord, Out);
	if (Out.TargetTile.IsSet())
	{
		Out.ImpactTiles = ComputeRelatedTiles(HoverCoord);   // 스킬: 효과 범위
	}
}

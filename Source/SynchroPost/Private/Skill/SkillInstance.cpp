#include "Skill/SkillInstance.h"
#include "Unit/Unit.h"
#include "Skill/SkillDataAsset.h"
#include "Unit/SkillComponent.h"
#include "Framework/CombatEventComponent.h"
#include "Framework/GridManager.h"
#include "SynchroPost.h"
#include "Math/GridMath.h"
#include "Skill/SkillTargetRules.h"
#include "Skill/SkillActivation.h"
#include "Unit/StateComponent.h"
#include "Skill/CombatEffect.h"


const FSkillData& USkillInstance::GetSkillData() const
{
	if (SkillDataAsset == nullptr)
	{
		UE_LOG(LogSP, Error, TEXT("[Skill] %s: SkillDataAsset 없음 (InitializeSkill 전에 호출됨) → 빈 데이터 반환"), *GetName());
		static const FSkillData Empty;
		return Empty;
	}
	return SkillDataAsset->SkillData;
}

bool USkillInstance::IsWithinCastRange(const FIntPoint& TargetCoord, int32 CastRange, const FSkillExecutionContext& Context) const
{
	
	FIntPoint CasterCoord = Context.CasterCoordinate;

	int32 Distance = FMath::Abs(TargetCoord.X - CasterCoord.X) + FMath::Abs(TargetCoord.Y - CasterCoord.Y);
	return Distance <= CastRange;

}

bool USkillInstance::IsValidSingleTargetTile(const FIntPoint& Coord, const FSkillExecutionContext& Context) const
{
	const FSkillTargetingRule& TargetingRule = GetTargetingRule();

	return IsWithinCastRange(Coord, TargetingRule.CastRange, Context)
		&& IsTileAllowed(Coord, TargetingRule.SelectionMask, Context);
}


void USkillInstance::InitializeSkill(USkillDataAsset* InSkillDataAsset, USkillComponent* InOwnerComp)
{
	SkillDataAsset = InSkillDataAsset;
	OwnerComp = InOwnerComp;
	RemainingTurnsByLabel.Reset();
}

const USkillActivation_Manual* USkillInstance::GetManualActivation() const
{
	if (SkillDataAsset != nullptr)
	{
		for (const USkillActivation* Activation : SkillDataAsset->Activations)
		{
			if (const USkillActivation_Manual* Manual = Cast<USkillActivation_Manual>(Activation))
			{
				return Manual;
			}
		}
	}
	return nullptr;
}

bool USkillInstance::S_CanActivate(const USkillActivation& Activation) const
{
	const AUnit* Owner = GetOwnerUnit();
	const UStateComponent* States = Owner != nullptr ? Owner->GetStateComponent() : nullptr;
	if (States != nullptr && States->GetStateTags().HasAny(Activation.BlockingTags))
	{
		return false;
	}
	if (RemainingTurnsByLabel.FindRef(Activation.Label) > 0)
	{
		return false;
	}
	for (const FSkillResource& Cost : Activation.Cost)
	{
		if (OwnerComp == nullptr || OwnerComp->HasEnoughResource(Cost.ResourceTag, Cost.Value) == false)
		{
			return false;
		}
	}
	return true;
}

bool USkillInstance::S_ExecuteManual(const FSkillTargetData& TargetData, const FSkillExecutionContext& Context)
{
	const USkillActivation_Manual* Manual = GetManualActivation();
	if (Manual == nullptr || S_CanActivate(*Manual) == false || CanExecuteOnTarget(TargetData, Context) == false)
	{
		return false;
	}
	S_CommitCost(*Manual);
	S_Execute(TargetData, Context);
	return true;
}

void USkillInstance::S_CommitCost(const USkillActivation& Activation)
{
	for (const FSkillResource& Cost : Activation.Cost)
	{
		OwnerComp->S_ConsumeResource(Cost.ResourceTag, Cost.Value);
	}
	if (Activation.Cooldown > 0)
	{
		RemainingTurnsByLabel.Add(Activation.Label, Activation.Cooldown);
	}
}

void USkillInstance::S_Execute(const FSkillTargetData& TargetData, const FSkillExecutionContext& Context)
{
	FEffectExecution Execution;
	Execution.Source = this;
	Execution.SourceAsset = SkillDataAsset;
	Execution.Origin = Context.CasterCoordinate;
	Execution.Instigator = GetOwnerUnit();
	Execution.Targets = GatherAffectedTargets(TargetData, Context);

	if (SkillDataAsset)
	{
		for (const UCombatEffect* Effect : SkillDataAsset->Effects)
		{
			if (Effect == nullptr)
			{
				UE_LOG(LogSP, Warning, TEXT("[Skill] %s: 비어 있는 Effect 칸 → 무시"), *GetNameSafe(SkillDataAsset));
				continue;
			}
			Effect->Execute(Execution);
		}
	}

	// 스킬 1회 = 이벤트 1개. 체력을 안 바꾼 스킬도 보낸다 (시전 연출이 재생돼야 하므로)
	AUnit* Caster = GetOwnerUnit();
	UCombatEventComponent* EventComp = Caster != nullptr ? Caster->GetCombatEventComponent() : nullptr;
	if (EventComp == nullptr)
	{
		return;
	}

	FEffectEventPayload Payload = Execution.MakeEventPayload();
	Payload.Subject = Caster;
	Payload.bHasAim = true;
	Payload.AimCoordinate = Context.AimCoordinate;

	FCombatEvent Event;
	Event.Source = Caster;
	Event.Payload = FInstancedStruct::Make(Payload);
	EventComp->PushEvent(Event);
}

bool USkillInstance::IsTileAllowed(const FIntPoint& Coord, int32 Mask, const FSkillExecutionContext& Context) const
{
	const UGridManager* GridManager = GetWorld() ? GetWorld()->GetSubsystem<UGridManager>() : nullptr;
	if (GridManager == nullptr)
	{
		return false;
	}

	// GetUnitAt이 아니라 GetOccupantAt — 장애물도 판정 대상
	const ETargetRelation Relation = SkillTargetRules::GetRelation(
		GridManager->GetOccupantAt(Coord), GetOwnerUnit(), Context.CasterFaction);
	return SkillTargetRules::Allows(Mask, Relation);
}

bool USkillInstance::CanExecuteOnTarget(const FSkillTargetData& TargetData, const FSkillExecutionContext& Context) const
{
	const FSkillTargetingRule& Rule = GetTargetingRule();

	if (TargetData.SelectedTiles.Num() != Rule.RequiredTileSelectionCount)
	{
		return false;
	}
	

	for (const FIntPoint& Coord : TargetData.SelectedTiles)
	{
		if (IsWithinCastRange(Coord, Rule.CastRange, Context) == false)
		{
			return false;
		}

		if (IsTileAllowed(Coord, Rule.SelectionMask, Context) == false)
		{
			return false;
		}
	}

	return true;
}


TArray<FIntPoint> USkillInstance::GetAffectedTiles(const FIntPoint& TargetCoord, const FSkillExecutionContext& Context) const
{
	const FSkillTargetingRule& Rule = GetTargetingRule();

	if (Rule.RangePatternOffsets.Num() == 0)
	{
		return { TargetCoord };
	}

	FIntPoint Direction = FIntPoint::ZeroValue;
	if (Rule.bRotatePatternToCasterDirection)
	{
		Direction = GridMath::ToCardinalDirection(TargetCoord - Context.CasterCoordinate);
	}

	TArray<FIntPoint> AffectedTiles;
	for (const FIntPoint& Offset : Rule.RangePatternOffsets)
	{
		FIntPoint AffectedCoord = TargetCoord + GridMath::RotateOffset(Offset, Direction);
		AffectedTiles.Add(AffectedCoord);
	}

	
	return AffectedTiles;
}

TArray<FIntPoint> USkillInstance::GetRangeTiles(const FSkillExecutionContext& Context) const
{
	TArray<FIntPoint> RangeTiles;

	UGridManager* GridManager = GetWorld()->GetSubsystem<UGridManager>();

	if (GridManager == nullptr)
	{
		return RangeTiles;
	}

	const FSkillTargetingRule& Rule = GetTargetingRule();
		
	for (const FTile& Tile : GridManager->GetAllTiles())
	{
		if (IsWithinCastRange(Tile.Coordinate, Rule.CastRange, Context))
		{
			RangeTiles.Add(Tile.Coordinate);
		}
	}

	return RangeTiles;
}

TArray<FIntPoint> USkillInstance::GetValidTargetTiles(const FSkillExecutionContext& Context) const
{
	TArray<FIntPoint> ValidTiles;

	UGridManager* GridManager = GetWorld()->GetSubsystem<UGridManager>();

	if (GridManager == nullptr)
	{
		return ValidTiles;
	}
	for (const FTile& Tile : GridManager->GetAllTiles())
	{
		if (IsValidSingleTargetTile(Tile.Coordinate, Context))
		{
			ValidTiles.Add(Tile.Coordinate);
		}
	}

	return ValidTiles;
}

void USkillInstance::S_ReduceCooldownsByOneTurn()
{
	for (auto It = RemainingTurnsByLabel.CreateIterator(); It; ++It)
	{
		if (--It.Value() <= 0)
		{
			It.RemoveCurrent();
		}
	}
}

TArray<FAffectedTarget> USkillInstance::GatherAffectedTargets(const FSkillTargetData& TargetData, const FSkillExecutionContext& Context) const
{
	TArray<FAffectedTarget> Result;

	AUnit* Caster = GetOwnerUnit();
	UGridManager* GridManager = Caster ? Caster->GetWorld()->GetSubsystem<UGridManager>() : nullptr;
	if (GridManager == nullptr)
	{
		return Result;
	}

	const FSkillTargetingRule& Rule = GetTargetingRule();

	TSet<FIntPoint> Visited;

	for (const FIntPoint& Selected : TargetData.SelectedTiles)
	{
		for (const FIntPoint& Coord : GetAffectedTiles(Selected, Context))
		{
			if (Visited.Contains(Coord))
			{
				continue;
			}
			Visited.Add(Coord);

			AActor* Occupant = GridManager->GetOccupantAt(Coord);
			const ETargetRelation Relation = SkillTargetRules::GetRelation(Occupant, Caster, Context.CasterFaction);

			// 빈 칸은 효과를 받을 대상이 없다 (TargetMask의 EmptyTile은 의미 없음)
			if (Relation == ETargetRelation::None)
			{
				continue;
			}
			if (SkillTargetRules::Allows(Rule.TargetMask, Relation) == false)
			{
				continue;
			}

			FAffectedTarget& Target = Result.AddDefaulted_GetRef();
			Target.Actor = Occupant;
			Target.Coordinate = Coord;
		}
	}

	return Result;
}


AUnit* USkillInstance::GetOwnerUnit() const
{
	return OwnerComp ? Cast<AUnit>(OwnerComp->GetOwner()) : nullptr;
}

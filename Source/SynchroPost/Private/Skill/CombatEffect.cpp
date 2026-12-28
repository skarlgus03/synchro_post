#include "Skill/CombatEffect.h"
#include "Skill/CombatCondition.h"
#include "Unit/Unit.h"

void UCombatEffect::Execute(FEffectExecution& Execution) const
{
	TArray<FAffectedTarget> LineTargets;
	if (TargetType == ECombatEffectTarget::Targets)
	{
		LineTargets = Execution.Targets;
	}
	else if (AActor* SingleTarget = TargetType == ECombatEffectTarget::Instigator ? Execution.Instigator : Execution.StateBearer)
	{
		const AUnit* SingleUnit = Cast<AUnit>(SingleTarget);
		FAffectedTarget& Target = LineTargets.AddDefaulted_GetRef();
		Target.Actor = SingleTarget;
		Target.Coordinate = SingleUnit != nullptr ? SingleUnit->GetGridPosition() : Execution.Origin;
	}

	int32 LineTotal = 0;
	for (const FAffectedTarget& Target : LineTargets)
	{
		if (UCombatCondition::CheckOrPass(Condition, Execution, Target.Actor.Get()) && PassesChance(Execution))
		{
			LineTotal += Apply(Execution, Target);
		}
	}

	// 아무도 안 맞았어도 0을 남긴다: 뒤 줄이 읽을 때 "없는 이름"(DA 실수)과 구분된다
	if (RecordName.IsNone() == false)
	{
		Execution.RecordedValues.FindOrAdd(RecordName) += LineTotal;
	}
}

void UCombatEffect::AddRecord(FEffectExecution& Execution, const FAffectedTarget& Target, FInstancedStruct Data) const
{
	FEffectRecord& Record = Execution.Records.AddDefaulted_GetRef();
	Record.Target = Target.Actor.Get();
	Record.Coordinate = Target.Coordinate;
	Record.EffectName = EffectName;
	Record.Data = MoveTemp(Data);
}

bool UCombatEffect::PassesChance(const FEffectExecution& Execution) const
{
	const int32 Percent = Execution.ResolveNumber(Chance);
	return Percent >= StatMath::PercentScale || FMath::RandHelper(StatMath::PercentScale) < Percent;
}

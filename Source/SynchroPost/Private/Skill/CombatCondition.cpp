#include "Skill/CombatCondition.h"
#include "Skill/CombatIncident.h"
#include "Skill/CombatValue.h"
#include "Skill/SkillDataAsset.h"
#include "Skill/SkillTargetRules.h"
#include "StatusEffect/StatusEffectDataAsset.h"
#include "Types/SPGameplayTags.h"
#include "Unit/StatComponent.h"
#include "Unit/StateComponent.h"
#include "Unit/Unit.h"

namespace CombatConditionPrivate
{
	bool HasCrossed(ECombatCrossDirection Direction, int64 Before, int64 After, int64 Threshold)
	{
		return Direction == ECombatCrossDirection::Rise
			? Before < Threshold && After >= Threshold
			: Before > Threshold && After <= Threshold;
	}
}

bool UCombatCondition::CheckOrPass(const UCombatCondition* Condition, const FEffectExecution& Execution, const AActor* Target)
{
	return Condition == nullptr || Condition->Check(Execution, Target);
}

bool UCombatCondition_Compare::Check(const FEffectExecution& Execution, const AActor* Target) const
{
	const double ValueA = UCombatValue::EvaluateOrZero(A, Execution, Target);
	const double ValueB = UCombatValue::EvaluateOrZero(B, Execution, Target);
	const bool bEqual = FMath::IsNearlyEqual(ValueA, ValueB, UE_DOUBLE_KINDA_SMALL_NUMBER);

	switch (Compare)
	{
	case ECombatCompare::GreaterOrEqual: return bEqual || ValueA > ValueB;
	case ECombatCompare::Greater:        return bEqual == false && ValueA > ValueB;
	case ECombatCompare::LessOrEqual:    return bEqual || ValueA < ValueB;
	case ECombatCompare::Less:           return bEqual == false && ValueA < ValueB;
	case ECombatCompare::Equal:          return bEqual;
	case ECombatCompare::NotEqual:       return bEqual == false;
	}
	return false;
}

bool UCombatCondition_Tag::Check(const FEffectExecution& Execution, const AActor* Target) const
{
	const AUnit* Unit = Cast<AUnit>(Execution.GetOwnerActor(Owner, Target));
	const UStateComponent* States = Unit != nullptr ? Unit->GetStateComponent() : nullptr;
	return Query.Matches(States != nullptr ? States->GetStateTags() : FGameplayTagContainer());
}

bool UCombatCondition_Relation::Check(const FEffectExecution& Execution, const AActor* Target) const
{
	const AUnit* InstigatorUnit = Cast<AUnit>(Execution.Instigator);
	if (InstigatorUnit == nullptr)
	{
		return false;
	}

	const ETargetRelation Relation = SkillTargetRules::GetRelationIncludingDead(Target, InstigatorUnit, InstigatorUnit->GetFaction());
	return Relation != ETargetRelation::None && SkillTargetRules::Allows(RelationMask, Relation);
}

bool UCombatCondition_IncidentSource::Check(const FEffectExecution& Execution, const AActor* Target) const
{
	const UObject* SourceAsset = Execution.Incident != nullptr ? Execution.Incident->SourceAsset.Get() : nullptr;
	if (SourceAsset == nullptr)
	{
		return false;
	}
	switch (IncidentSource)
	{
	case ECombatIncidentSource::Skill: return SourceAsset->IsA<USkillDataAsset>();
	case ECombatIncidentSource::State: return SourceAsset->IsA<UStatusEffectDataAsset>();
	}
	return false;
}

bool UCombatCondition_StackCrossed::Check(const FEffectExecution& Execution, const AActor* Target) const
{
	// 한 사건에 묶인 결과가 여럿이면 맨 처음과 맨 나중만 비교한다 (4 → 5 → 4는 넘지 않은 것)
	TOptional<int32> Before;
	int32 After = 0;
	if (Execution.Incident != nullptr)
	{
		for (const FEffectRecord& Record : Execution.Incident->Records)
		{
			const FStateRecord* State = Record.Data.GetPtr<FStateRecord>();
			if (State == nullptr || State->StateTag != StateTag)
			{
				continue;
			}
			if (Before.IsSet() == false)
			{
				Before = State->StacksBefore;
			}
			After = State->StacksAfter;
		}
	}
	return Before.IsSet()
		&& CombatConditionPrivate::HasCrossed(Direction, Before.GetValue(), After, Execution.ResolveNumber(Threshold));
}

bool UCombatCondition_HealthCrossed::Check(const FEffectExecution& Execution, const AActor* Target) const
{
	const AUnit* Victim = Execution.Incident != nullptr ? Cast<AUnit>(Execution.Incident->Victim.Get()) : nullptr;
	const UStatComponent* Stats = Victim != nullptr ? Victim->GetStatComponent() : nullptr;
	if (Stats == nullptr)
	{
		return false;
	}

	TOptional<int32> Before;
	int32 After = 0;
	for (const FEffectRecord& Record : Execution.Incident->Records)
	{
		if (const FHealthRecord* Health = Record.Data.GetPtr<FHealthRecord>())
		{
			if (Before.IsSet() == false)
			{
				Before = Health->HealthBefore;
			}
			After = Health->HealthAfter;
		}
	}

	// 나눗셈의 반올림으로 경계가 어긋나지 않게 양쪽에 곱해서 비교한다
	const int64 Scale = StatMath::PercentScale;
	const int64 ScaledThreshold = static_cast<int64>(Stats->GetStat(SPTags::Stat::Combat::Primary::MaxHealth)) * Execution.ResolveNumber(Threshold);
	return Before.IsSet() && CombatConditionPrivate::HasCrossed(Direction, Before.GetValue() * Scale, After * Scale, ScaledThreshold);
}

bool UCombatCondition_All::Check(const FEffectExecution& Execution, const AActor* Target) const
{
	for (const UCombatCondition* Condition : Conditions)
	{
		if (CheckOrPass(Condition, Execution, Target) == false)
		{
			return false;
		}
	}
	return true;
}

bool UCombatCondition_Any::Check(const FEffectExecution& Execution, const AActor* Target) const
{
	for (const UCombatCondition* Condition : Conditions)
	{
		if (CheckOrPass(Condition, Execution, Target))
		{
			return true;
		}
	}
	return false;
}

bool UCombatCondition_Not::Check(const FEffectExecution& Execution, const AActor* Target) const
{
	return CheckOrPass(Condition, Execution, Target) == false;
}

#include "Skill/CombatCondition.h"
#include "Skill/CombatValue.h"
#include "Skill/SkillTargetRules.h"
#include "Unit/StateComponent.h"
#include "Unit/Unit.h"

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

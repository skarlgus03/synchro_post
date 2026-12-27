#include "Skill/CombatValue.h"
#include "Interfaces/Damageable.h"
#include "Skill/CombatIncident.h"
#include "Types/SPGameplayTags.h"
#include "Unit/StatComponent.h"
#include "Unit/StateComponent.h"
#include "Unit/Unit.h"
#include "SynchroPost.h"

int32 UCombatValue::Resolve(const FEffectExecution& Execution, const AActor* Target) const
{
	return static_cast<int32>(FMath::Clamp<int64>(FMath::RoundToInt64(Evaluate(Execution, Target)), MIN_int32, MAX_int32));
}

double UCombatValue::EvaluateOrZero(const UCombatValue* Value, const FEffectExecution& Execution, const AActor* Target)
{
	if (Value == nullptr)
	{
		UE_LOG(LogSP, Warning, TEXT("[Effect] 값 칸이 비어 있음 → 0 | 출처=%s"), *GetNameSafe(Execution.SourceAsset));
		return 0.0;
	}
	return Value->Evaluate(Execution, Target);
}

double UCombatValue_Fixed::Evaluate(const FEffectExecution& Execution, const AActor* Target) const
{
	return Execution.ResolveNumber(Number);
}

double UCombatValue_Stat::Evaluate(const FEffectExecution& Execution, const AActor* Target) const
{
	const AUnit* Unit = Cast<AUnit>(Execution.GetOwnerActor(Owner, Target));
	const UStatComponent* Stats = Unit != nullptr ? Unit->GetStatComponent() : nullptr;
	if (Stats == nullptr)
	{
		return 0.0;
	}
	return StatMath::ApplyPercent(Stats->GetStat(StatTag), Execution.ResolveNumber(Percent));
}

double UCombatValue_Health::Evaluate(const FEffectExecution& Execution, const AActor* Target) const
{
	const AActor* Actor = Execution.GetOwnerActor(Owner, Target);
	if (Actor == nullptr || Actor->Implements<UDamageable>() == false)
	{
		return 0.0;
	}

	int32 Health = IDamageable::Execute_GetCurrentHealth(Actor);
	if (HealthType == ECombatHealthType::Missing)
	{
		const AUnit* Unit = Cast<AUnit>(Actor);
		const UStatComponent* Stats = Unit != nullptr ? Unit->GetStatComponent() : nullptr;
		if (Stats == nullptr)
		{
			return 0.0;
		}
		Health = FMath::Max(0, Stats->GetStat(SPTags::Stat::Combat::Primary::MaxHealth) - Health);
	}
	return StatMath::ApplyPercent(Health, Execution.ResolveNumber(Percent));
}

int32 UCombatValue_StateStack::GetStacks(const AActor* Actor, const FGameplayTag& StateTag)
{
	const AUnit* Unit = Cast<AUnit>(Actor);
	const UStateComponent* States = Unit != nullptr ? Unit->GetStateComponent() : nullptr;
	return States != nullptr ? States->GetStatusEffectCount(StateTag) : 0;
}

double UCombatValue_StateStack::Evaluate(const FEffectExecution& Execution, const AActor* Target) const
{
	return GetStacks(Execution.GetOwnerActor(Owner, Target), StateTag);
}

double UCombatValue_StateTable::Evaluate(const FEffectExecution& Execution, const AActor* Target) const
{
	const AActor* StateOwner = Execution.GetOwnerActor(Owner, Target);

	int32 TotalPercent = 0;
	for (const FCombatStatePercent& State : States)
	{
		const int32 Stacks = UCombatValue_StateStack::GetStacks(StateOwner, State.StateTag);
		if (Stacks > 0)
		{
			TotalPercent += Execution.ResolveNumber(State.Percent) * (State.bPerStack ? Stacks : 1);
		}
	}
	return StatMath::ApplyPercent(EvaluateOrZero(Base, Execution, Target), TotalPercent);
}

double UCombatValue_Recorded::Evaluate(const FEffectExecution& Execution, const AActor* Target) const
{
	const int32* Recorded = Execution.RecordedValues.Find(RecordName);
	if (Recorded == nullptr)
	{
		UE_LOG(LogSP, Warning, TEXT("[Effect] 앞 줄이 남기지 않은 기록 → 0 | 출처=%s 이름=%s"),
			*GetNameSafe(Execution.SourceAsset), *RecordName.ToString());
		return 0.0;
	}
	return StatMath::ApplyPercent(*Recorded, Execution.ResolveNumber(Percent));
}

double UCombatValue_ResultCount::Evaluate(const FEffectExecution& Execution, const AActor* Target) const
{
	return EffectRecords::CountResults(Execution.Records, EffectName, CountType);
}

double UCombatValue_TargetCount::Evaluate(const FEffectExecution& Execution, const AActor* Target) const
{
	return Execution.Targets.Num();
}

double UCombatValue_IncidentAmount::Evaluate(const FEffectExecution& Execution, const AActor* Target) const
{
	if (Execution.Incident == nullptr)
	{
		return 0.0;
	}

	int32 Total = 0;
	for (const FEffectRecord& Record : Execution.Incident->Records)
	{
		if (const FHealthRecord* Health = Record.Data.GetPtr<FHealthRecord>())
		{
			Total += FMath::Abs(Health->HealthAfter - Health->HealthBefore);
		}
		else if (const FStateRecord* State = Record.Data.GetPtr<FStateRecord>())
		{
			if (StateTag.IsValid() == false || State->StateTag == StateTag)
			{
				Total += FMath::Abs(State->StacksAfter - State->StacksBefore);
			}
		}
	}
	return StatMath::ApplyPercent(Total, Execution.ResolveNumber(Percent));
}

double UCombatValue_Sum::Evaluate(const FEffectExecution& Execution, const AActor* Target) const
{
	double Total = 0.0;
	for (const UCombatValue* Value : Values)
	{
		Total += EvaluateOrZero(Value, Execution, Target);
	}
	return Total;
}

double UCombatValue_Multiply::Evaluate(const FEffectExecution& Execution, const AActor* Target) const
{
	if (Values.Num() == 0)
	{
		return 0.0;
	}

	double Total = 1.0;
	for (const UCombatValue* Value : Values)
	{
		Total *= EvaluateOrZero(Value, Execution, Target);
	}
	return Total;
}

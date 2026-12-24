#include "Skill/EffectExecution.h"
#include "Interfaces/Damageable.h"
#include "SynchroPost.h"

int32 FEffectExecution::ResolveNumber(const FEffectNumber& Number) const
{
	if (Number.ParamName.IsNone())
	{
		return Number.Value;
	}
	if (const int32* Param = Params.Find(Number.ParamName))
	{
		return *Param;
	}
	UE_LOG(LogSP, Warning, TEXT("[Effect] 없는 파라미터 → 칸에 적힌 값 사용 | 출처=%s 이름=%s 값=%d"),
		*GetNameSafe(SourceAsset), *Number.ParamName.ToString(), Number.Value);
	return Number.Value;
}

int32 EffectRecords::CountResults(const TArray<FEffectRecord>& Records, FName EffectName, EEffectResultCount CountType)
{
	int32 Count = 0;
	for (const FEffectRecord& Record : Records)
	{
		if (EffectName.IsNone() == false && Record.EffectName != EffectName)
		{
			continue;
		}

		const FHealthRecord* Health = Record.Data.GetPtr<FHealthRecord>();
		switch (CountType)
		{
		case EEffectResultCount::All:
			++Count;
			break;
		case EEffectResultCount::Critical:
			Count += (Health != nullptr && Health->ActionData.bIsCriticalHit) ? 1 : 0;
			break;
		case EEffectResultCount::Kill:
			Count += (Health != nullptr && Health->HealthBefore > 0 && Health->HealthAfter <= 0) ? 1 : 0;
			break;
		}
	}
	return Count;
}

namespace EffectExecutionPrivate
{
	FCombatEventTarget& FindOrAddEventTarget(TArray<FCombatEventTarget>& EventTargets, AActor* Actor, const FIntPoint& Coordinate)
	{
		FCombatEventTarget* Found = EventTargets.FindByPredicate([Actor, &Coordinate](const FCombatEventTarget& EventTarget)
		{
			return EventTarget.Coordinate == Coordinate && EventTarget.Target.Get() == Actor;
		});
		if (Found != nullptr)
		{
			return *Found;
		}

		FCombatEventTarget& EventTarget = EventTargets.AddDefaulted_GetRef();
		EventTarget.Coordinate = Coordinate;
		if (Actor != nullptr && Actor->Implements<UDamageable>())
		{
			EventTarget.Target = Actor;
			EventTarget.HealthBeforeChange = IDamageable::Execute_GetCurrentHealth(Actor);
			EventTarget.HealthAfterChange = EventTarget.HealthBeforeChange;
		}
		return EventTarget;
	}
}

TArray<FCombatEventTarget> EffectRecords::BuildEventTargets(const TArray<FAffectedTarget>& Targets, const TArray<FEffectRecord>& Records)
{
	TArray<FCombatEventTarget> EventTargets;
	for (const FAffectedTarget& Target : Targets)
	{
		EffectExecutionPrivate::FindOrAddEventTarget(EventTargets, Target.Actor.Get(), Target.Coordinate);
	}

	for (const FEffectRecord& Record : Records)
	{
		FCombatEventTarget& EventTarget = EffectExecutionPrivate::FindOrAddEventTarget(EventTargets, Record.Target.Get(), Record.Coordinate);

		if (const FHealthRecord* Health = Record.Data.GetPtr<FHealthRecord>())
		{
			if (EventTarget.Hits.Num() == 0)
			{
				EventTarget.HealthBeforeChange = Health->HealthBefore;
				EventTarget.ActionData = Health->ActionData;
			}
			else
			{
				EventTarget.ActionData.Amount += Health->ActionData.Amount;
				EventTarget.ActionData.ActionTypeTags.AppendTags(Health->ActionData.ActionTypeTags);
			}
			EventTarget.HealthAfterChange = Health->HealthAfter;
			EventTarget.Hits.Add(Health->ActionData);
		}
		else if (const FStateRecord* State = Record.Data.GetPtr<FStateRecord>())
		{
			// 지속 시간만 갱신하면 스택이 같다. 제거는 항상 줄어든다
			if (State->StacksAfter >= State->StacksBefore)
			{
				EventTarget.AppliedStateTags.AddTag(State->StateTag);
			}
		}
	}
	return EventTargets;
}

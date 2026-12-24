#include "Skill/Effect_State.h"
#include "StatusEffect/StatusEffectDataAsset.h"
#include "Unit/StateComponent.h"
#include "Unit/Unit.h"
#include "SynchroPost.h"

namespace Effect_StatePrivate
{
	UStateComponent* FindStateComponent(const FAffectedTarget& Target)
	{
		const AUnit* Unit = Cast<AUnit>(Target.Actor.Get());
		return Unit != nullptr && Unit->IsDead() == false ? Unit->GetStateComponent() : nullptr;
	}

	FStateRecord RemoveAllStacks(UStateComponent& States, const FGameplayTag& StateTag)
	{
		FStateRecord Record;
		Record.StateTag = StateTag;
		Record.StacksBefore = States.GetStatusEffectCount(StateTag);
		Record.StacksAfter = Record.StacksBefore;

		// 한 번에 항목 하나씩 지운다. 줄지 않으면 멈춘다 (지우지 못한 항목에서 무한 반복 방지)
		while (Record.StacksAfter > 0 && States.RemoveFirstEffectByTag(StateTag))
		{
			const int32 Remaining = States.GetStatusEffectCount(StateTag);
			if (Remaining >= Record.StacksAfter)
			{
				break;
			}
			Record.StacksAfter = Remaining;
		}
		return Record;
	}
}

int32 UEffect_ApplyState::Apply(FEffectExecution& Execution, const FAffectedTarget& Target) const
{
	if (StateData == nullptr)
	{
		UE_LOG(LogSP, Error, TEXT("[Effect] 상태 DA가 비어 있음 → 건너뜀 | 출처=%s"), *GetNameSafe(Execution.SourceAsset));
		return 0;
	}

	UStateComponent* States = Effect_StatePrivate::FindStateComponent(Target);
	if (States == nullptr)
	{
		return 0;
	}

	const FGameplayTag StateTag = StateData->StatusEffectTag;
	if (bRemoveIfPresent && States->GetStatusEffectCount(StateTag) > 0)
	{
		const FStateRecord Removed = Effect_StatePrivate::RemoveAllStacks(*States, StateTag);
		if (Removed.StacksAfter < Removed.StacksBefore)
		{
			AddRecord(Execution, Target, FInstancedStruct::Make(Removed));
		}
		return 0;
	}

	FStateRecord Record;
	Record.StateTag = StateTag;
	Record.StacksBefore = States->GetStatusEffectCount(StateTag);

	const int32 StackCount = Execution.ResolveNumber(Stacks);
	const int32 Turns = Execution.ResolveNumber(Duration);
	bool bApplied = false;
	for (int32 i = 0; i < StackCount; ++i)
	{
		if (States->ApplyStatusEffect(StateData, Turns, Execution.Instigator) == false)
		{
			break;
		}
		bApplied = true;
	}
	if (bApplied == false)
	{
		return 0;
	}

	Record.StacksAfter = States->GetStatusEffectCount(StateTag);
	AddRecord(Execution, Target, FInstancedStruct::Make(Record));
	return Record.StacksAfter - Record.StacksBefore;
}

int32 UEffect_RemoveState::Apply(FEffectExecution& Execution, const FAffectedTarget& Target) const
{
	UStateComponent* States = Effect_StatePrivate::FindStateComponent(Target);
	if (States == nullptr)
	{
		return 0;
	}

	int32 RemovedStacks = 0;
	for (const FGameplayTag& StateTag : States->GetStateTags())
	{
		if (StateTag.MatchesAny(StateTags) == false)
		{
			continue;
		}

		const FStateRecord Record = Effect_StatePrivate::RemoveAllStacks(*States, StateTag);
		if (Record.StacksAfter < Record.StacksBefore)
		{
			RemovedStacks += Record.StacksBefore - Record.StacksAfter;
			AddRecord(Execution, Target, FInstancedStruct::Make(Record));
		}
	}
	return RemovedStacks;
}

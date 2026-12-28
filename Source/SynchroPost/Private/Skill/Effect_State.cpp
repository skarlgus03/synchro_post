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

	// 이 태그의 스택을 줄이고 기록한다. MaxStacks가 0 이하면 전부. 반환: 줄어든 스택 수
	int32 RemoveStacks(UStateComponent& States, const FGameplayTag& StateTag, int32 MaxStacks, FStateRecord& OutRecord, int32 OnlyStateId = 0)
	{
		OutRecord.StateTag = StateTag;
		OutRecord.StacksBefore = States.GetStatusEffectCount(StateTag);
		OutRecord.ChangedStates = MakeShared<TArray<FStateTagEntry>>(States.S_RemoveStacks(StateTag, MaxStacks, OnlyStateId));
		OutRecord.StacksAfter = States.GetStatusEffectCount(StateTag);
		return OutRecord.StacksBefore - OutRecord.StacksAfter;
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
		FStateRecord Removed;
		if (Effect_StatePrivate::RemoveStacks(*States, StateTag, 0, Removed) > 0)
		{
			AddRecord(Execution, Target, FInstancedStruct::Make(Removed));
		}
		return 0;
	}

	FStateRecord Record;
	Record.StateTag = StateTag;
	Record.StacksBefore = States->GetStatusEffectCount(StateTag);

	FStateApplySpec Spec;
	Spec.StateData = StateData;
	Spec.Stacks = Execution.ResolveNumber(Stacks);
	Spec.Duration = Execution.ResolveNumber(Duration);
	Spec.Instigator = Execution.Instigator;
	for (const TPair<FName, FEffectNumber>& Pair : ParamOverrides)
	{
		Spec.ParamOverrides.Add({ Pair.Key, Execution.ResolveNumber(Pair.Value) });
	}
	TArray<FStateTagEntry> AppliedStates = States->S_ApplyState(Spec);
	if (AppliedStates.IsEmpty())
	{
		return 0;
	}

	Record.StacksAfter = States->GetStatusEffectCount(StateTag);
	Record.ChangedStates = MakeShared<TArray<FStateTagEntry>>(MoveTemp(AppliedStates));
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

	const int32 MaxStacks = Execution.ResolveNumber(Stacks);
	// 상태의 번호는 유닛마다 따로 매기므로 다른 유닛에게 쓰면 엉뚱한 상태가 지워진다
	if (bOnlyThisState && (Execution.SourceState == nullptr || Target.Actor != Execution.StateBearer))
	{
		UE_LOG(LogSP, Warning, TEXT("[Effect] 대상이 이 상태가 걸린 유닛이 아님 → 자기 상태를 줄이지 않음 | 출처=%s"), *GetNameSafe(Execution.SourceAsset));
		return 0;
	}
	const int32 OnlyStateId = bOnlyThisState ? Execution.SourceState->StateId : 0;

	int32 RemovedStacks = 0;
	for (const FGameplayTag& StateTag : States->GetStateTags())
	{
		if (bOnlyThisState ? StateTag != Execution.SourceState->GetTag() : StateTag.MatchesAny(StateTags) == false)
		{
			continue;
		}

		FStateRecord Record;
		const int32 Removed = Effect_StatePrivate::RemoveStacks(*States, StateTag, MaxStacks, Record, OnlyStateId);
		if (Removed > 0)
		{
			RemovedStacks += Removed;
			AddRecord(Execution, Target, FInstancedStruct::Make(Record));
		}
	}
	return RemovedStacks;
}

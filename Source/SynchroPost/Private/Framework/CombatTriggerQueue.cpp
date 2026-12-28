#include "Framework/CombatTriggerQueue.h"
#include "Skill/CombatIncident.h"
#include "Skill/SkillActivation.h"
#include "Skill/SkillDataAsset.h"
#include "Skill/SkillInstance.h"
#include "StatusEffect/StatusEffectDataAsset.h"
#include "Unit/SkillComponent.h"
#include "Unit/StateComponent.h"
#include "Unit/Unit.h"
#include "SynchroPost.h"

void FCombatTriggerQueue::S_Enqueue(const FCombatIncident& Incident, const TArray<TObjectPtr<AUnit>>& Participants)
{
	const TSharedRef<const FCombatIncident> SharedIncident = MakeShared<FCombatIncident>(Incident);

	TArray<const AUnit*> OrderedUnits;
	OrderedUnits.Reserve(Participants.Num());
	auto AddParticipant = [&OrderedUnits, &Participants](const AUnit* Unit)
	{
		if (Unit != nullptr && Participants.Contains(Unit))
		{
			OrderedUnits.AddUnique(Unit);
		}
	};
	AddParticipant(Cast<AUnit>(Incident.Victim.Get()));
	AddParticipant(Cast<AUnit>(Incident.Instigator.Get()));
	for (const AUnit* Unit : Participants)
	{
		AddParticipant(Unit);
	}

	for (const AUnit* Unit : OrderedUnits)
	{
		EnqueueStates(Unit, SharedIncident);
		EnqueueSkills(Unit, SharedIncident);
	}
}

void FCombatTriggerQueue::EnqueueStates(const AUnit* Unit, const TSharedRef<const FCombatIncident>& Incident)
{
	UStateComponent* States = Unit->GetStateComponent();
	if (States == nullptr)
	{
		return;
	}

	// 이 유닛에게 이번에 걸리거나 완전히 풀린 상태
	const bool bApplied = Incident->Type == ECombatIncidentType::StateApplied;
	const bool bRemoved = Incident->Type == ECombatIncidentType::StateRemoved;
	const TArray<FStateTagEntry> ChangedStates = Incident->Victim == Unit && (bApplied || bRemoved)
		? Incident->CollectChangedStates() : TArray<FStateTagEntry>();

	auto EnqueueState = [this, Unit, States, &Incident](const FStateTagEntry& State, bool bIsRemoved, TFunctionRef<bool(const FStatusEffectTrigger&)> Accepts)
	{
		const UStatusEffectDataAsset* StateData = State.DataAsset;
		if (StateData == nullptr)
		{
			return;
		}
		for (int32 Index = 0; Index < StateData->Triggers.Num(); ++Index)
		{
			const FStatusEffectTrigger& StateTrigger = StateData->Triggers[Index];
			if (StateTrigger.Trigger.Matches(*Incident, Unit) == false || Accepts(StateTrigger) == false)
			{
				continue;
			}
			FPendingTrigger& Pending = PendingTriggers.Add_GetRef({ FTriggerKey(States, StateData, Index, State.Instigator.Get()), Unit, Incident });
			Pending.MaxUses = StateTrigger.MaxUsesPerAction.Resolve(State.GetFinalParams(), StateData);
			Pending.TryExecute = [WeakStates = TWeakObjectPtr<UStateComponent>(States), State, Index, bIsRemoved, Incident]()
			{
				return WeakStates.IsValid() && WeakStates->S_TryExecuteTrigger(State, Index, bIsRemoved, *Incident);
			};
		}
	};

	if (bRemoved)
	{
		for (const FStateTagEntry& RemovedState : ChangedStates)
		{
			EnqueueState(RemovedState, true, [](const FStatusEffectTrigger& StateTrigger) { return StateTrigger.bOnlyThisState; });
		}
	}
	for (const FStateTagEntry& State : States->GetStates())
	{
		EnqueueState(State, false, [&](const FStatusEffectTrigger& StateTrigger)
		{
			if ((bApplied || bRemoved) == false || StateTrigger.bOnlyThisState == false)
			{
				return true;
			}
			return bApplied && ChangedStates.ContainsByPredicate([&State](const FStateTagEntry& Changed) { return Changed.StateId == State.StateId; });
		});
	}
}

void FCombatTriggerQueue::EnqueueSkills(const AUnit* Unit, const TSharedRef<const FCombatIncident>& Incident)
{
	const USkillComponent* Skills = Unit->GetSkillComponent();
	if (Skills == nullptr)
	{
		return;
	}
	for (USkillInstance* Skill : Skills->GetSkillsInSlotOrder())
	{
		const USkillDataAsset* SkillAsset = Skill->GetSkillAsset();
		if (SkillAsset == nullptr)
		{
			continue;
		}
		for (const USkillActivation* Activation : SkillAsset->Activations)
		{
			const USkillActivation_Auto* Auto = Cast<USkillActivation_Auto>(Activation);
			if (Auto == nullptr || Auto->Trigger.Matches(*Incident, Unit) == false)
			{
				continue;
			}
			FPendingTrigger& Pending = PendingTriggers.Add_GetRef({ FTriggerKey(Skill, Auto, 0, nullptr), Unit, Incident });
			Pending.MaxUses = Skill->GetMaxUsesPerAction(*Auto);
			Pending.TryExecute = [WeakSkill = TWeakObjectPtr<USkillInstance>(Skill), WeakAuto = TWeakObjectPtr<const USkillActivation_Auto>(Auto), Incident]()
			{
				return WeakSkill.IsValid() && WeakAuto.IsValid() && WeakSkill->S_TryExecuteAuto(*WeakAuto, *Incident);
			};
		}
	}
}

bool FCombatTriggerQueue::S_RunNext()
{
	if (PendingTriggers.IsEmpty())
	{
		return false;
	}
	// 실행하면서 뒤에 새로 줄을 서므로 먼저 꺼낸다
	const FPendingTrigger Trigger = PendingTriggers[0];
	PendingTriggers.RemoveAt(0);

	const FString DefinitionName = GetNameSafe(Trigger.Key.Get<1>().ResolveObjectPtr());
	if (TotalUsesInAction >= MaxTotalUsesInAction)
	{
		UE_LOG(LogSP, Error, TEXT("[Trigger] 한 행동의 자동 발동이 너무 많음 → 나머지 버림 | 상한=%d 마지막=%s 남은 줄=%d"),
			MaxTotalUsesInAction, *DefinitionName, PendingTriggers.Num() + 1);
		PendingTriggers.Reset();
		return false;
	}

	// 같은 상대 = 사건의 상대편. 기준 유닛으로 세면 "때릴 때마다 회복"(기준 = 나)이 여럿을 때려도 한 번만 나간다
	const FCombatIncident& Incident = Trigger.Incident.Get();
	// 상대가 없는 일(만료, 턴)은 서로 다른 일이라 막지 않는다. 자동 발동은 이런 사건을 만들지 않아 끝없이 이어지지 않는다
	const AActor* Counterpart = Incident.Victim == Trigger.Owner ? Incident.Instigator.Get() : Incident.Victim.Get();
	const TPair<FTriggerKey, TObjectKey<AActor>> ChainKey(Trigger.Key, Counterpart);

	const bool bFiredAtCounterpart = Counterpart != nullptr && FiredInChain.Contains(ChainKey);
	if (bFiredAtCounterpart || (Trigger.MaxUses > 0 && UseCountByTrigger.FindRef(Trigger.Key) >= Trigger.MaxUses))
	{
		return true;
	}

	// 조건이나 비용에 막히면 횟수를 쓰지 않는다
	if (Trigger.TryExecute())
	{
		FiredInChain.Add(ChainKey);
		++UseCountByTrigger.FindOrAdd(Trigger.Key);
		++TotalUsesInAction;
		UE_LOG(LogSP, Log, TEXT("[Trigger] 자동 발동 | 유닛=%s 정의=%s 상대=%s"), *GetNameSafe(Trigger.Owner.Get()), *DefinitionName, *GetNameSafe(Counterpart));
	}
	return true;
}

void FCombatTriggerQueue::EndChain()
{
	FiredInChain.Reset();
}

void FCombatTriggerQueue::EndAction()
{
	PendingTriggers.Reset();
	FiredInChain.Reset();
	UseCountByTrigger.Reset();
	TotalUsesInAction = 0;
}

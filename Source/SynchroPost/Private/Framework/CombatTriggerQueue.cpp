#include "Framework/CombatTriggerQueue.h"
#include "Skill/CombatIncident.h"
#include "Skill/SkillActivation.h"
#include "Skill/SkillDataAsset.h"
#include "Skill/SkillInstance.h"
#include "Unit/SkillComponent.h"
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
		EnqueueUnit(Unit, SharedIncident);
	}
}

void FCombatTriggerQueue::EnqueueUnit(const AUnit* Unit, const TSharedRef<const FCombatIncident>& Incident)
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
			if (Auto != nullptr && Auto->Trigger.Matches(*Incident, Unit))
			{
				PendingTriggers.Add({ Skill, Auto, Incident });
			}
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

	USkillInstance* Skill = Trigger.Skill.Get();
	const USkillActivation_Auto* Activation = Trigger.Activation.Get();
	if (Skill == nullptr || Activation == nullptr)
	{
		return true;
	}

	if (TotalUsesInAction >= MaxTotalUsesInAction)
	{
		UE_LOG(LogSP, Error, TEXT("[Trigger] 한 행동의 자동 발동이 너무 많음 → 나머지 버림 | 상한=%d 마지막=%s 남은 줄=%d"),
			MaxTotalUsesInAction, *GetNameSafe(Skill->GetSkillAsset()), PendingTriggers.Num() + 1);
		PendingTriggers.Reset();
		return false;
	}

	// 같은 상대 = 사건의 상대편. 기준 유닛으로 세면 "때릴 때마다 회복"(기준 = 나)이 여럿을 때려도 한 번만 나간다
	const FCombatIncident& Incident = Trigger.Incident.Get();
	// 상대가 없는 일(지속 피해, 만료, 턴)은 서로 다른 일이라 막지 않는다. 자동 발동은 이런 사건을 만들지 않아 끝없이 이어지지 않는다
	const AActor* Counterpart = Incident.Victim == Skill->GetOwnerUnit() ? Incident.Instigator.Get() : Incident.Victim.Get();
	const FTriggerKey Key(Skill, Activation);
	const TPair<FTriggerKey, TObjectKey<AActor>> ChainKey(Key, Counterpart);

	const int32 MaxUses = Skill->GetMaxUsesPerAction(*Activation);
	const bool bFiredAtCounterpart = Counterpart != nullptr && FiredInChain.Contains(ChainKey);
	if (bFiredAtCounterpart || (MaxUses > 0 && UseCountByTrigger.FindRef(Key) >= MaxUses))
	{
		return true;
	}

	// 조건이나 비용에 막히면 횟수를 쓰지 않는다
	if (Skill->S_TryExecuteAuto(*Activation, Incident))
	{
		FiredInChain.Add(ChainKey);
		++UseCountByTrigger.FindOrAdd(Key);
		++TotalUsesInAction;
		UE_LOG(LogSP, Log, TEXT("[Trigger] 자동 발동 | 유닛=%s 스킬=%s 발동=%s 상대=%s"), *GetNameSafe(Skill->GetOwnerUnit()),
			*GetNameSafe(Skill->GetSkillAsset()), *Activation->Label.ToString(), *GetNameSafe(Counterpart));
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

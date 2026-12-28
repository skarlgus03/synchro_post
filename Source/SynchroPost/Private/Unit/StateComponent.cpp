#include "Unit/StateComponent.h"
#include "Net/UnrealNetwork.h"
#include "Framework/CombatEventComponent.h"
#include "Framework/GridManager.h"
#include "Skill/CombatCondition.h"
#include "Skill/CombatHitArea.h"
#include "Skill/CombatIncident.h"
#include "Skill/CombatTargetingContext.h"
#include "Skill/CombatValue.h"
#include "Skill/EffectExecution.h"
#include "StatusEffect/StatusEffectDataAsset.h"
#include "Unit/StatComponent.h"
#include "Unit/Unit.h"
#include "SynchroPost.h"

namespace StateComponentPrivate
{
	int32 LongerDuration(int32 A, int32 B)
	{
		return A == StatusEffectConst::Infinite || B == StatusEffectConst::Infinite ? StatusEffectConst::Infinite : FMath::Max(A, B);
	}

	int32 ClampStacks(int32 Stacks, int32 MaxStackCount)
	{
		return MaxStackCount == StatusEffectConst::Infinite ? Stacks : FMath::Min(Stacks, MaxStackCount);
	}
}

UStateComponent::UStateComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void UStateComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(UStateComponent, StateTagList);
}

void UStateComponent::BeginPlay()
{
	Super::BeginPlay();
	OwnerUnit = Cast<AUnit>(GetOwner());
}

FGameplayTagContainer UStateComponent::GetStateTags() const
{
	FGameplayTagContainer Container;
	for (const FStateTagEntry& Entry : StateTagList.Entries)
	{
		Container.AddTag(Entry.GetTag());
	}
	return Container;
}

bool UStateComponent::HasStateTag(const FGameplayTag& Tag) const
{
	for (const FStateTagEntry& Entry : StateTagList.Entries)
	{
		if (Entry.GetTag().MatchesTag(Tag))
		{
			return true;
		}
	}
	return false;
}

int32 UStateComponent::GetStatusEffectCount(const FGameplayTag& Tag) const
{
	int32 Count = 0;
	for (const FStateTagEntry& Entry : StateTagList.Entries)
	{
		if (Entry.GetTag() == Tag)
		{
			Count += Entry.StackCount;
		}
	}
	return Count;
}

TArray<FStateTagEntry> UStateComponent::S_ApplyState(const FStateApplySpec& Spec)
{
	if (GetOwnerRole() != ROLE_Authority)
	{
		return {};
	}
	const UStatusEffectDataAsset* StateData = Spec.StateData;
	if (StateData == nullptr || StateData->StatusEffectTag.IsValid() == false)
	{
		UE_LOG(LogSP, Error, TEXT("[State] 상태 DA가 없거나 태그가 비어 있음 → 걸지 않음 | DA=%s"), *GetNameSafe(StateData));
		return {};
	}
	if (Spec.Duration == 0 || Spec.Duration < StatusEffectConst::Infinite)
	{
		UE_LOG(LogSP, Error, TEXT("[State] 지속 시간이 0이거나 -1보다 작음 → 걸지 않음 | DA=%s 턴=%d"), *GetNameSafe(StateData), Spec.Duration);
		return {};
	}
	if (Spec.Stacks <= 0)
	{
		return {};
	}

	FStateTagEntry NewState;
	NewState.DataAsset = StateData;
	NewState.RemainingDuration = Spec.Duration;
	NewState.ParamOverrides = Spec.ParamOverrides;
	NewState.Instigator = Spec.Instigator;
	NewState.Snapshot = MakeShared<FInstigatorSnapshot>(FInstigatorSnapshot::Capture(Spec.Instigator));
	if (StateData->ReapplyRule == EStateReapplyRule::Strongest)
	{
		NewState.Strength = StateData->Strength != nullptr ? StateData->Strength->Resolve(MakeExecution(NewState), GetOwner()) : 0;
	}

	TArray<FStateTagEntry> ChangedStates;
	if (FStateTagEntry* Existing = FindGroup(*StateData, Spec.Instigator))
	{
		if (MergeState(*Existing, NewState, Spec.Stacks) == false)
		{
			return {};
		}
		StateTagList.MarkItemDirty(*Existing);
		ChangedStates.Add(*Existing);
	}
	else
	{
		// 합치지 않는 상태는 스택 수만큼 따로 건다
		const bool bSeparate = StateData->StackGrouping == EStateStackGrouping::Separate;
		const int32 NewStateCount = bSeparate ? Spec.Stacks : 1;
		NewState.StackCount = bSeparate ? 1 : StateComponentPrivate::ClampStacks(Spec.Stacks, StateData->MaxStackCount);
		for (int32 Index = 0; Index < NewStateCount; ++Index)
		{
			NewState.StateId = ++LastStateId;
			StateTagList.MarkItemDirty(StateTagList.Entries.Add_GetRef(NewState));
			ChangedStates.Add(NewState);
		}
	}
	HandleStatesChanged();
	return ChangedStates;
}

FStateTagEntry* UStateComponent::FindGroup(const UStatusEffectDataAsset& StateData, const AActor* Instigator)
{
	if (StateData.StackGrouping == EStateStackGrouping::Separate)
	{
		return nullptr;
	}
	const bool bPerInstigator = StateData.StackGrouping == EStateStackGrouping::PerInstigator;
	return StateTagList.Entries.FindByPredicate([&StateData, Instigator, bPerInstigator](const FStateTagEntry& Entry)
	{
		return Entry.GetTag() == StateData.StatusEffectTag && (bPerInstigator == false || Entry.Instigator == Instigator);
	});
}

bool UStateComponent::MergeState(FStateTagEntry& Existing, const FStateTagEntry& Incoming, int32 AddedStacks)
{
	const bool bStrongest = Incoming.DataAsset->ReapplyRule == EStateReapplyRule::Strongest;
	if (bStrongest && Incoming.Strength < Existing.Strength)
	{
		return false;
	}

	const bool bStronger = bStrongest && Incoming.Strength > Existing.Strength;
	const int32 Duration = bStronger
		? Incoming.RemainingDuration
		: StateComponentPrivate::LongerDuration(Existing.RemainingDuration, Incoming.RemainingDuration);
	if (Duration == Incoming.RemainingDuration)
	{
		// 새 지속 시간을 쓴다. 턴 끝 효과가 건 것이면 이번 턴 끝에는 줄지 않는다
		Existing.bReducesThisTurnEnd = false;
	}
	Existing.RemainingDuration = Duration;
	Existing.StackCount = StateComponentPrivate::ClampStacks(Existing.StackCount + AddedStacks, Incoming.DataAsset->MaxStackCount);

	// 세기가 같으면 먼저 건 사람의 것으로 둔다
	if (bStrongest == false || bStronger)
	{
		Existing.DataAsset = Incoming.DataAsset;
		Existing.ParamOverrides = Incoming.ParamOverrides;
		Existing.Instigator = Incoming.Instigator;
		Existing.Snapshot = Incoming.Snapshot;
		Existing.Strength = Incoming.Strength;
	}
	return true;
}

TArray<FStateTagEntry> UStateComponent::S_RemoveStacks(const FGameplayTag& Tag, int32 MaxStacks, int32 OnlyStateId)
{
	if (GetOwnerRole() != ROLE_Authority)
	{
		return {};
	}

	TArray<FStateTagEntry> RemovedStates;
	int32 StacksLeft = MaxStacks > 0 ? MaxStacks : MAX_int32;
	bool bChanged = false;
	for (int32 Index = 0; Index < StateTagList.Entries.Num() && StacksLeft > 0;)
	{
		FStateTagEntry& Entry = StateTagList.Entries[Index];
		if (Entry.GetTag() != Tag || (OnlyStateId != 0 && Entry.StateId != OnlyStateId))
		{
			++Index;
			continue;
		}
		bChanged = true;
		if (Entry.StackCount > StacksLeft)
		{
			Entry.StackCount -= StacksLeft;
			StateTagList.MarkItemDirty(Entry);
			break;
		}
		StacksLeft -= Entry.StackCount;
		RemovedStates.Add(Entry);
		// 순서(걸린 순서)를 지키며 뺀다
		StateTagList.Entries.RemoveAt(Index);
		StateTagList.MarkArrayDirty();
	}
	if (bChanged)
	{
		HandleStatesChanged();
	}
	return RemovedStates;
}

bool UStateComponent::S_TryExecuteTrigger(const FStateTagEntry& QueuedState, int32 TriggerIndex, bool bIsRemoved, const FCombatIncident& Incident)
{
	if (GetOwnerRole() != ROLE_Authority || OwnerUnit == nullptr)
	{
		return false;
	}
	// 죽은 유닛의 상태는 자기 사망에만 반응한다 (죽으면 폭발)
	const bool bOwnDeath = Incident.Type == ECombatIncidentType::Death && Incident.Victim == OwnerUnit;
	if (OwnerUnit->IsDead() && bOwnDeath == false)
	{
		return false;
	}

	// 줄을 선 동안 스택이나 건 사람이 바뀌었을 수 있어 지금 것을 읽는다. 본체가 자기를 지울 수 있어 복사한다
	FStateTagEntry State = QueuedState;
	if (bIsRemoved == false)
	{
		const FStateTagEntry* CurrentState = StateTagList.Entries.FindByPredicate([&QueuedState](const FStateTagEntry& Entry)
		{
			return Entry.StateId == QueuedState.StateId;
		});
		if (CurrentState == nullptr || CurrentState->DataAsset != QueuedState.DataAsset)
		{
			return false;
		}
		State = *CurrentState;
	}

	const FStatusEffectTrigger& StateTrigger = State.DataAsset->Triggers[TriggerIndex];
	const AActor* CenterActor = nullptr;
	FIntPoint CenterCoordinate = FIntPoint::ZeroValue;
	if (StateTrigger.Trigger.FindCenter(Incident, OwnerUnit, CenterActor, CenterCoordinate) == false)
	{
		return false;
	}

	FEffectExecution Execution = MakeExecution(State);
	Execution.Incident = &Incident;
	if (StateTrigger.HitArea != nullptr)
	{
		// 중심과 방향은 걸린 유닛, 적·아군은 건 사람 기준이다
		FCombatTargetingContext Context;
		Context.Grid = GetWorld()->GetSubsystem<UGridManager>();
		Context.Caster = Execution.Instigator;
		Context.CasterCoordinate = Execution.Origin;
		Context.CasterFaction = State.Snapshot->Faction;
		Context.Params = &Execution.Params;
		Context.SourceAsset = State.DataAsset;
		Execution.Targets = StateTrigger.HitArea->GatherTargets(Context, { CenterCoordinate });
	}
	else
	{
		FAffectedTarget& Target = Execution.Targets.AddDefaulted_GetRef();
		Target.Actor = const_cast<AActor*>(CenterActor);
		Target.Coordinate = CenterCoordinate;
	}
	if (UCombatCondition::CheckOrPass(StateTrigger.Trigger.Condition, Execution, CenterActor) == false)
	{
		return false;
	}

	UCombatEventComponent* EventComp = UCombatEventComponent::Get(this);
	const FCombatSettleLock SettleLock(EventComp);
	StateTrigger.EffectSet.S_Execute(Execution, CenterActor);
	if (EventComp != nullptr)
	{
		FEffectEventPayload Payload = Execution.MakeEventPayload();
		Payload.BodyIndex = TriggerIndex;
		Payload.Subject = OwnerUnit;
		Payload.bHasAim = true;
		Payload.AimCoordinate = CenterCoordinate;
		EventComp->S_PushEffectEvent(Payload);
	}
	return true;
}

void UStateComponent::S_ClearAllStates()
{
	if (GetOwnerRole() != ROLE_Authority || StateTagList.Entries.IsEmpty())
	{
		return;
	}
	StateTagList.Entries.Reset();
	StateTagList.MarkArrayDirty();
	HandleStatesChanged();
}

void UStateComponent::S_BeginTurnEnd()
{
	for (FStateTagEntry& Entry : StateTagList.Entries)
	{
		Entry.bReducesThisTurnEnd = true;
	}
}

void UStateComponent::S_ReduceDurationByOneTurn()
{
	if (GetOwnerRole() != ROLE_Authority)
	{
		return;
	}

	TArray<FStateTagEntry> ExpiredStates;
	for (int32 Index = 0; Index < StateTagList.Entries.Num();)
	{
		FStateTagEntry& Entry = StateTagList.Entries[Index];
		const bool bReduces = Entry.bReducesThisTurnEnd && Entry.RemainingDuration > 0;
		Entry.bReducesThisTurnEnd = false;
		if (bReduces == false)
		{
			++Index;
			continue;
		}
		if (--Entry.RemainingDuration > 0)
		{
			StateTagList.MarkItemDirty(Entry);
			++Index;
			continue;
		}
		ExpiredStates.Add(Entry);
		StateTagList.Entries.RemoveAt(Index);
		StateTagList.MarkArrayDirty();
	}
	HandleStatesChanged();

	// 같은 태그가 여럿 끝나면 하나씩 풀린 것으로 기록한다
	for (int32 Index = 0; Index < ExpiredStates.Num(); ++Index)
	{
		const FStateTagEntry& ExpiredState = ExpiredStates[Index];
		FStateRecord Record;
		Record.StateTag = ExpiredState.GetTag();
		Record.StacksAfter = GetStatusEffectCount(Record.StateTag);
		for (int32 Later = Index + 1; Later < ExpiredStates.Num(); ++Later)
		{
			Record.StacksAfter += ExpiredStates[Later].GetTag() == Record.StateTag ? ExpiredStates[Later].StackCount : 0;
		}
		Record.StacksBefore = Record.StacksAfter + ExpiredState.StackCount;
		Record.ChangedStates = MakeShared<TArray<FStateTagEntry>>(TArray<FStateTagEntry>{ ExpiredState });
		S_PushExpiredEvent(ExpiredState, Record);
	}
}

void UStateComponent::S_PushExpiredEvent(const FStateTagEntry& ExpiredState, const FStateRecord& StateRecord)
{
	UCombatEventComponent* EventComp = UCombatEventComponent::Get(this);
	if (EventComp == nullptr || OwnerUnit == nullptr)
	{
		return;
	}

	// 일으킨 쪽은 비운다: 시간이 다 돼 풀린 것은 누가 한 일이 아니다
	FEffectEventPayload Payload;
	Payload.SourceAsset = ExpiredState.DataAsset;
	Payload.BodyIndex = INDEX_NONE;
	Payload.Subject = OwnerUnit;
	Payload.OriginCoordinate = OwnerUnit->GetGridPosition();

	FAffectedTarget& Target = Payload.Targets.AddDefaulted_GetRef();
	Target.Actor = OwnerUnit;
	Target.Coordinate = Payload.OriginCoordinate;

	FEffectRecord& Record = Payload.Records.AddDefaulted_GetRef();
	Record.Target = OwnerUnit;
	Record.Coordinate = Payload.OriginCoordinate;
	Record.Data = FInstancedStruct::Make(StateRecord);

	EventComp->S_PushEffectEvent(Payload);
}

FEffectExecution UStateComponent::MakeExecution(const FStateTagEntry& State) const
{
	FEffectExecution Execution;
	Execution.Source = this;
	Execution.SourceAsset = State.DataAsset;
	Execution.Origin = OwnerUnit != nullptr ? OwnerUnit->GetGridPosition() : FIntPoint::ZeroValue;
	Execution.Instigator = State.Instigator.Get();
	Execution.Snapshot = State.Snapshot.Get();
	Execution.StatBasis = State.DataAsset->InstigatorStatBasis;
	Execution.Params = State.GetFinalParams();
	Execution.SourceState = &State;
	Execution.StateBearer = GetOwner();
	return Execution;
}

void UStateComponent::HandleStatesChanged()
{
	// 클라에서는 BeginPlay보다 복제가 먼저 올 수 있어 OwnerUnit을 쓰지 않는다
	const AUnit* Unit = Cast<AUnit>(GetOwner());
	if (UStatComponent* StatComponent = Unit != nullptr ? Unit->GetStatComponent() : nullptr)
	{
		TArray<FStatModifierEntry> ModifierEntries;
		for (const FStateTagEntry& State : StateTagList.Entries)
		{
			// 클라에서 DA 참조가 아직 안 풀렸으면 풀린 뒤 OnRep이 다시 온다
			if (State.DataAsset == nullptr || State.DataAsset->StatModifiers.IsEmpty())
			{
				continue;
			}
			const TMap<FName, int32> Params = State.GetFinalParams();
			for (const FStateStatModifier& Modifier : State.DataAsset->StatModifiers)
			{
				FStatModifier& StatModifier = ModifierEntries.AddDefaulted_GetRef().StatModifier;
				StatModifier.StatTag = Modifier.StatTag;
				StatModifier.FlatValue = Modifier.FlatValue.Resolve(Params, State.DataAsset) * State.StackCount;
				StatModifier.PercentValue = Modifier.PercentValue.Resolve(Params, State.DataAsset) * State.StackCount;
			}
		}
		StatComponent->SetStatusEffectModifiers(ModifierEntries);
	}
	OnStateTagRefreshedEvent.Broadcast();
}

void UStateComponent::OnRep_StateTags()
{
	HandleStatesChanged();
}

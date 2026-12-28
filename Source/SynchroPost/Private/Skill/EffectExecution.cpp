#include "Skill/EffectExecution.h"
#include "Interfaces/Damageable.h"
#include "Unit/StatComponent.h"
#include "Unit/Unit.h"

FInstigatorSnapshot FInstigatorSnapshot::Capture(const AActor* Instigator)
{
	FInstigatorSnapshot Snapshot;
	if (const AUnit* Unit = Cast<AUnit>(Instigator))
	{
		Snapshot.Faction = Unit->GetFaction();
		if (const UStatComponent* StatComponent = Unit->GetStatComponent())
		{
			Snapshot.Stats = StatComponent->CaptureFinalStats();
			Snapshot.Health = StatComponent->GetCurrentHealth();
		}
	}
	return Snapshot;
}

bool FEffectExecution::ReadsSnapshot(ECombatValueOwner Owner) const
{
	if (Owner != ECombatValueOwner::Instigator || Snapshot == nullptr)
	{
		return false;
	}
	const AUnit* Unit = Cast<AUnit>(Instigator);
	return StatBasis == EInstigatorStatBasis::Snapshot || IsValid(Unit) == false || Unit->IsDead();
}

int32 FEffectExecution::GetStat(ECombatValueOwner Owner, const AActor* Target, const FGameplayTag& StatTag) const
{
	if (ReadsSnapshot(Owner))
	{
		return Snapshot->Stats.FindRef(StatTag);
	}
	const AUnit* Unit = Cast<AUnit>(GetOwnerActor(Owner, Target));
	const UStatComponent* StatComponent = Unit != nullptr ? Unit->GetStatComponent() : nullptr;
	return StatComponent != nullptr ? StatComponent->GetStat(StatTag) : 0;
}

int32 FEffectExecution::GetHealth(ECombatValueOwner Owner, const AActor* Target) const
{
	if (ReadsSnapshot(Owner))
	{
		return Snapshot->Health;
	}
	const AActor* Actor = GetOwnerActor(Owner, Target);
	return Actor != nullptr && Actor->Implements<UDamageable>() ? IDamageable::Execute_GetCurrentHealth(Actor) : 0;
}

FEffectEventPayload FEffectExecution::MakeEventPayload() const
{
	FEffectEventPayload Payload;
	Payload.SourceAsset = SourceAsset;
	Payload.Instigator = Instigator;
	Payload.OriginCoordinate = Origin;
	Payload.MetCastConditions = MetCastConditions;
	Payload.Targets = Targets;
	Payload.Records = Records;
	return Payload;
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

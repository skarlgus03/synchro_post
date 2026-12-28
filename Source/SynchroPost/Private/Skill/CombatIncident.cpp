#include "Skill/CombatIncident.h"
#include "Unit/Unit.h"

TArray<FStateTagEntry> FCombatIncident::CollectChangedStates() const
{
	TArray<FStateTagEntry> ChangedStates;
	for (const FEffectRecord& Record : Records)
	{
		const FStateRecord* State = Record.Data.GetPtr<FStateRecord>();
		if (State != nullptr && State->ChangedStates.IsValid())
		{
			ChangedStates.Append(*State->ChangedStates);
		}
	}
	return ChangedStates;
}

TArray<FCombatIncident> FCombatIncident::CollectFromRecords(const TArray<FEffectRecord>& Records, AActor* Instigator)
{
	TArray<FCombatIncident> Incidents;
	auto AddRecord = [&Incidents, Instigator](ECombatIncidentType Type, const FEffectRecord& Record)
	{
		FCombatIncident* Incident = Incidents.FindByPredicate([Type, &Record](const FCombatIncident& Existing)
		{
			return Existing.Type == Type && Existing.Victim == Record.Target;
		});
		if (Incident == nullptr)
		{
			Incident = &Incidents.AddDefaulted_GetRef();
			Incident->Type = Type;
			Incident->Instigator = Instigator;
			Incident->Victim = Record.Target;
			Incident->VictimCoordinate = Record.Coordinate;
		}
		Incident->Records.Add(Record);
	};

	for (const FEffectRecord& Record : Records)
	{
		if (Record.Target.IsValid() == false)
		{
			continue;
		}
		if (const FHealthRecord* Health = Record.Data.GetPtr<FHealthRecord>())
		{
			if (Health->HealthAfter < Health->HealthBefore)
			{
				AddRecord(ECombatIncidentType::Damage, Record);
				if (Health->HealthAfter <= 0 && Record.Target->IsA<AUnit>())
				{
					AddRecord(ECombatIncidentType::Death, Record);
				}
			}
			else if (Health->HealthAfter > Health->HealthBefore)
			{
				AddRecord(ECombatIncidentType::Heal, Record);
			}
		}
		else if (const FStateRecord* State = Record.Data.GetPtr<FStateRecord>())
		{
			AddRecord(State->StacksAfter < State->StacksBefore ? ECombatIncidentType::StateRemoved : ECombatIncidentType::StateApplied, Record);
		}
	}
	return Incidents;
}

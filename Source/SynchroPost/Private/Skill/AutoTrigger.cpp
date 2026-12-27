#include "Skill/AutoTrigger.h"
#include "Unit/Unit.h"

bool FAutoTrigger::Matches(const FCombatIncident& Incident, const AActor* Me) const
{
	if (Incident.Type != IncidentType)
	{
		return false;
	}
	switch (MyRole)
	{
	case ECombatIncidentRole::Victim:     return Incident.Victim == Me;
	case ECombatIncidentRole::Instigator: return Incident.Instigator == Me;
	case ECombatIncidentRole::Any:        return true;
	}
	return false;
}

bool FAutoTrigger::FindCenter(const FCombatIncident& Incident, AActor* Me, const AActor*& OutActor, FIntPoint& OutCoordinate) const
{
	OutActor = nullptr;
	switch (Center)
	{
	case EAutoTriggerCenter::Self:       OutActor = Me; break;
	case EAutoTriggerCenter::Victim:     OutActor = Incident.Victim.Get(); break;
	case EAutoTriggerCenter::Instigator: OutActor = Incident.Instigator.Get(); break;
	}

	// 유닛은 줄을 선 동안 움직였을 수 있어 지금 칸을 본다. 죽은 유닛은 죽은 칸이 그대로 남아 있다 (UGridManager::HandleUnitDied)
	if (const AUnit* Unit = Cast<AUnit>(OutActor))
	{
		OutCoordinate = Unit->GetGridPosition();
		return true;
	}
	OutCoordinate = Incident.VictimCoordinate;
	return OutActor != nullptr && Incident.Victim == OutActor;
}

#include "Skill/EffectExecution.h"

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

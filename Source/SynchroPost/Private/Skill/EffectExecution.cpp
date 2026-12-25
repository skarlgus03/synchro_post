#include "Skill/EffectExecution.h"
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

FEffectEventPayload FEffectExecution::MakeEventPayload() const
{
	FEffectEventPayload Payload;
	Payload.SourceAsset = SourceAsset;
	Payload.Instigator = Instigator;
	Payload.OriginCoordinate = Origin;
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

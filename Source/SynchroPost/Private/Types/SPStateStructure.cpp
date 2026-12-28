#include "Types/SPStateStructure.h"
#include "StatusEffect/StatusEffectDataAsset.h"

FGameplayTag FStateTagEntry::GetTag() const
{
	return DataAsset != nullptr ? DataAsset->StatusEffectTag : FGameplayTag();
}

TMap<FName, int32> FStateTagEntry::GetFinalParams() const
{
	TMap<FName, int32> FinalParams;
	if (DataAsset != nullptr)
	{
		for (const TPair<FName, FSkillParam>& Pair : DataAsset->Params)
		{
			FinalParams.Add(Pair.Key, Pair.Value.Value);
		}
	}
	for (const FStateParamOverride& Override : ParamOverrides)
	{
		FinalParams.Add(Override.ParamName, Override.Value);
	}
	return FinalParams;
}

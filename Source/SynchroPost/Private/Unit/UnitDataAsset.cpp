#include "Unit/UnitDataAsset.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#include "Skill/SkillActivation.h"
#include "Types/SPGameplayTags.h"

#define LOCTEXT_NAMESPACE "UnitDataAsset"

EDataValidationResult UUnitDataAsset::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = CombineDataValidationResults(Super::IsDataValid(Context), EDataValidationResult::Valid);
	for (const TPair<FGameplayTag, TObjectPtr<USkillDataAsset>>& Pair : SkillDataAssetMap)
	{
		if (Pair.Key.IsValid() == false)
		{
			Context.AddError(LOCTEXT("EmptySlot", "스킬 칸에 슬롯 태그가 비어 있다."));
			Result = EDataValidationResult::Invalid;
		}
		if (Pair.Key != SPTags::Skill::Slot::Unit::Skill1 || Pair.Value == nullptr)
		{
			continue;
		}

		// 침묵은 1스킬을 막지 않는다. 수동 발동 방식의 기본값에 침묵이 있어 빼는 것을 잊기 쉽다.
		// 상위 태그(StatusEffect.CC)를 적어도 침묵에 막힌다
		for (const USkillActivation* Activation : Pair.Value->Activations)
		{
			if (Activation != nullptr && Activation->IsA<USkillActivation_Manual>()
				&& SPTags::StatusEffect::CC::Silence.GetTag().MatchesAny(Activation->BlockingTags))
			{
				Context.AddWarning(FText::Format(LOCTEXT("Skill1Silence", "1스킬이 침묵에 막힌다: {0}. BlockingTags에서 침묵을 뺀다."),
					FText::FromName(Pair.Value->GetFName())));
			}
		}
	}
	return Result;
}

#undef LOCTEXT_NAMESPACE
#endif

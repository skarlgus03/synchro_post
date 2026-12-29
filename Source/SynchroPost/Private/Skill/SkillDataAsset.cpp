#include "Skill/SkillDataAsset.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#include "Skill/EffectDataValidation.h"
#include "Skill/FinalSkill.h"

#define LOCTEXT_NAMESPACE "SkillDataAsset"

EDataValidationResult USkillDataAsset::IsDataValid(FDataValidationContext& Context) const
{
	const EDataValidationResult Result = Super::IsDataValid(Context);

	TArray<FText> Errors;
	FEffectSetNames Names;
	EffectDataValidation::CollectSkillErrors(FFinalSkill::FromAsset(*this), Names, Errors);
	EffectDataValidation::CollectReferenceErrors(*this, Params, Names.CastConditions, Errors);

	for (const FText& Error : Errors)
	{
		Context.AddError(Error);
	}
	return CombineDataValidationResults(Result, Errors.IsEmpty() ? EDataValidationResult::Valid : EDataValidationResult::Invalid);
}

#undef LOCTEXT_NAMESPACE
#endif

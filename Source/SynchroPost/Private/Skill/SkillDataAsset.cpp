#include "Skill/SkillDataAsset.h"
#include "Skill/CombatEffect.h"
#include "Skill/CombatPresentation.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"

#define LOCTEXT_NAMESPACE "SkillDataAsset"

EDataValidationResult USkillDataAsset::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = Super::IsDataValid(Context);

	TSet<FName> UsedNames;
	for (const UCombatEffect* Effect : Effects)
	{
		if (Effect == nullptr)
		{
			Context.AddError(LOCTEXT("EmptyEffect", "Effects에 빈 칸이 있다."));
			Result = EDataValidationResult::Invalid;
			continue;
		}
		if (Effect->GetEffectName().IsNone())
		{
			continue;
		}

		bool bAlreadyUsed = false;
		UsedNames.Add(Effect->GetEffectName(), &bAlreadyUsed);
		if (bAlreadyUsed)
		{
			Context.AddError(FText::Format(LOCTEXT("DuplicateEffectName", "EffectName이 겹친다: {0}"),
				FText::FromName(Effect->GetEffectName())));
			Result = EDataValidationResult::Invalid;
		}
	}

	if (Presentation != nullptr)
	{
		TArray<FText> Errors;
		for (const UPresentationStep* Step : Presentation->Steps)
		{
			if (Step != nullptr)
			{
				Step->CollectErrors(UsedNames, Errors);
			}
		}
		for (const FText& Error : Errors)
		{
			Context.AddError(Error);
			Result = EDataValidationResult::Invalid;
		}
	}
	return Result;
}

#undef LOCTEXT_NAMESPACE
#endif

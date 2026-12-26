#include "Skill/SkillDataAsset.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#include "Skill/CombatHitArea.h"
#include "Skill/EffectDataValidation.h"
#include "Skill/SkillActivation.h"
#include "Skill/SkillAimRule.h"

#define LOCTEXT_NAMESPACE "SkillDataAsset"

EDataValidationResult USkillDataAsset::IsDataValid(FDataValidationContext& Context) const
{
	const EDataValidationResult Result = Super::IsDataValid(Context);

	TArray<FText> Errors;
	FEffectSetNames Names;
	int32 ManualCount = 0;
	for (const USkillActivation* Activation : Activations)
	{
		if (Activation == nullptr)
		{
			Errors.Add(LOCTEXT("EmptyActivation", "Activations에 빈 칸이 있다."));
			continue;
		}

		// 발동 방식의 이름도 시전 시 조건처럼 읽으므로 한 묶음으로 겹침을 본다
		bool bAlreadyUsed = false;
		Names.CastConditions.Add(Activation->Label, &bAlreadyUsed);
		if (Activation->Label.IsNone() || bAlreadyUsed)
		{
			Errors.Add(FText::Format(LOCTEXT("BadLabel", "발동 방식의 이름이 비었거나 겹친다: {0}"), FText::FromName(Activation->Label)));
		}

		if (const USkillActivation_Manual* Manual = Cast<USkillActivation_Manual>(Activation))
		{
			++ManualCount;
			if (Manual->AimRule == nullptr)
			{
				Errors.Add(LOCTEXT("EmptyAimRule", "수동 발동 방식에 찍기 규칙이 없다."));
			}
		}
	}
	if (Activations.IsEmpty())
	{
		Errors.Add(LOCTEXT("NoActivation", "발동 방식이 없어 쓸 수 없는 스킬이다."));
	}
	if (ManualCount > 1)
	{
		Errors.Add(LOCTEXT("ManyManuals", "수동 발동 방식은 하나까지만 둘 수 있다."));
	}
	if (HitArea == nullptr)
	{
		Errors.Add(LOCTEXT("EmptyHitArea", "맞는 범위가 비어 있다."));
	}

	EffectDataValidation::CollectEffectSetErrors(EffectSet, Names, Errors);
	EffectDataValidation::CollectReferenceErrors(*this, Params, Names.CastConditions, Errors);

	for (const FText& Error : Errors)
	{
		Context.AddError(Error);
	}
	return Errors.IsEmpty() ? Result : EDataValidationResult::Invalid;
}

#undef LOCTEXT_NAMESPACE
#endif

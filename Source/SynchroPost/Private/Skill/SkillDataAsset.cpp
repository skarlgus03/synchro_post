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
		if (Activation->Label.IsNone() == false)
		{
			Names.CastConditions.Add(Activation->Label, &bAlreadyUsed);
		}
		if (Activation->Label.IsNone() || bAlreadyUsed)
		{
			Errors.Add(FText::Format(LOCTEXT("BadLabel", "발동 방식의 이름이 비었거나 겹친다: {0}"), FText::FromName(Activation->Label)));
		}

		// 비용은 자원마다 한 줄이라고 보고 한 줄씩 검사한다
		TSet<FGameplayTag> CostTags;
		for (const FSkillCost& Cost : Activation->Cost)
		{
			bool bAlreadyPaid = false;
			CostTags.Add(Cost.ResourceTag, &bAlreadyPaid);
			if (Cost.ResourceTag.IsValid() == false || bAlreadyPaid)
			{
				Errors.Add(FText::Format(LOCTEXT("BadCost", "발동 방식 {0}의 비용에 자원 태그가 비었거나 겹친다: {1}"),
					FText::FromName(Activation->Label), FText::FromName(Cost.ResourceTag.GetTagName())));
			}
		}

		if (const USkillActivation_Manual* Manual = Cast<USkillActivation_Manual>(Activation))
		{
			++ManualCount;
			if (Manual->AimRule == nullptr)
			{
				Errors.Add(LOCTEXT("EmptyAimRule", "수동 발동 방식에 찍기 규칙이 없다."));
			}
		}
		else if (const USkillActivation_Auto* Auto = Cast<USkillActivation_Auto>(Activation))
		{
			EffectDataValidation::CollectTriggerErrors(Auto->Trigger, HitArea, FText::FromName(Auto->Label), Errors);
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
	return CombineDataValidationResults(Result, Errors.IsEmpty() ? EDataValidationResult::Valid : EDataValidationResult::Invalid);
}

#undef LOCTEXT_NAMESPACE
#endif

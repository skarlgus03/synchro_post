#include "Skill/SkillUpgradeDataAsset.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#include "Skill/CombatCondition.h"
#include "Skill/CombatEffect.h"
#include "Skill/CombatHitArea.h"
#include "Skill/EffectDataValidation.h"
#include "Skill/FinalSkill.h"
#include "Skill/PresentationStep.h"
#include "Skill/SkillActivation.h"
#include "Skill/SkillDataAsset.h"
#include "Skill/SkillUpgradeMerge.h"

#define LOCTEXT_NAMESPACE "SkillUpgradeDataAsset"

namespace SkillUpgradeDataAssetPrivate
{
	bool HasNewPart(const FSkillEffectChange& Change) { return Change.Effect != nullptr; }
	bool HasNewPart(const FSkillStepChange& Change) { return Change.Step != nullptr; }
	bool HasNewPart(const FSkillActivationChange& Change) { return Change.Activation != nullptr; }
	bool HasNewPart(const FSkillCastConditionChange& Change) { return Change.CastCondition.Condition != nullptr; }

	template <typename ChangeType>
	void CollectListErrors(const TArray<ChangeType>& Changes, const TSet<FName>& BaseNames, const FText& ListName, TArray<FText>& OutErrors)
	{
		TSet<FName> ChangedNames;
		for (const ChangeType& Change : Changes)
		{
			const FText TargetName = FText::FromName(Change.TargetName);
			const bool bAdds = Change.Type == ESkillPartChangeType::Add;
			if (Change.Type != ESkillPartChangeType::Remove && HasNewPart(Change) == false)
			{
				OutErrors.Add(FText::Format(LOCTEXT("EmptyPart", "{0}: 추가하거나 교체할 새 줄이 비어 있다 (Target Name: {1})."), ListName, TargetName));
			}
			if (Change.TargetName.IsNone())
			{
				if (bAdds == false)
				{
					OutErrors.Add(FText::Format(LOCTEXT("NoTargetName", "{0}: 교체하거나 제거할 줄의 Target Name이 비어 있다."), ListName));
				}
				continue;
			}
			if (BaseNames.Contains(Change.TargetName) == false)
			{
				OutErrors.Add(FText::Format(LOCTEXT("UnknownTarget", "{0}: 대상 스킬에 없는 이름을 가리킨다: {1}"), ListName, TargetName));
				continue;
			}
			bool bAlreadyChanged = false;
			if (bAdds == false)
			{
				ChangedNames.Add(Change.TargetName, &bAlreadyChanged);
			}
			if (bAlreadyChanged)
			{
				OutErrors.Add(FText::Format(LOCTEXT("ChangedTwice", "{0}: 같은 줄을 두 번 교체하거나 제거한다: {1}"), ListName, TargetName));
			}
		}
	}

	TSet<FName> CollectLabels(const USkillDataAsset& Skill)
	{
		TSet<FName> Labels;
		for (const USkillActivation* Activation : Skill.Activations)
		{
			if (Activation != nullptr)
			{
				Labels.Add(Activation->Label);
			}
		}
		return Labels;
	}

	TSet<FName> CollectCastConditionNames(const USkillDataAsset& Skill)
	{
		TSet<FName> Names;
		for (const FCombatCastCondition& CastCondition : Skill.EffectSet.CastConditions)
		{
			Names.Add(CastCondition.Name);
		}
		return Names;
	}
}

EDataValidationResult USkillUpgradeDataAsset::IsDataValid(FDataValidationContext& Context) const
{
	using namespace SkillUpgradeDataAssetPrivate;

	const EDataValidationResult Result = Super::IsDataValid(Context);
	if (TargetSkill == nullptr)
	{
		Context.AddError(LOCTEXT("NoTargetSkill", "대상 스킬이 비어 있다."));
		return EDataValidationResult::Invalid;
	}

	TArray<FText> Errors;

	// 기본 스킬의 이름만 모은다. 기본 스킬 자체의 오류는 그 DA를 저장할 때 나온다
	FEffectSetNames BaseNames;
	TArray<FText> IgnoredErrors;
	EffectDataValidation::CollectSkillErrors(FFinalSkill::FromAsset(*TargetSkill), BaseNames, IgnoredErrors);

	CollectListErrors(ActivationChanges, CollectLabels(*TargetSkill), LOCTEXT("Activations", "Activation Changes"), Errors);
	CollectListErrors(CastConditionChanges, CollectCastConditionNames(*TargetSkill), LOCTEXT("CastConditions", "Cast Condition Changes"), Errors);
	CollectListErrors(EffectChanges, BaseNames.EffectNames, LOCTEXT("Effects", "Effect Changes"), Errors);
	CollectListErrors(StepChanges, BaseNames.StepNames, LOCTEXT("Steps", "Step Changes"), Errors);
	if (PresentationSteps.IsEmpty() == false && StepChanges.IsEmpty() == false)
	{
		Errors.Add(LOCTEXT("WholeAndSteps", "Presentation Steps(대본 전체)와 Step Changes를 같이 적었다. 하나만 쓴다."));
	}

	for (const FSkillParamChange& Change : ParamChanges)
	{
		if (TargetSkill->Params.Contains(Change.ParamName) == false)
		{
			Errors.Add(FText::Format(LOCTEXT("UnknownParam", "Param Changes: 대상 스킬에 없는 수치를 바꾼다: {0}"), FText::FromName(Change.ParamName)));
		}
	}
	for (const TPair<FName, FSkillParam>& Pair : NewParams)
	{
		if (Pair.Key.IsNone() || TargetSkill->Params.Contains(Pair.Key))
		{
			Errors.Add(FText::Format(LOCTEXT("BadNewParam", "New Params: 이름이 비었거나 대상 스킬에 이미 있다: {0}"), FText::FromName(Pair.Key)));
		}
	}

	// 없는 이름은 위에서 다 알렸다. 틀린 채로 합치면 같은 말을 로그로 또 하므로, 맞을 때만 합친 결과를 검사한다
	if (Errors.IsEmpty())
	{
		const FFinalSkill Merged = SkillUpgradeMerge::Merge(*TargetSkill, { this });
		FEffectSetNames MergedNames;
		EffectDataValidation::CollectSkillErrors(Merged, MergedNames, Errors);
		EffectDataValidation::CollectReferenceErrors(Merged, MergedNames.CastConditions, Errors);

		// 이름을 맞추느라 복사된 부품은 원본의 소속을 알 수 없어, 이 DA에 적힌 것을 따로 본다
		EffectDataValidation::CollectReferenceErrors(*this, Merged.Params, MergedNames.CastConditions, Errors);
	}

	// 같은 부품을 합친 결과와 이 DA에서 두 번 보므로 같은 말은 한 번만 한다
	TSet<FString> Reported;
	for (const FText& Error : Errors)
	{
		bool bAlreadyReported = false;
		Reported.Add(Error.ToString(), &bAlreadyReported);
		if (bAlreadyReported == false)
		{
			Context.AddError(Error);
		}
	}
	return CombineDataValidationResults(Result, Errors.IsEmpty() ? EDataValidationResult::Valid : EDataValidationResult::Invalid);
}

#undef LOCTEXT_NAMESPACE
#endif

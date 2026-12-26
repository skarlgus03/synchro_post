#include "Skill/PresentationCondition.h"
#include "Skill/EffectDataValidation.h"

#define LOCTEXT_NAMESPACE "PresentationCondition"

void UPresentationCondition_CastConditionMet::CollectErrors(const FEffectSetNames& KnownNames, TArray<FText>& OutErrors) const
{
	if (KnownNames.CastConditions.Contains(CastConditionName) == false)
	{
		OutErrors.Add(FText::Format(LOCTEXT("UnknownCastCondition", "연출 조건이 없는 시전 시 조건을 가리킨다: {0}"), FText::FromName(CastConditionName)));
	}
}

void UPresentationCondition_ResultCount::CollectErrors(const FEffectSetNames& KnownNames, TArray<FText>& OutErrors) const
{
	if (EffectName.IsNone() == false && KnownNames.EffectNames.Contains(EffectName) == false)
	{
		OutErrors.Add(FText::Format(LOCTEXT("UnknownEffectName", "연출 조건이 없는 EffectName을 가리킨다: {0}"), FText::FromName(EffectName)));
	}
}

void UPresentationCondition_Not::CollectErrors(const FEffectSetNames& KnownNames, TArray<FText>& OutErrors) const
{
	if (Condition == nullptr)
	{
		OutErrors.Add(LOCTEXT("EmptyNot", "연출 조건 '아님'의 안쪽이 비어 있다."));
		return;
	}
	Condition->CollectErrors(KnownNames, OutErrors);
}

#undef LOCTEXT_NAMESPACE

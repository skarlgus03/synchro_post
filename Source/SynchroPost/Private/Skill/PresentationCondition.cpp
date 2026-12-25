#include "Skill/PresentationCondition.h"

#define LOCTEXT_NAMESPACE "PresentationCondition"

void UPresentationCondition_ResultCount::CollectErrors(const TSet<FName>& KnownEffectNames, TArray<FText>& OutErrors) const
{
	if (EffectName.IsNone() == false && KnownEffectNames.Contains(EffectName) == false)
	{
		OutErrors.Add(FText::Format(LOCTEXT("UnknownEffectName", "연출 조건이 없는 EffectName을 가리킨다: {0}"), FText::FromName(EffectName)));
	}
}

void UPresentationCondition_Not::CollectErrors(const TSet<FName>& KnownEffectNames, TArray<FText>& OutErrors) const
{
	if (Condition == nullptr)
	{
		OutErrors.Add(LOCTEXT("EmptyNot", "연출 조건 '아님'의 안쪽이 비어 있다."));
		return;
	}
	Condition->CollectErrors(KnownEffectNames, OutErrors);
}

#undef LOCTEXT_NAMESPACE

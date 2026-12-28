#include "StatusEffect/StatusEffectDataAsset.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#include "Skill/CombatHitArea.h"
#include "Skill/EffectDataValidation.h"

#define LOCTEXT_NAMESPACE "StatusEffectDataAsset"

EDataValidationResult UStatusEffectDataAsset::IsDataValid(FDataValidationContext& Context) const
{
	const EDataValidationResult Result = Super::IsDataValid(Context);

	TArray<FText> Errors;
	if (StatusEffectTag.IsValid() == false)
	{
		Errors.Add(LOCTEXT("EmptyTag", "상태 태그가 비어 있다."));
	}
	if (MaxStackCount == 0 || MaxStackCount < StatusEffectConst::Infinite)
	{
		Errors.Add(LOCTEXT("BadMaxStack", "최대 스택은 1 이상이거나 -1(무제한)이어야 한다."));
	}
	if (StackGrouping == EStateStackGrouping::Separate && MaxStackCount != 1)
	{
		Errors.Add(LOCTEXT("SeparateStack", "Separate는 걸 때마다 따로 걸려 스택이 쌓이지 않는다. 최대 스택을 1로 둔다."));
	}
	if (ReapplyRule == EStateReapplyRule::Strongest && Strength == nullptr)
	{
		Errors.Add(LOCTEXT("EmptyStrength", "Strongest는 비교할 Strength가 필요하다."));
	}
	for (const FStateStatModifier& Modifier : StatModifiers)
	{
		if (Modifier.StatTag.IsValid() == false)
		{
			Errors.Add(LOCTEXT("EmptyStatTag", "스탯 보정에 스탯 태그가 비어 있다."));
		}
	}

	// 시전 시 조건의 이름은 줄마다 따로지만, 부품을 따라가는 검사는 DA 전체를 한 번에 봐서 모아 둔다
	TSet<FName> AllCastConditions;
	for (int32 Index = 0; Index < Triggers.Num(); ++Index)
	{
		const FStatusEffectTrigger& StateTrigger = Triggers[Index];
		const FText TriggerName = FText::Format(LOCTEXT("TriggerName", "Triggers[{0}]"), Index);
		EffectDataValidation::CollectTriggerErrors(StateTrigger.Trigger, StateTrigger.HitArea, TriggerName, Errors);

		const bool bStateIncident = StateTrigger.Trigger.IncidentType == ECombatIncidentType::StateApplied
			|| StateTrigger.Trigger.IncidentType == ECombatIncidentType::StateRemoved;
		if (bStateIncident && StateTrigger.bOnlyThisState && StateTrigger.Trigger.MyRole == ECombatIncidentRole::Instigator)
		{
			Errors.Add(FText::Format(LOCTEXT("OwnStateInstigator", "{0}: 이 상태가 걸리거나 풀리는 일에서 나는 당한 쪽이다. My Role을 Victim으로 바꾼다."), TriggerName));
		}

		FEffectSetNames Names;
		EffectDataValidation::CollectEffectSetErrors(StateTrigger.EffectSet, Names, Errors);
		AllCastConditions.Append(Names.CastConditions);
	}
	EffectDataValidation::CollectReferenceErrors(*this, Params, AllCastConditions, Errors);

	for (const FText& Error : Errors)
	{
		Context.AddError(Error);
	}
	return CombineDataValidationResults(Result, Errors.IsEmpty() ? EDataValidationResult::Valid : EDataValidationResult::Invalid);
}

#undef LOCTEXT_NAMESPACE
#endif

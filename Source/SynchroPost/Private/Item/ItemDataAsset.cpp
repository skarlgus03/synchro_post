#include "Item/ItemDataAsset.h"
#include "Unit/StatComponent.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"

#define LOCTEXT_NAMESPACE "ItemDataAsset"

EDataValidationResult UItemDataAsset::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = Super::IsDataValid(Context);

	if (EquipmentTag.IsValid() == false)
	{
		Context.AddError(LOCTEXT("NoEquipmentTag", "EquipmentTag가 비어 있다. 어느 칸에도 낄 수 없다."));
		Result = EDataValidationResult::Invalid;
	}

	for (const FStatModifier& Modifier : ItemStatModifiers)
	{
		if (Modifier.StatTag.IsValid() == false)
		{
			Context.AddError(LOCTEXT("NoStatTag", "StatTag가 빈 보정이 있다."));
			Result = EDataValidationResult::Invalid;
			continue;
		}

		// 기믹 스탯은 Flat만, 내성은 Percent만 읽는다 (EStatModifierTarget, StatComponent.h)
		const EStatModifierTarget Target = UStatComponent::GetModifierTarget(Modifier.StatTag);
		if (Target == EStatModifierTarget::Gimmick && Modifier.PercentValue != 0)
		{
			Context.AddWarning(FText::Format(
				LOCTEXT("GimmickPercentIgnored", "{0}: 기믹 스탯은 FlatValue만 읽는다. PercentValue는 무시된다."),
				FText::FromName(Modifier.StatTag.GetTagName())));
		}
		else if (Target == EStatModifierTarget::Resistance && Modifier.FlatValue != 0)
		{
			Context.AddWarning(FText::Format(
				LOCTEXT("ResistanceFlatIgnored", "{0}: 내성은 PercentValue(%p)만 읽는다. FlatValue는 무시된다."),
				FText::FromName(Modifier.StatTag.GetTagName())));
		}
	}

	return Result;
}

#undef LOCTEXT_NAMESPACE
#endif

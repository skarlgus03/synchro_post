#include "Skill/EffectDataValidation.h"

#if WITH_EDITOR
#include "Skill/CombatCondition.h"
#include "Skill/CombatEffect.h"
#include "Skill/CombatEffectSet.h"
#include "Skill/PresentationStep.h"
#include "UObject/UnrealType.h"

#define LOCTEXT_NAMESPACE "EffectDataValidation"

namespace EffectDataValidationPrivate
{
	struct FReferenceCheck
	{
		const UObject& Asset;
		const TMap<FName, FSkillParam>& Params;
		const TSet<FName>& CastConditions;
		TArray<FText>& OutErrors;
		TSet<const UObject*> Visited;

		void CheckNumber(const UObject& Owner, const FProperty& Property, const FEffectNumber& Number)
		{
			if (Number.ParamName.IsNone())
			{
				return;
			}
			const FFormatNamedArguments Args = {
				{ TEXT("Owner"), Owner.GetClass()->GetDisplayNameText() },
				{ TEXT("Property"), Property.GetDisplayNameText() },
				{ TEXT("Param"), FText::FromName(Number.ParamName) } };

			const FSkillParam* Param = Params.Find(Number.ParamName);
			if (Param == nullptr)
			{
				OutErrors.Add(FText::Format(LOCTEXT("UnknownParam", "{Owner}의 {Property}이(가) 없는 파라미터를 가리킨다: {Param}"), Args));
			}
			else if (Param->Unit != ESkillParamUnit::Percent && Property.GetMetaData(TEXT("EffectUnit")) == TEXT("Percent"))
			{
				OutErrors.Add(FText::Format(LOCTEXT("FlatParamInPercent", "{Owner}의 {Property}은(는) 퍼센트 칸인데 Flat 파라미터를 가리킨다: {Param}"), Args));
			}
		}

		void CheckObject(const UObject& Object)
		{
			bool bAlreadyVisited = false;
			Visited.Add(&Object, &bAlreadyVisited);
			if (bAlreadyVisited)
			{
				return;
			}

			if (const UCombatCondition_CastConditionMet* Condition = Cast<UCombatCondition_CastConditionMet>(&Object))
			{
				if (CastConditions.Contains(Condition->CastConditionName) == false)
				{
					OutErrors.Add(FText::Format(LOCTEXT("UnknownCastCondition", "조건이 없는 시전 시 조건을 가리킨다: {0}"), FText::FromName(Condition->CastConditionName)));
				}
			}

			// 순회기는 구조체와 컨테이너 안까지만 들어간다 (UnrealType.h EPropertyValueIteratorFlags::FullRecursion).
			// 끼운 부품(Instanced)은 직접 따라간다. 아이콘 같은 일반 에셋 참조는 따라가지 않는다
			for (const TPair<const FProperty*, const void*>& Pair : TPropertyValueRange<FProperty>(Object.GetClass(), &Object))
			{
				if (const FStructProperty* StructProperty = CastField<FStructProperty>(Pair.Key))
				{
					if (StructProperty->Struct == FEffectNumber::StaticStruct())
					{
						CheckNumber(Object, *StructProperty, *static_cast<const FEffectNumber*>(Pair.Value));
					}
				}
				else if (const FObjectProperty* ObjectProperty = CastField<FObjectProperty>(Pair.Key))
				{
					const UObject* Part = ObjectProperty->HasAnyPropertyFlags(CPF_InstancedReference | CPF_PersistentInstance)
						? ObjectProperty->GetObjectPropertyValue(Pair.Value) : nullptr;
					if (Part == nullptr)
					{
						continue;
					}
					// 디테일 창에는 정상으로 보이지만 저장하면 빈 칸이 되고, 연출 Step이면 복제되지 않아 대본이 멈춘다
					if (Part->IsIn(&Asset) == false)
					{
						OutErrors.Add(FText::Format(LOCTEXT("PartOutsideAsset", "{0}의 {1}이(가) 이 에셋 밖의 객체를 가리켜 저장되지 않는다. 칸을 지우고 새로 만든다: {2}"),
							Object.GetClass()->GetDisplayNameText(), ObjectProperty->GetDisplayNameText(), Part->GetClass()->GetDisplayNameText()));
						continue;
					}
					CheckObject(*Part);
				}
			}
		}
	};
}

void EffectDataValidation::CollectEffectSetErrors(const FCombatEffectSet& EffectSet, FEffectSetNames& OutNames, TArray<FText>& OutErrors)
{
	for (const FCombatCastCondition& CastCondition : EffectSet.CastConditions)
	{
		if (CastCondition.Name.IsNone())
		{
			OutErrors.Add(LOCTEXT("EmptyCastCondition", "이름이 빈 시전 시 조건이 있다."));
			continue;
		}
		bool bAlreadyUsed = false;
		OutNames.CastConditions.Add(CastCondition.Name, &bAlreadyUsed);
		if (bAlreadyUsed)
		{
			OutErrors.Add(FText::Format(LOCTEXT("DuplicateCastCondition", "시전 시 조건의 이름이 겹친다 (발동 방식 이름 포함): {0}"), FText::FromName(CastCondition.Name)));
		}
	}

	for (const UCombatEffect* Effect : EffectSet.Effects)
	{
		if (Effect == nullptr)
		{
			OutErrors.Add(LOCTEXT("EmptyEffect", "Effects에 빈 칸이 있다."));
			continue;
		}
		if (Effect->GetEffectName().IsNone())
		{
			continue;
		}
		bool bAlreadyUsed = false;
		OutNames.EffectNames.Add(Effect->GetEffectName(), &bAlreadyUsed);
		if (bAlreadyUsed)
		{
			OutErrors.Add(FText::Format(LOCTEXT("DuplicateEffectName", "EffectName이 겹친다: {0}"), FText::FromName(Effect->GetEffectName())));
		}
	}

	for (const UPresentationStep* Step : EffectSet.PresentationSteps)
	{
		if (Step == nullptr)
		{
			OutErrors.Add(LOCTEXT("EmptyStep", "Presentation Steps에 빈 칸이 있다."));
			continue;
		}
		Step->CollectErrors(OutNames, OutErrors);
	}
}

void EffectDataValidation::CollectReferenceErrors(const UObject& Asset, const TMap<FName, FSkillParam>& Params, const TSet<FName>& CastConditions, TArray<FText>& OutErrors)
{
	EffectDataValidationPrivate::FReferenceCheck Check{ Asset, Params, CastConditions, OutErrors, {} };
	Check.CheckObject(Asset);
}

#undef LOCTEXT_NAMESPACE
#endif

#include "Skill/EffectDataValidation.h"

#if WITH_EDITOR
#include "Skill/AutoTrigger.h"
#include "Skill/CombatCondition.h"
#include "Skill/CombatEffect.h"
#include "Skill/CombatEffectSet.h"
#include "Skill/CombatHitArea.h"
#include "Skill/CombatValue.h"
#include "Skill/Effect_State.h"
#include "Skill/FinalSkill.h"
#include "Skill/PresentationStep.h"
#include "Skill/SkillActivation.h"
#include "Skill/SkillAimRule.h"
#include "Skill/Step_Branch.h"
#include "StatusEffect/StatusEffectDataAsset.h"
#include "UObject/UnrealType.h"

#define LOCTEXT_NAMESPACE "EffectDataValidation"

namespace EffectDataValidationPrivate
{
	struct FReferenceCheck
	{
		const TMap<FName, FSkillParam>& Params;
		const TSet<FName>& CastConditions;
		TArray<FText>& OutErrors;
		const bool bIsStateAsset;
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
			else if (Property.GetMetaData(TEXT("EffectUnit")) != TEXT("Any"))
			{
				const bool bPercentField = Property.GetMetaData(TEXT("EffectUnit")) == TEXT("Percent");
				if (bPercentField && Param->Unit != ESkillParamUnit::Percent)
				{
					OutErrors.Add(FText::Format(LOCTEXT("FlatParamInPercent", "{Owner}의 {Property}은(는) 퍼센트 칸인데 Flat 파라미터를 가리킨다: {Param}"), Args));
				}
				else if (bPercentField == false && Param->Unit == ESkillParamUnit::Percent)
				{
					OutErrors.Add(FText::Format(LOCTEXT("PercentParamInFlat", "{Owner}의 {Property}은(는) 숫자를 그대로 쓰는 칸인데 Percent 파라미터를 가리킨다: {Param}"), Args));
				}
			}
		}

		void CheckApplyState(const UEffect_ApplyState& Effect)
		{
			if (Effect.StateData == nullptr)
			{
				OutErrors.Add(LOCTEXT("NoStateData", "상태 걸기에 State Data가 비어 있다."));
				return;
			}
			for (const TPair<FName, FEffectNumber>& Pair : Effect.ParamOverrides)
			{
				const FSkillParam* StateParam = Effect.StateData->Params.Find(Pair.Key);
				if (StateParam == nullptr)
				{
					OutErrors.Add(FText::Format(LOCTEXT("UnknownStateParam", "상태 걸기가 상태 DA에 없는 파라미터를 바꾼다: {0}"), FText::FromName(Pair.Key)));
					continue;
				}
				if (Pair.Value.ParamName.IsNone())
				{
					continue;
				}
				const FSkillParam* Param = Params.Find(Pair.Value.ParamName);
				if (Param == nullptr || Param->Unit != StateParam->Unit)
				{
					OutErrors.Add(FText::Format(LOCTEXT("BadStateParamValue", "상태 걸기가 {0}에 넣는 파라미터가 없거나 단위가 다르다: {1}"),
						FText::FromName(Pair.Key), FText::FromName(Pair.Value.ParamName)));
				}
			}
		}

		// 실행할 때 빈 조건은 통과, 빈 값은 0이라 "항상 참"이 되기 쉽다. 자동 발동이면 매번 나간다
		void CheckEmptyParts(const UObject& Object)
		{
			bool bHasEmptyPart = false;
			if (const UCombatCondition_Compare* Compare = Cast<UCombatCondition_Compare>(&Object))
			{
				bHasEmptyPart = Compare->A == nullptr || Compare->B == nullptr;
			}
			else if (const UCombatCondition_All* All = Cast<UCombatCondition_All>(&Object))
			{
				bHasEmptyPart = All->Conditions.IsEmpty() || All->Conditions.Contains(nullptr);
			}
			else if (const UCombatCondition_Any* Any = Cast<UCombatCondition_Any>(&Object))
			{
				bHasEmptyPart = Any->Conditions.IsEmpty() || Any->Conditions.Contains(nullptr);
			}
			else if (const UCombatCondition_Not* Not = Cast<UCombatCondition_Not>(&Object))
			{
				bHasEmptyPart = Not->Condition == nullptr;
			}
			else if (const UCombatCondition_StackCrossed* Crossed = Cast<UCombatCondition_StackCrossed>(&Object))
			{
				bHasEmptyPart = Crossed->StateTag.IsValid() == false;
			}
			else if (const UCombatHitArea_ByCasterStack* ByStack = Cast<UCombatHitArea_ByCasterStack>(&Object))
			{
				bHasEmptyPart = ByStack->StateTag.IsValid() == false || ByStack->AreaWhenReached == nullptr || ByStack->AreaOtherwise == nullptr;
			}
			if (bHasEmptyPart)
			{
				OutErrors.Add(FText::Format(LOCTEXT("EmptyPart", "부품 \"{0}\"에 빈 칸이 있다."), Object.GetClass()->GetDisplayNameText()));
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

			CheckEmptyParts(Object);
			if (const UEffect_ApplyState* ApplyState = Cast<UEffect_ApplyState>(&Object))
			{
				CheckApplyState(*ApplyState);
			}
			const UEffect_RemoveState* RemoveState = Cast<UEffect_RemoveState>(&Object);
			const UCombatEffect* Effect = Cast<UCombatEffect>(&Object);
			const bool bReducesThisState = RemoveState != nullptr && RemoveState->bOnlyThisState;
			const bool bTargetsBearer = Effect != nullptr && Effect->TargetType == ECombatEffectTarget::StateBearer;
			if (bIsStateAsset == false && (bReducesThisState || bTargetsBearer || Object.IsA<UCombatValue_SourceStateStack>()))
			{
				OutErrors.Add(FText::Format(LOCTEXT("NotAState", "{0}: 자기 상태를 가리키는 부품은 상태이상 DA에서만 쓸 수 있다."), Object.GetClass()->GetDisplayNameText()));
			}
			else if (bReducesThisState && bTargetsBearer == false)
			{
				OutErrors.Add(LOCTEXT("ThisStateTarget", "상태 제거: Only This State를 켜면 Target Type을 State Bearer로 둔다."));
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
					// 맵에 든 숫자(상태 걸기의 덮어쓸 파라미터)는 단위가 상태 DA에 있어 위에서 따로 검사한다
					if (StructProperty->Struct == FEffectNumber::StaticStruct() && StructProperty->GetOwner<FMapProperty>() == nullptr)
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
					// 디테일 창에는 정상으로 보인다. 에셋 밖의 객체면 저장할 때 빈 칸이 되고,
					// 분기 안의 Step이 분기에 속하지 않으면 재생할 때 복제되지 않아 연출이 멈춘다 (DuplicateDataWriter.cpp GetDuplicatedObject)
					if (Part->IsIn(&Object) == false)
					{
						OutErrors.Add(FText::Format(LOCTEXT("PartOfOtherObject", "{0}의 {1}이(가) 다른 객체에 속한 부품을 가리킨다. 칸을 지우고 새로 만든다: {2}"),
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
		if (CastCondition.Condition == nullptr)
		{
			OutErrors.Add(FText::Format(LOCTEXT("EmptyCastConditionBody", "시전 시 조건에 검사할 내용이 비어 있다: {0}"), FText::FromName(CastCondition.Name)));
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

		TArray<const UPresentationStep*> StepsInside = { Step };
		if (const UStep_Branch* Branch = Cast<UStep_Branch>(Step))
		{
			Branch->CollectNestedSteps(StepsInside);
		}
		for (const UPresentationStep* StepInside : StepsInside)
		{
			bool bAlreadyUsed = false;
			if (StepInside->StepName.IsNone() == false)
			{
				OutNames.StepNames.Add(StepInside->StepName, &bAlreadyUsed);
			}
			if (bAlreadyUsed)
			{
				OutErrors.Add(FText::Format(LOCTEXT("DuplicateStepName", "StepName이 겹친다 (분기 안쪽 포함): {0}"), FText::FromName(StepInside->StepName)));
			}
		}
	}
}

void EffectDataValidation::CollectSkillErrors(const FFinalSkill& Skill, FEffectSetNames& OutNames, TArray<FText>& OutErrors)
{
	int32 ManualCount = 0;
	for (const USkillActivation* Activation : Skill.Activations)
	{
		if (Activation == nullptr)
		{
			OutErrors.Add(LOCTEXT("EmptyActivation", "Activations에 빈 칸이 있다."));
			continue;
		}

		// 발동 방식의 이름도 시전 시 조건처럼 읽으므로 한 묶음으로 겹침을 본다
		bool bAlreadyUsed = false;
		if (Activation->Label.IsNone() == false)
		{
			OutNames.CastConditions.Add(Activation->Label, &bAlreadyUsed);
		}
		if (Activation->Label.IsNone() || bAlreadyUsed)
		{
			OutErrors.Add(FText::Format(LOCTEXT("BadLabel", "발동 방식의 이름이 비었거나 겹친다: {0}"), FText::FromName(Activation->Label)));
		}

		// 비용은 자원마다 한 줄이라고 보고 한 줄씩 검사한다
		TSet<FGameplayTag> CostTags;
		for (const FSkillCost& Cost : Activation->Cost)
		{
			bool bAlreadyPaid = false;
			CostTags.Add(Cost.ResourceTag, &bAlreadyPaid);
			if (Cost.ResourceTag.IsValid() == false || bAlreadyPaid)
			{
				OutErrors.Add(FText::Format(LOCTEXT("BadCost", "발동 방식 {0}의 비용에 자원 태그가 비었거나 겹친다: {1}"),
					FText::FromName(Activation->Label), FText::FromName(Cost.ResourceTag.GetTagName())));
			}
		}

		if (const USkillActivation_Manual* Manual = Cast<USkillActivation_Manual>(Activation))
		{
			++ManualCount;
			if (Manual->AimRule == nullptr)
			{
				OutErrors.Add(LOCTEXT("EmptyAimRule", "수동 발동 방식에 찍기 규칙이 없다."));
			}
		}
		else if (const USkillActivation_Auto* Auto = Cast<USkillActivation_Auto>(Activation))
		{
			CollectTriggerErrors(Auto->Trigger, Skill.HitArea, FText::FromName(Auto->Label), OutErrors);
		}
	}
	if (Skill.Activations.IsEmpty())
	{
		OutErrors.Add(LOCTEXT("NoActivation", "발동 방식이 없어 쓸 수 없는 스킬이다."));
	}
	if (ManualCount > 1)
	{
		OutErrors.Add(LOCTEXT("ManyManuals", "수동 발동 방식은 하나까지만 둘 수 있다."));
	}
	if (Skill.HitArea == nullptr)
	{
		OutErrors.Add(LOCTEXT("EmptyHitArea", "맞는 범위가 비어 있다."));
	}

	CollectEffectSetErrors(Skill.EffectSet, OutNames, OutErrors);
}

void EffectDataValidation::CollectTriggerErrors(const FAutoTrigger& Trigger, const UCombatHitArea* HitArea, const FText& TriggerName, TArray<FText>& OutErrors)
{
	const bool bTurnIncident = Trigger.IncidentType == ECombatIncidentType::TurnStart || Trigger.IncidentType == ECombatIncidentType::TurnEnd;
	if (bTurnIncident && (Trigger.MyRole == ECombatIncidentRole::Instigator || Trigger.Center == EAutoTriggerCenter::Instigator))
	{
		OutErrors.Add(FText::Format(LOCTEXT("TurnInstigator", "자동 발동 {0}: 턴에는 일으킨 쪽이 없어 발동하지 않는다. Victim(턴의 주인)을 쓴다."), TriggerName));
	}

	// 서버에는 유닛이 바라보는 방향이 없다. 범위는 나에게서 기준 유닛 쪽으로만 돌릴 수 있다
	const bool bCenterIsMe = Trigger.Center == EAutoTriggerCenter::Self
		|| (Trigger.Center == EAutoTriggerCenter::Victim && Trigger.MyRole == ECombatIncidentRole::Victim)
		|| (Trigger.Center == EAutoTriggerCenter::Instigator && Trigger.MyRole == ECombatIncidentRole::Instigator);
	if (bCenterIsMe && HitArea != nullptr && HitArea->NeedsDirection())
	{
		OutErrors.Add(FText::Format(LOCTEXT("NoDirection", "자동 발동 {0}: 기준이 나라서 방향이 없는데 맞는 범위를 돌리게 되어 있다. 기준을 상대로 바꾸거나 Rotate To Caster Direction을 끈다."), TriggerName));
	}
}

void EffectDataValidation::CollectReferenceErrors(const UObject& Asset, const TMap<FName, FSkillParam>& Params, const TSet<FName>& CastConditions, TArray<FText>& OutErrors)
{
	EffectDataValidationPrivate::FReferenceCheck Check{ Params, CastConditions, OutErrors, Asset.IsA<UStatusEffectDataAsset>(), {} };
	Check.CheckObject(Asset);
}

void EffectDataValidation::CollectReferenceErrors(const FFinalSkill& Skill, const TSet<FName>& CastConditions, TArray<FText>& OutErrors)
{
	EffectDataValidationPrivate::FReferenceCheck Check{ Skill.Params, CastConditions, OutErrors, false, {} };
	auto CheckPart = [&Check](const UObject* Part)
	{
		if (Part != nullptr)
		{
			Check.CheckObject(*Part);
		}
	};
	for (const USkillActivation* Activation : Skill.Activations)
	{
		CheckPart(Activation);
	}
	CheckPart(Skill.HitArea);
	for (const FCombatCastCondition& CastCondition : Skill.EffectSet.CastConditions)
	{
		CheckPart(CastCondition.Condition);
	}
	for (const UCombatEffect* Effect : Skill.EffectSet.Effects)
	{
		CheckPart(Effect);
	}
	for (const UPresentationStep* Step : Skill.EffectSet.PresentationSteps)
	{
		CheckPart(Step);
	}
}

#undef LOCTEXT_NAMESPACE
#endif

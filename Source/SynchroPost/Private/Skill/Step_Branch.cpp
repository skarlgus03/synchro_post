#include "Skill/Step_Branch.h"
#include "Skill/EffectDataValidation.h"
#include "Skill/PresentationCondition.h"

#define LOCTEXT_NAMESPACE "Step_Branch"

const TArray<TObjectPtr<UPresentationStep>>& UStep_Branch::ChooseSteps(const FEffectEventPayload& Payload) const
{
	const FPresentationBranchCase* Chosen = Cases.FindByPredicate([&Payload](const FPresentationBranchCase& Case)
	{
		return Case.Condition != nullptr && Case.Condition->Check(Payload);
	});
	return Chosen != nullptr ? Chosen->Steps : ElseSteps;
}

void UStep_Branch::CollectNestedSteps(TArray<const UPresentationStep*>& OutSteps) const
{
	auto CollectFrom = [&OutSteps](const TArray<TObjectPtr<UPresentationStep>>& Steps)
	{
		for (const UPresentationStep* Step : Steps)
		{
			if (Step == nullptr)
			{
				continue;
			}
			OutSteps.Add(Step);
			if (const UStep_Branch* Branch = Cast<UStep_Branch>(Step))
			{
				Branch->CollectNestedSteps(OutSteps);
			}
		}
	};

	for (const FPresentationBranchCase& Case : Cases)
	{
		CollectFrom(Case.Steps);
	}
	CollectFrom(ElseSteps);
}

void UStep_Branch::CollectErrors(const FEffectSetNames& KnownNames, TArray<FText>& OutErrors) const
{
	auto CollectFromSteps = [&](const TArray<TObjectPtr<UPresentationStep>>& Steps)
	{
		for (const UPresentationStep* Step : Steps)
		{
			if (Step == nullptr)
			{
				OutErrors.Add(LOCTEXT("EmptyStep", "분기 Step의 갈래에 빈 칸이 있다."));
				continue;
			}
			Step->CollectErrors(KnownNames, OutErrors);
		}
	};

	for (const FPresentationBranchCase& Case : Cases)
	{
		if (Case.Condition == nullptr)
		{
			OutErrors.Add(LOCTEXT("EmptyCondition", "분기 Step에 조건이 빈 갈래가 있다."));
		}
		else
		{
			Case.Condition->CollectErrors(KnownNames, OutErrors);
		}
		CollectFromSteps(Case.Steps);
	}
	CollectFromSteps(ElseSteps);
}

#undef LOCTEXT_NAMESPACE

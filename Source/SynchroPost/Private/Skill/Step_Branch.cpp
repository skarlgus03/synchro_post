#include "Skill/Step_Branch.h"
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

void UStep_Branch::CollectErrors(const TSet<FName>& KnownEffectNames, TArray<FText>& OutErrors) const
{
	auto CollectFromSteps = [&](const TArray<TObjectPtr<UPresentationStep>>& Steps)
	{
		for (const UPresentationStep* Step : Steps)
		{
			if (Step != nullptr)
			{
				Step->CollectErrors(KnownEffectNames, OutErrors);
			}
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
			Case.Condition->CollectErrors(KnownEffectNames, OutErrors);
		}
		CollectFromSteps(Case.Steps);
	}
	CollectFromSteps(ElseSteps);
}

#undef LOCTEXT_NAMESPACE

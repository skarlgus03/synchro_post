#include "UI/RunEndWidget.h"

#include "Components/TextBlock.h"
#include "Framework/RunProgressComponent.h"

void URunEndWidget::RefreshAll()
{
	const URunProgressComponent* RunProgress = URunProgressComponent::Get(this);
	if (RunProgress == nullptr || TextBlock_Result == nullptr)
	{
		return;
	}
	TextBlock_Result->SetText(RunProgress->GetRunResult() == ECombatResult::Victory
		? NSLOCTEXT("RunEnd", "Cleared", "클리어")
		: NSLOCTEXT("RunEnd", "Defeated", "패배"));
}

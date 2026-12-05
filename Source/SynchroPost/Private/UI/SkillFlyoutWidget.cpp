#include "UI/SkillFlyoutWidget.h"
#include "Components/PanelWidget.h"
#include "Unit/Unit.h"
#include "Unit/SkillComponent.h"
#include "Framework/SPPlayerController.h"
#include "UI/SkillButtonWidget.h"

void USkillFlyoutWidget::SetUnit(AUnit* Unit)
{
	RefreshSkillButtons(Unit);
}

void USkillFlyoutWidget::RefreshSkillButtons(AUnit* Unit)
{
	if (SkillButtonContainer == nullptr || SkillButtonClass == nullptr)
	{
		return;
	}
	SkillButtonContainer->ClearChildren();

	if (Unit == nullptr || Unit->GetSkillComponent() == nullptr)
	{
		return;
	}

	USkillComponent* SkillComponent = Unit->GetSkillComponent();
	for (const FSkillEntry& Entry : SkillComponent->GetSkillEntries())
	{
		if (Entry.Skill == nullptr)
		{
			continue;
		}
		USkillButtonWidget* SkillButton = CreateWidget<USkillButtonWidget>(this, SkillButtonClass);
		if (SkillButton)
		{
			const FSkillData SkillData = SkillComponent->GetSkillData(Entry.SkillSlotTag);
			SkillButton->SetSkillInfo(Entry.SkillSlotTag, SkillData.SkillIcon);
			SkillButton->OnSkillSelectedEvent.AddDynamic(this, &USkillFlyoutWidget::HandleSkillSelected);

			SkillButtonContainer->AddChild(SkillButton);
		}
	}
}

void USkillFlyoutWidget::HandleSkillSelected(FGameplayTag SkillSlotTag)
{
	if (ASPPlayerController* PC = GetOwningPlayer<ASPPlayerController>())
	{
		PC->EnterSkillMode(SkillSlotTag);
	}
}

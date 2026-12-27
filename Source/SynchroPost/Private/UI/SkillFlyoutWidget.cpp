#include "UI/SkillFlyoutWidget.h"
#include "Components/PanelWidget.h"
#include "Unit/Unit.h"
#include "Skill/SkillDataAsset.h"
#include "Skill/SkillInstance.h"
#include "Unit/SkillComponent.h"
#include "Framework/SPPlayerController.h"
#include "UI/SkillButtonWidget.h"

void USkillFlyoutWidget::SetUnit(AUnit* Unit)
{
	UnbindSkillComponent();
	SkillComponent = IsValid(Unit) ? Unit->GetSkillComponent() : nullptr;
	BindSkillComponent();
	RefreshSkillButtons();
}

void USkillFlyoutWidget::NativeConstruct()
{
	Super::NativeConstruct();
	BindSkillComponent();
	RefreshSkillButtons();
}

void USkillFlyoutWidget::NativeDestruct()
{
	UnbindSkillComponent();
	Super::NativeDestruct();
}

void USkillFlyoutWidget::BindSkillComponent()
{
	if (USkillComponent* Component = SkillComponent.Get())
	{
		if (Component->OnSkillCooldownsChangedEvent.IsBoundToObject(this) == false)
		{
			Component->OnSkillEntriesChangedEvent.AddUObject(this, &USkillFlyoutWidget::RefreshSkillButtons);
			Component->OnSkillCooldownsChangedEvent.AddUObject(this, &USkillFlyoutWidget::RefreshSkillCooldowns);
		}
	}
}

void USkillFlyoutWidget::UnbindSkillComponent()
{
	if (USkillComponent* Component = SkillComponent.Get())
	{
		Component->OnSkillEntriesChangedEvent.RemoveAll(this);
		Component->OnSkillCooldownsChangedEvent.RemoveAll(this);
	}
}

void USkillFlyoutWidget::RefreshSkillButtons()
{
	if (Panel_SkillButtons == nullptr || SkillButtonClass == nullptr)
	{
		return;
	}
	Panel_SkillButtons->ClearChildren();

	const USkillComponent* Component = SkillComponent.Get();
	if (Component == nullptr)
	{
		return;
	}

	for (const FSkillEntry& Entry : Component->GetSkillEntries())
	{
		// 자동으로만 나가는 스킬은 누를 것이 없다
		if (Entry.Skill == nullptr || Entry.Skill->GetManualActivation() == nullptr)
		{
			continue;
		}
		USkillButtonWidget* SkillButton = CreateWidget<USkillButtonWidget>(this, SkillButtonClass);
		if (SkillButton)
		{
			const USkillDataAsset* SkillAsset = Entry.Skill->GetSkillAsset();
			SkillButton->SetSkillInfo(Entry.SkillSlotTag, SkillAsset != nullptr ? SkillAsset->SkillIcon : nullptr);
			SkillButton->OnSkillSelectedEvent.AddDynamic(this, &USkillFlyoutWidget::HandleSkillSelected);

			Panel_SkillButtons->AddChild(SkillButton);
		}
	}
	RefreshSkillCooldowns();
}

void USkillFlyoutWidget::RefreshSkillCooldowns()
{
	const USkillComponent* Component = SkillComponent.Get();
	if (Component == nullptr || Panel_SkillButtons == nullptr)
	{
		return;
	}

	for (int32 Index = 0; Index < Panel_SkillButtons->GetChildrenCount(); ++Index)
	{
		if (USkillButtonWidget* SkillButton = Cast<USkillButtonWidget>(Panel_SkillButtons->GetChildAt(Index)))
		{
			SkillButton->SetRemainingCooldownTurns(Component->GetRemainingCooldownTurns(SkillButton->GetSkillSlotTag()));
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

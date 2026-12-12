
#include "UI/SkillButtonWidget.h"
#include "Components/Button.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"

void USkillButtonWidget::SetSkillInfo(FGameplayTag InSkillSlotTag, UTexture2D* InSkillIcon)
{
	SkillSlotTag = InSkillSlotTag;
	if (Image_SkillIcon && InSkillIcon)
	{
		Image_SkillIcon->SetBrushFromTexture(InSkillIcon);
	}
}

void USkillButtonWidget::SetRemainingCooldownTurns(int32 RemainingTurns)
{
	const bool bIsOnCooldown = RemainingTurns > 0;
	if (Button_Skill != nullptr)
	{
		Button_Skill->SetIsEnabled(bIsOnCooldown == false);
	}
	if (TextBlock_Cooldown != nullptr)
	{
		TextBlock_Cooldown->SetText(bIsOnCooldown ? FText::AsNumber(RemainingTurns) : FText::GetEmpty());
		TextBlock_Cooldown->SetVisibility(bIsOnCooldown ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
}

void USkillButtonWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	if (Button_Skill)
	{
		Button_Skill->OnClicked.AddDynamic(this, &USkillButtonWidget::HandleClicked);
	}
}

void USkillButtonWidget::HandleClicked()
{
	OnSkillSelectedEvent.Broadcast(SkillSlotTag);
}

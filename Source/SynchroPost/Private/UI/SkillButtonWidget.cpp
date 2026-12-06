
#include "UI/SkillButtonWidget.h"
#include "Components/Button.h"
#include "Components/Image.h"

void USkillButtonWidget::SetSkillInfo(FGameplayTag InSkillSlotTag, UTexture2D* InSkillIcon)
{
	SkillSlotTag = InSkillSlotTag;
	if (Image_SkillIcon && InSkillIcon)
	{
		Image_SkillIcon->SetBrushFromTexture(InSkillIcon);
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

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "GameplayTagContainer.h"
#include "SkillButtonWidget.generated.h"

class UButton;
class UImage;
class UTextBlock;
class UTexture2D;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnSkillButtonClicked, FGameplayTag, SkillSlotTag);

UCLASS()
class SYNCHROPOST_API USkillButtonWidget : public UUserWidget
{
	GENERATED_BODY()

	// ========================================== EVENTS ==========================================
public:
	UPROPERTY(BlueprintAssignable)
	FOnSkillButtonClicked OnSkillSelectedEvent;

	// ========================================= FUNCTIONS ========================================
public:
	void SetSkillInfo(FGameplayTag InSkillSlotTag, UTexture2D* InSkillIcon);
	const FGameplayTag& GetSkillSlotTag() const { return SkillSlotTag; }
	void SetRemainingCooldownTurns(int32 RemainingTurns);

protected:
	virtual void NativeOnInitialized() override;

	UFUNCTION()
	void HandleClicked();

	// ======================================== PROPERTIES ========================================
protected:
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> Button_Skill;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UImage> Image_SkillIcon;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> TextBlock_Cooldown;

	FGameplayTag SkillSlotTag;
};

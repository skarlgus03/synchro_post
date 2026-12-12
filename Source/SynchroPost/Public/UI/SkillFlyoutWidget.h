#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "GameplayTagContainer.h"
#include "SkillFlyoutWidget.generated.h"

class UPanelWidget;
class USkillButtonWidget;
class USkillComponent;
class AUnit;

UCLASS()
class SYNCHROPOST_API USkillFlyoutWidget : public UUserWidget
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	/*이 유닛의 스킬로 버튼을 다시 그림.*/
	void SetUnit(AUnit* Unit);

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

private:
	void BindSkillComponent();
	void UnbindSkillComponent();
	void RefreshSkillButtons();
	void RefreshSkillCooldowns();

	UFUNCTION() 
	void HandleSkillSelected(FGameplayTag SkillSlotTag);

	// ======================================== PROPERTIES ========================================
protected:
	UPROPERTY(meta = (BindWidget)) 
	TObjectPtr<UPanelWidget> Panel_SkillButtons;

	UPROPERTY(EditDefaultsOnly, Category = "Combat UI") 
	TSubclassOf<USkillButtonWidget> SkillButtonClass;

private:
	TWeakObjectPtr<USkillComponent> SkillComponent;
};

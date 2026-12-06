#include "UI/CombatActionWidget.h"
#include "Components/Button.h"
#include "Components/NamedSlot.h"
#include "Framework/SPPlayerController.h"
#include "Unit/Unit.h"
#include "UI/SkillFlyoutWidget.h"

void UCombatActionWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	if(Button_UnitSkill)
	{
		Button_UnitSkill->OnClicked.AddDynamic(this, &UCombatActionWidget::HandleUnitSkillClicked);
	}
	if (Button_PartySkill)
	{
		Button_PartySkill->OnClicked.AddDynamic(this, &UCombatActionWidget::HandlePartySkillClicked);
	}
	if (Button_Item)
	{
		Button_Item->OnClicked.AddDynamic(this, &UCombatActionWidget::HandleItemClicked);
	}
	if (Button_Utility)
	{
		Button_Utility->OnClicked.AddDynamic(this, &UCombatActionWidget::HandleUtilityClicked);
	}
	if (Button_EndTurn)
	{
		Button_EndTurn->OnClicked.AddDynamic(this, &UCombatActionWidget::HandleEndTurnClicked);
	}

	ClearFlyout();
}

void UCombatActionWidget::HandleUnitSkillClicked()
{
	if (USkillFlyoutWidget* SkillFlyout = Cast<USkillFlyoutWidget>(ShowFlyout(SkillFlyoutClass)))
	{
		SkillFlyout->SetUnit(PanelUnit.Get());
	}
}

void UCombatActionWidget::HandlePartySkillClicked()
{
}

void UCombatActionWidget::HandleItemClicked()
{
}

void UCombatActionWidget::HandleUtilityClicked()
{
	ClearFlyout();
	if (ASPPlayerController* PC = Cast<ASPPlayerController>(GetOwningPlayer()))
	{
		PC->EnterMoveMode();
	}
}

void UCombatActionWidget::HandleEndTurnClicked()
{
	ClearFlyout();
	if(ASPPlayerController* PC = Cast<ASPPlayerController>(GetOwningPlayer()))
	{
		PC->Server_RequestEndTurn();
	}
}

UUserWidget* UCombatActionWidget::ShowFlyout(TSubclassOf<UUserWidget> FlyoutClass)
{
	if (NamedSlot_Flyout == nullptr || FlyoutClass == nullptr)
	{
		return nullptr;
	}

	UUserWidget* FlyoutWidget = FlyoutCache.FindRef(FlyoutClass);
	if (FlyoutWidget == nullptr)
	{
		FlyoutWidget = CreateWidget<UUserWidget>(GetWorld(), FlyoutClass);
		if (FlyoutWidget)
		{
			FlyoutCache.Add(FlyoutClass, FlyoutWidget);
		}
	}
	NamedSlot_Flyout->ClearChildren();
	NamedSlot_Flyout->AddChild(FlyoutWidget);
	return FlyoutWidget;
}

void UCombatActionWidget::ClearFlyout()
{
	if (NamedSlot_Flyout)
	{
		NamedSlot_Flyout->ClearChildren();
	}
}

void UCombatActionWidget::SetPanelState(AUnit* InUnit, ECommandBlockReason InReason)
{
	if (PanelUnit.Get() != InUnit)
	{
		ClearFlyout();
	}
	PanelUnit = InUnit;
	BlockReason = InReason;
	

	const bool bUsable = (InReason == ECommandBlockReason::None);
	SetVisibility(bUsable ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);

	if (bUsable == false)
	{
		ClearFlyout();
	}
}

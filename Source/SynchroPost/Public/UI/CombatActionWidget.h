
#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Types/SynchroPostTypes.h"
#include "CombatActionWidget.generated.h"

class UButton;
class UNamedSlot;
class AUnit;

UCLASS()
class SYNCHROPOST_API UCombatActionWidget : public UUserWidget
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	UUserWidget* ShowFlyout(TSubclassOf<UUserWidget> FlyoutClass);

	void ClearFlyout();

	/*컨트롤러가 밀어 넣는 패널 상태. 위젯은 이걸로 그리기만 함*/
	void SetPanelState(AUnit* InUnit, ECommandBlockReason InReason);

protected:
	virtual void NativeOnInitialized() override;

	UFUNCTION()	void HandleUnitSkillClicked();
	UFUNCTION()	void HandlePartySkillClicked();
	UFUNCTION()	void HandleItemClicked();
	UFUNCTION()	void HandleUtilityClicked();
	UFUNCTION()	void HandleEndTurnClicked();

	// ======================================== PROPERTIES ========================================
protected:
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UButton> Button_UnitSkill;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UButton> Button_PartySkill;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UButton> Button_Item;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UButton> Button_Utility;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UButton> Button_EndTurn;

	UPROPERTY(meta = (BindWidget)) TObjectPtr<UNamedSlot> NamedSlot_Flyout;

	// 카테고리별 플라이아웃 클래스
	UPROPERTY(EditDefaultsOnly, Category = "Combat UI") TSubclassOf<UUserWidget> SkillFlyoutClass;
	UPROPERTY(EditDefaultsOnly, Category = "Combat UI") TSubclassOf<UUserWidget> PartySkillFlyoutClass;
	UPROPERTY(EditDefaultsOnly, Category = "Combat UI") TSubclassOf<UUserWidget> ItemFlyoutClass;
	UPROPERTY(EditDefaultsOnly, Category = "Combat UI") TSubclassOf<UUserWidget> UtilityFlyoutClass;

	// 매번 새로 만들지 않도록 캐싱 (선택 사항, 필요하면)
	UPROPERTY() TMap<TSubclassOf<UUserWidget>, TObjectPtr<UUserWidget>> FlyoutCache;

	UPROPERTY(BlueprintReadOnly, Category = "Combat UI")
	TWeakObjectPtr<AUnit> PanelUnit;

	UPROPERTY(BlueprintReadOnly, Category = "Combat UI")
	ECommandBlockReason BlockReason = ECommandBlockReason::NoUnit;
};

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UnitSlotTabWidget.generated.h"

class UButton;
class UTextBlock;
class UPlayerMarkerWidget;
class ASPPlayerState;
class AUnit;

DECLARE_MULTICAST_DELEGATE_OneParam(FOnUnitSlotTabClicked, int32 /*UnitSlotIndex*/);

/**
 * 장비 창 위쪽의 슬롯 탭 하나 (WBP_UnitSlotTab의 부모). 유닛 이름과 담당자 색을 보이고, 누르면 그 슬롯을 연다.
 * 남의 슬롯도 열 수 있다 (보기만).
 */
UCLASS()
class SYNCHROPOST_API UUnitSlotTabWidget : public UUserWidget
{
	GENERATED_BODY()

	// ========================================== EVENTS ==========================================
public:
	FOnUnitSlotTabClicked OnUnitSlotTabClickedEvent;

	// ========================================= FUNCTIONS ========================================
public:
	void SetTab(int32 InUnitSlotIndex, AUnit* Unit, const ASPPlayerState* OwnerPlayerState, bool bIsMine, bool bIsSelected);

protected:
	virtual void NativeOnInitialized() override;

	// 유닛 그림, 내 슬롯·선택 강조. 셋 중 하나라도 바뀔 때만 불린다
	UFUNCTION(BlueprintImplementableEvent, Category = "Equipment")
	void BP_OnTabSet(AUnit* Unit, bool bIsMine, bool bIsSelected);

private:
	UFUNCTION()
	void HandleClicked();

	// ======================================== PROPERTIES ========================================
protected:
	UPROPERTY(BlueprintReadOnly, meta = (BindWidget))
	TObjectPtr<UButton> Button_Tab;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> TextBlock_UnitName;

	// 이 슬롯을 맡은 플레이어
	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UPlayerMarkerWidget> PlayerMarker_Owner;

private:
	int32 UnitSlotIndex = INDEX_NONE;

	TWeakObjectPtr<AUnit> ShownUnit;
	bool bShownIsMine = false;
	bool bShownIsSelected = false;
	bool bHasShown = false;
};

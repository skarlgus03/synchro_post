#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "RewardSlotButtonWidget.generated.h"

class UButton;
class UTextBlock;
class UPlayerMarkerWidget;
class ASPPlayerState;
class AUnit;

DECLARE_MULTICAST_DELEGATE_OneParam(FOnRewardSlotClicked, int32 /*UnitSlotIndex*/);

/**
 * 결과 창의 슬롯 칸 하나. 누르면 지금 공개 중인 보상을 이 슬롯으로 받겠다고 요청한다 (결정 0030).
 * 내가 맡은 슬롯만 눌린다.
 */
UCLASS()
class SYNCHROPOST_API URewardSlotButtonWidget : public UUserWidget
{
	GENERATED_BODY()

	// ========================================== EVENTS ==========================================
public:
	// 버튼을 누른 순간 (뗄 때 클릭이 실행되므로, 누를 때 본 보상을 기억하는 데 쓴다)
	FOnRewardSlotClicked OnRewardSlotPressedEvent;

	FOnRewardSlotClicked OnRewardSlotClickedEvent;

	// ========================================= FUNCTIONS ========================================
public:
	// bIsMine: 내가 맡은 슬롯 / bIsClaimable: 지금 누를 수 있다 (내 슬롯 + 공개 중 + 요청 대기 아님)
	void SetSlot(int32 InUnitSlotIndex, AUnit* Unit, const ASPPlayerState* OwnerPlayerState, bool bIsMine, bool bIsClaimable);

	int32 GetUnitSlotIndex() const { return UnitSlotIndex; }

protected:
	virtual void NativeOnInitialized() override;

	// 유닛 그림·이름, 내 슬롯 강조 등. 유닛이나 내 슬롯 여부가 바뀔 때만 불린다
	UFUNCTION(BlueprintImplementableEvent, Category = "Reward")
	void BP_OnSlotSet(AUnit* Unit, bool bIsMine);

private:
	UFUNCTION()
	void HandlePressed();

	UFUNCTION()
	void HandleClicked();

	// ======================================== PROPERTIES ========================================
protected:
	UPROPERTY(BlueprintReadOnly, meta = (BindWidget))
	TObjectPtr<UButton> Button_Claim;

	// 이 슬롯을 맡은 플레이어
	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UPlayerMarkerWidget> PlayerMarker_Owner;

	// "슬롯 1"
	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> TextBlock_SlotNumber;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> TextBlock_UnitName;

private:
	int32 UnitSlotIndex = INDEX_NONE;

	TWeakObjectPtr<AUnit> ShownUnit;
	bool bShownIsMine = false;
	bool bHasShown = false;
};

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Types/SPGameFlowStructure.h"
#include "ResultWidget.generated.h"

class UPanelWidget;
class UTextBlock;
class UItemDataAsset;
class UUnitSlot;
class URewardSlotButtonWidget;

/**
 * 전투 결과·보상 창 (결정 0030). 보상을 하나씩 보여 주고, 아래 슬롯 칸을 먼저 누른 사람이 자기 슬롯으로 받는다.
 * 보상을 다 나눠 주면 HUD가 노드 선택 창으로 바꾼다.
 */
UCLASS()
class SYNCHROPOST_API UResultWidget : public UUserWidget
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	// 상태에서 처음부터 다시 계산해서 아이템과 슬롯 칸을 맞춘다. HUD가 창을 열 때도 부른다
	void RefreshAll();

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	// 아이콘·등급 색 등. 공개 아이템이 바뀔 때만 불린다 (다 나눠 줬으면 nullptr)
	UFUNCTION(BlueprintImplementableEvent, Category = "Reward")
	void BP_OnRewardItemSet(UItemDataAsset* Item);

private:
	UFUNCTION()
	void HandlePlayerProgressChanged();

	UFUNCTION()
	void HandleSlotOwnerChanged(UUnitSlot* ChangedSlot);

	void HandleRewardSlotPressed(int32 UnitSlotIndex);

	void HandleRewardSlotClicked(int32 UnitSlotIndex);

	void HandleRewardClaimRejected(ERewardClaimRejectReason Reason, int32 StageSerial, int32 RevealIndex);

	void RefreshRewardSlots(const FRewardReveal& Reveal, bool bIsRevealing);

	// ======================================== PROPERTIES ========================================
protected:
	// 슬롯 칸들을 담는 상자
	UPROPERTY(BlueprintReadOnly, meta = (BindWidget))
	TObjectPtr<UPanelWidget> Panel_RewardSlots;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> TextBlock_ItemName;

	// "1 / 3"
	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> TextBlock_RevealCount;

	// 직전에 누가 받았나
	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> TextBlock_LastClaim;

	// 내 요청이 거부된 이유. 다음 아이템이 공개되면 지운다
	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> TextBlock_RejectMessage;

	UPROPERTY(EditDefaultsOnly, Category = "Reward")
	TSubclassOf<URewardSlotButtonWidget> RewardSlotButtonClass;

private:
	// 이 스테이지·순번에 요청을 보내고 답을 기다리는 중. 그동안 칸을 잠가 연타를 막는다
	int32 PendingClaimStageSerial = INDEX_NONE;
	int32 PendingClaimRevealIndex = INDEX_NONE;

	// 버튼을 누른 순간 보고 있던 보상. 뗄 때(클릭) 바뀌었으면 요청하지 않는다
	int32 PressedStageSerial = INDEX_NONE;
	int32 PressedRevealIndex = INDEX_NONE;
	int32 PressedSlotIndex = INDEX_NONE;

	// 마지막으로 그린 공개 상태 (바뀔 때만 BP 이벤트·거부 메시지 정리)
	int32 ShownStageSerial = INDEX_NONE;
	int32 ShownRevealIndex = INDEX_NONE;

	FDelegateHandle RewardClaimRejectedHandle;
};

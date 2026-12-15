#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "GameplayTagContainer.h"
#include "Types/SPGameFlowStructure.h"
#include "Types/SPItemStructure.h"
#include "EquipmentWindowWidget.generated.h"

class UButton;
class UPanelWidget;
class UTextBlock;
class UItemBase;
class UUnitSlot;
class UItemCellWidget;
class UUnitSlotTabWidget;

// 창 아래 스탯 목록의 한 줄
USTRUCT(BlueprintType)
struct FEquipmentStatRow
{
	GENERATED_BODY()

	// 전투 스탯·기믹 스탯(Stat.Gimmick)·내성(Trait) 어느 것이든. 종류는 태그로 정한다 (UStatComponent::GetModifierTarget)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Equipment")
	FGameplayTag StatTag;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Equipment")
	FText Label;
};

/**
 * 인벤토리·장비 창 (WBP_EquipmentWindow의 부모). 3-3.
 * 위: 유닛이 있는 슬롯마다 탭. 모든 슬롯을 볼 수 있고, 내가 맡은 슬롯만 바꿀 수 있다 (준비 단계에서만).
 * 가운데: 장비 칸 (UUnitSlotComponent::EquipmentSlotRules). 오른쪽: 인벤토리. 아래: 유닛 스탯.
 * 조작: 인벤토리 아이템을 누르면 선택 → 맞는 부위 칸이 강조 → 그 칸을 누르면 장착(차 있으면 교체).
 *       선택 없이 장비 칸을 누르면 해제.
 * 화면 문구는 전부 아래 FText 프로퍼티에 있다 (문자열 테이블로 옮길 때 에디터에서 값만 바꾼다).
 */
UCLASS()
class SYNCHROPOST_API UEquipmentWindowWidget : public UUserWidget
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	UEquipmentWindowWidget(const FObjectInitializer& ObjectInitializer);

	// 상태에서 처음부터 다시 그린다. HUD가 창을 열 때도 부른다. 여러 번 불러도 안전
	void RefreshAll();

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

private:
	UFUNCTION()
	void HandlePlayerProgressChanged();

	UFUNCTION()
	void HandleRunPhaseChanged(ERunPhase NewPhase);

	UFUNCTION()
	void HandleSlotOwnerChanged(UUnitSlot* ChangedSlot);

	UFUNCTION()
	void HandleCloseClicked();

	void HandleSlotItemsChanged(UUnitSlot* ChangedSlot);
	void HandleEquipItemRejected(EEquipItemResult Reason, int32 UnitSlotIndex);
	void HandleSlotTabClicked(int32 UnitSlotIndex);
	void HandleItemCellClicked(UItemCellWidget* Cell);

	// 보이는 슬롯이 없어졌거나 처음이면 고른다: 내 슬롯 우선, 없으면 첫 슬롯
	void ChooseShownSlot(const TArray<int32>& ShownSlotIndices);

	void RefreshSlotTabs(const TArray<int32>& ShownSlotIndices);
	void RefreshEquipmentCells(const UUnitSlot* UnitSlot, bool bCanChange);
	void RefreshInventoryCells(const UUnitSlot* UnitSlot, bool bCanChange);
	void RefreshStats(const UUnitSlot* UnitSlot);

	// 칸 위젯을 Count개로 맞춘다 (모자라면 만들고 남으면 지운다)
	void ResizeCells(UPanelWidget* Panel, int32 Count);

	void SetMessage(const FText& Message);
	FText GetEquipmentLabel(const FGameplayTag& EquipmentTag) const;
	FText GetRejectMessage(EEquipItemResult Reason) const;

	// ======================================== PROPERTIES ========================================
protected:
	// 슬롯 탭들을 담는 상자
	UPROPERTY(BlueprintReadOnly, meta = (BindWidget))
	TObjectPtr<UPanelWidget> Panel_SlotTabs;

	// 장비 칸들을 담는 상자 (칸 구성 순서대로 채운다)
	UPROPERTY(BlueprintReadOnly, meta = (BindWidget))
	TObjectPtr<UPanelWidget> Panel_EquipmentCells;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidget))
	TObjectPtr<UPanelWidget> Panel_Inventory;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> TextBlock_UnitName;

	// 스탯 목록 (여러 줄)
	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> TextBlock_Stats;

	// 안내·거부 이유
	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> TextBlock_Message;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UButton> Button_Close;

	UPROPERTY(EditDefaultsOnly, Category = "Equipment")
	TSubclassOf<UUnitSlotTabWidget> SlotTabClass;

	UPROPERTY(EditDefaultsOnly, Category = "Equipment")
	TSubclassOf<UItemCellWidget> ItemCellClass;

	// 스탯 목록에 보일 줄. 위에서부터 이 순서로
	UPROPERTY(EditDefaultsOnly, Category = "Equipment|Text")
	TArray<FEquipmentStatRow> StatRows;

	// 빈 장비 칸에 보일 부위 이름
	UPROPERTY(EditDefaultsOnly, Category = "Equipment|Text", meta = (Categories = "Item.Equipment"))
	TMap<FGameplayTag, FText> EquipmentLabels;

	// 서버가 거부한 이유
	UPROPERTY(EditDefaultsOnly, Category = "Equipment|Text")
	TMap<EEquipItemResult, FText> RejectMessages;

	// 거부 이유가 RejectMessages에 없을 때
	UPROPERTY(EditDefaultsOnly, Category = "Equipment|Text")
	FText DefaultRejectMessage;

	// {Label} {Value}
	UPROPERTY(EditDefaultsOnly, Category = "Equipment|Text")
	FText StatLineFormat;

	// 내성. {Label} {Value}
	UPROPERTY(EditDefaultsOnly, Category = "Equipment|Text")
	FText ResistanceLineFormat;

	// 최대 체력 줄. {Label} {Current} {Max}
	UPROPERTY(EditDefaultsOnly, Category = "Equipment|Text")
	FText HealthLineFormat;

	// 인벤토리 아이템을 고른 뒤
	UPROPERTY(EditDefaultsOnly, Category = "Equipment|Text")
	FText SelectSlotHint;

	// 남의 슬롯을 보고 있을 때
	UPROPERTY(EditDefaultsOnly, Category = "Equipment|Text")
	FText NotMySlotHint;

	// 준비 단계가 아닐 때 (전투 중 등)
	UPROPERTY(EditDefaultsOnly, Category = "Equipment|Text")
	FText WrongPhaseHint;

private:
	// 지금 보고 있는 슬롯
	int32 ShownSlotIndex = INDEX_NONE;

	// 장착할 칸을 고르는 중인 인벤토리 아이템
	TWeakObjectPtr<UItemBase> SelectedItem;

	// 이 슬롯에 요청을 보내고 답(슬롯 변경 또는 거부)을 기다리는 중. 그동안 칸을 잠가 연타를 막는다
	int32 PendingSlotIndex = INDEX_NONE;

	// 마지막 거부 이유 등. 다시 그릴 때 안내 문구보다 앞선다. 슬롯을 바꾸거나 다음 요청 때 지운다
	FText LastRejectMessage;

	FDelegateHandle SlotItemsChangedHandle;
	FDelegateHandle EquipItemRejectedHandle;
};

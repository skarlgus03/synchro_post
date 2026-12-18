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
class UItemDataAsset;
class UUnitSlot;
class UItemCellWidget;
class UUnitSlotTabWidget;
class UItemActionMenuWidget;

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

// 창이 보내고 답을 기다리는 요청의 종류
enum class EItemRequestType : uint8
{
	None,
	Equip,
	Unequip,
	Transfer,
};

// 답을 기다리는 요청. 그 슬롯에서 이 요청의 결과가 보이거나 거부가 와야 다음 요청을 받는다.
// 슬롯 변경 알림만으로 풀면 다른 플레이어가 넘긴 아이템 알림에도 풀린다 (3-4 리뷰)
struct FPendingItemRequest
{
	EItemRequestType RequestType = EItemRequestType::None;
	int32 UnitSlotIndex = INDEX_NONE;
	TWeakObjectPtr<UItemBase> Item;
};

/**
 * 인벤토리·장비 창 (WBP_EquipmentWindow의 부모). 3-3.
 * 위: 유닛이 있는 슬롯마다 탭. 모든 슬롯을 볼 수 있고, 내가 맡은 슬롯만 바꿀 수 있다 (준비 단계에서만).
 * 가운데: 장비 칸 (UUnitSlotComponent::EquipmentSlotRules). 오른쪽: 인벤토리. 아래: 유닛 스탯.
 * 조작 (3-4): 아이템 칸 좌클릭 = 정보 카드 + 메뉴(장착 또는 해제 / 넘기기). 우클릭 = 바로 장착(첫 빈칸, 없으면 0번 칸 교체)·해제.
 *       메뉴의 장착은 빈칸에 끼고, 칸이 하나뿐이면 바꾼다. 칸이 여럿이고 다 찼으면 맞는 부위 칸이 강조되고 그 칸을 눌러 바꾼다.
 *       남의 슬롯·준비 단계 밖에서도 정보는 볼 수 있고, 버튼만 잠긴다.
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

	// 창의 빈 곳을 누르면 메뉴를 닫는다 (메뉴·버튼이 처리하지 않은 클릭만 여기까지 올라온다)
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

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
	void HandleItemCellRightClicked(UItemCellWidget* Cell);
	void HandleItemMenuEquipClicked();
	void HandleItemMenuUnequipClicked();
	void HandleItemMenuGiveTargetChosen(int32 ToUnitSlotIndex);
	void HandleItemMenuCloseClicked();
	void HandleItemMenuLayoutChanged();

	// 요청을 보내고 답이 올 때까지 이 슬롯을 잠근다. 이미 기다리는 중이면 보내지 않는다
	void RequestEquip(UItemBase* Item, int32 EquipSlotIndex);
	void RequestUnequip(UItemBase* Item);
	void RequestTransfer(UItemBase* Item, int32 ToUnitSlotIndex);

	// 지금 이 기기 화면에서 기다리던 요청의 결과가 보이나 (장착 = 장비 칸에, 해제 = 인벤토리에, 넘기기 = 보낸 슬롯에서 빠짐)
	bool IsPendingRequestAnswered() const;
	bool IsWaitingForRequest() const { return PendingRequest.RequestType != EItemRequestType::None; }

	// 장착할 칸: 첫 빈칸, 없으면 0번 (교체). 칸이 여럿인데 다 찼으면 bOutNeedsChoice = true (플레이어가 고른다)
	int32 FindEquipSlotIndexToEquip(const UUnitSlot* UnitSlot, const UItemDataAsset* ItemData, bool& bOutNeedsChoice) const;

	// 보고 있는 슬롯을 지금 바꿀 수 있나 (서버 검사와 같은 규칙 + 답 기다리는 중 아님)
	EEquipItemResult GetShownSlotChangeCheck() const;
	bool CanChangeShownSlot() const;

	void OpenItemMenu(UItemBase* Item);
	void CloseItemMenu();
	void RefreshItemMenu(const UUnitSlot* UnitSlot, bool bCanChange);
	void PlaceItemMenuAtCursor();

	// 메뉴 크기를 다시 재고, 지금 위치를 기준으로 캔버스 안에 들어오게 옮긴다. 메뉴가 Canvas Panel 안에 없으면 아무것도 안 한다
	void KeepItemMenuInsideCanvas();

	// 보이는 슬롯이 없어졌거나 처음이면 고른다: 내 슬롯 우선, 없으면 첫 슬롯
	void ChooseShownSlot(const TArray<int32>& ShownSlotIndices);

	void RefreshSlotTabs(const TArray<int32>& ShownSlotIndices);
	void RefreshEquipmentCells(const UUnitSlot* UnitSlot, bool bCanChange);
	void RefreshInventoryCells(const UUnitSlot* UnitSlot);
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

	// 아이템 칸을 좌클릭하면 뜨는 정보 카드 + 메뉴 (3-4). 없으면 좌클릭은 아무것도 하지 않는다 (우클릭은 된다).
	// Canvas Panel 안에 두면 마우스 위치에 뜬다 (bPlaceItemMenuAtCursor). 다른 상자에 두면 놓은 자리에 뜬다
	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UItemActionMenuWidget> ItemActionMenu_Item;

	// 메뉴를 마우스 위치에 띄운다. 끄면 WBP에 놓은 자리에 뜬다
	UPROPERTY(EditDefaultsOnly, Category = "Equipment")
	bool bPlaceItemMenuAtCursor = true;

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

	// 장착할 칸을 고르는 중인 인벤토리 아이템 (메뉴의 장착에서, 칸이 여럿이고 다 찼을 때만)
	TWeakObjectPtr<UItemBase> SelectedItem;

	// 메뉴가 보여 주는 아이템. 없으면 메뉴가 닫혀 있다
	TWeakObjectPtr<UItemBase> MenuItem;

	// 요청을 보내고 답(그 요청의 결과가 보이거나 거부)을 기다리는 중. 그동안 버튼을 잠가 연타와 늦은 화면 위의 요청을 막는다
	FPendingItemRequest PendingRequest;

	// 마지막 거부 이유 등. 다시 그릴 때 안내 문구보다 앞선다. 슬롯을 바꾸거나 다음 요청 때 지운다
	FText LastRejectMessage;

	FDelegateHandle SlotItemsChangedHandle;
	FDelegateHandle EquipItemRejectedHandle;
};

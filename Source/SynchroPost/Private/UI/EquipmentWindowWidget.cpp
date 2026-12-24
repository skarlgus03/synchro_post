#include "UI/EquipmentWindowWidget.h"

#include "Components/Button.h"
#include "Components/CanvasPanelSlot.h"
#include "Framework/Application/SlateApplication.h"
#include "Components/PanelWidget.h"
#include "Components/TextBlock.h"
#include "Framework/RunProgressComponent.h"
#include "Framework/SPPlayerController.h"
#include "Framework/SPPlayerState.h"
#include "Item/ItemBase.h"
#include "Item/ItemDataAsset.h"
#include "Slot/UnitSlot.h"
#include "Slot/UnitSlotComponent.h"
#include "Types/SPGameplayTags.h"
#include "UI/ItemCellWidget.h"
#include "UI/ItemActionMenuWidget.h"
#include "UI/SPHUD.h"
#include "UI/UnitSlotTabWidget.h"
#include "Unit/StatComponent.h"
#include "Unit/Unit.h"
#include "Unit/UnitDataAsset.h"
#include "SynchroPost.h"

UEquipmentWindowWidget::UEquipmentWindowWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	// 기본 문구. WBP의 Class Defaults에서 바꾸거나 문자열 테이블 항목으로 연결한다
	StatLineFormat = NSLOCTEXT("Equipment", "StatLine", "{Label}  {Value}");
	ResistanceLineFormat = NSLOCTEXT("Equipment", "ResistanceLine", "{Label}  {Value}%");
	HealthLineFormat = NSLOCTEXT("Equipment", "HealthLine", "{Label}  {Current} / {Max}");
	SelectSlotHint = NSLOCTEXT("Equipment", "SelectSlotHint", "끼울 칸을 고르세요");
	NotMySlotHint = NSLOCTEXT("Equipment", "NotMySlotHint", "다른 플레이어의 슬롯이에요 (보기만)");
	WrongPhaseHint = NSLOCTEXT("Equipment", "WrongPhaseHint", "장비는 준비 단계에서만 바꿀 수 있어요");
	DefaultRejectMessage = NSLOCTEXT("Equipment", "RejectDefault", "장비를 바꾸지 못했어요");

	RejectMessages.Add(EEquipItemResult::UniqueTagConflict, NSLOCTEXT("Equipment", "RejectUnique", "같은 종류의 장비를 이미 끼고 있어요"));
	RejectMessages.Add(EEquipItemResult::NoSlotForTag, NSLOCTEXT("Equipment", "RejectNoSlot", "낄 수 있는 칸이 없는 아이템이에요"));
	RejectMessages.Add(EEquipItemResult::NotInInventory, NSLOCTEXT("Equipment", "RejectNotInInventory", "이 슬롯의 아이템이 아니에요"));
	RejectMessages.Add(EEquipItemResult::NoEmptySlot, NSLOCTEXT("Equipment", "RejectNoEmptySlot", "빈칸이 없어요"));
	RejectMessages.Add(EEquipItemResult::NotSlotOwner, NotMySlotHint);
	RejectMessages.Add(EEquipItemResult::WrongPhase, WrongPhaseHint);
	RejectMessages.Add(EEquipItemResult::InvalidTargetSlot, NSLOCTEXT("Equipment", "RejectInvalidTarget", "그 슬롯에는 넘길 수 없어요"));

	EquipmentLabels.Add(SPTags::Item::Equipment::Weapon, NSLOCTEXT("Equipment", "LabelWeapon", "무기"));
	EquipmentLabels.Add(SPTags::Item::Equipment::Armor::Head, NSLOCTEXT("Equipment", "LabelHead", "머리"));
	EquipmentLabels.Add(SPTags::Item::Equipment::Armor::Chest, NSLOCTEXT("Equipment", "LabelChest", "몸"));
	EquipmentLabels.Add(SPTags::Item::Equipment::Armor::Hands, NSLOCTEXT("Equipment", "LabelHands", "손"));
	EquipmentLabels.Add(SPTags::Item::Equipment::Armor::Feet, NSLOCTEXT("Equipment", "LabelFeet", "발"));
	EquipmentLabels.Add(SPTags::Item::Equipment::Accessory, NSLOCTEXT("Equipment", "LabelAccessory", "장신구"));
	EquipmentLabels.Add(SPTags::Item::Equipment::Artifact, NSLOCTEXT("Equipment", "LabelArtifact", "아티팩트"));

	auto AddStatRow = [this](const FGameplayTag& StatTag, const FText& Label)
	{
		FEquipmentStatRow& Row = StatRows.AddDefaulted_GetRef();
		Row.StatTag = StatTag;
		Row.Label = Label;
	};
	AddStatRow(SPTags::Stat::Combat::Primary::MaxHealth, NSLOCTEXT("Equipment", "StatHealth", "체력"));
	AddStatRow(SPTags::Stat::Combat::Primary::AtkPhysical, NSLOCTEXT("Equipment", "StatAtkPhysical", "물리 공격"));
	AddStatRow(SPTags::Stat::Combat::Primary::AtkMagic, NSLOCTEXT("Equipment", "StatAtkMagic", "마법 공격"));
	AddStatRow(SPTags::Stat::Combat::Primary::DefPhysical, NSLOCTEXT("Equipment", "StatDefPhysical", "물리 방어"));
	AddStatRow(SPTags::Stat::Combat::Primary::DefMagic, NSLOCTEXT("Equipment", "StatDefMagic", "마법 방어"));
	AddStatRow(SPTags::Stat::Combat::Primary::Speed, NSLOCTEXT("Equipment", "StatSpeed", "속도"));
}

void UEquipmentWindowWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	if (Button_Close)
	{
		Button_Close->OnClicked.AddDynamic(this, &UEquipmentWindowWidget::HandleCloseClicked);
	}
	if (ItemActionMenu_Item)
	{
		ItemActionMenu_Item->OnEquipClickedEvent.AddUObject(this, &UEquipmentWindowWidget::HandleItemMenuEquipClicked);
		ItemActionMenu_Item->OnUnequipClickedEvent.AddUObject(this, &UEquipmentWindowWidget::HandleItemMenuUnequipClicked);
		ItemActionMenu_Item->OnGiveTargetChosenEvent.AddUObject(this, &UEquipmentWindowWidget::HandleItemMenuGiveTargetChosen);
		ItemActionMenu_Item->OnCloseClickedEvent.AddUObject(this, &UEquipmentWindowWidget::HandleItemMenuCloseClicked);
		ItemActionMenu_Item->OnLayoutChangedEvent.AddUObject(this, &UEquipmentWindowWidget::HandleItemMenuLayoutChanged);
		ItemActionMenu_Item->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void UEquipmentWindowWidget::NativeConstruct()
{
	Super::NativeConstruct();

	// 단계가 바뀌면 바꿀 수 있는지가 바뀐다
	if (URunProgressComponent* RunProgress = URunProgressComponent::Get(this))
	{
		RunProgress->OnRunPhaseChangedEvent.AddUniqueDynamic(this, &UEquipmentWindowWidget::HandleRunPhaseChanged);
		RunProgress->OnPlayerProgressChangedEvent.AddUniqueDynamic(this, &UEquipmentWindowWidget::HandlePlayerProgressChanged);
	}
	if (UUnitSlotComponent* SlotComponent = UUnitSlotComponent::Get(this))
	{
		SlotComponent->OnSlotOwnerChangedEvent.AddUniqueDynamic(this, &UEquipmentWindowWidget::HandleSlotOwnerChanged);
		SlotComponent->OnSlotItemsChangedEvent.Remove(SlotItemsChangedHandle);
		SlotItemsChangedHandle = SlotComponent->OnSlotItemsChangedEvent.AddUObject(this, &UEquipmentWindowWidget::HandleSlotItemsChanged);
	}
	if (ASPPlayerController* PC = Cast<ASPPlayerController>(GetOwningPlayer()))
	{
		PC->OnEquipItemRejectedEvent.Remove(EquipItemRejectedHandle);
		EquipItemRejectedHandle = PC->OnEquipItemRejectedEvent.AddUObject(this, &UEquipmentWindowWidget::HandleEquipItemRejected);
	}
	RefreshAll();
}

void UEquipmentWindowWidget::NativeDestruct()
{
	if (URunProgressComponent* RunProgress = URunProgressComponent::Get(this))
	{
		RunProgress->OnRunPhaseChangedEvent.RemoveDynamic(this, &UEquipmentWindowWidget::HandleRunPhaseChanged);
		RunProgress->OnPlayerProgressChangedEvent.RemoveDynamic(this, &UEquipmentWindowWidget::HandlePlayerProgressChanged);
	}
	if (UUnitSlotComponent* SlotComponent = UUnitSlotComponent::Get(this))
	{
		SlotComponent->OnSlotOwnerChangedEvent.RemoveDynamic(this, &UEquipmentWindowWidget::HandleSlotOwnerChanged);
		SlotComponent->OnSlotItemsChangedEvent.Remove(SlotItemsChangedHandle);
	}
	if (ASPPlayerController* PC = Cast<ASPPlayerController>(GetOwningPlayer()))
	{
		PC->OnEquipItemRejectedEvent.Remove(EquipItemRejectedHandle);
	}
	SlotItemsChangedHandle.Reset();
	EquipItemRejectedHandle.Reset();
	Super::NativeDestruct();
}

FReply UEquipmentWindowWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	const FReply Reply = Super::NativeOnMouseButtonDown(InGeometry, InMouseEvent);
	if (MenuItem.IsValid() || SelectedItem.IsValid())
	{
		CloseItemMenu();
		SelectedItem.Reset();
		RefreshAll();
		return FReply::Handled();
	}
	return Reply;
}

void UEquipmentWindowWidget::HandlePlayerProgressChanged()
{
	RefreshAll();
}

void UEquipmentWindowWidget::HandleRunPhaseChanged(ERunPhase NewPhase)
{
	RefreshAll();
}

void UEquipmentWindowWidget::HandleSlotOwnerChanged(UUnitSlot* ChangedSlot)
{
	RefreshAll();
}

void UEquipmentWindowWidget::HandleSlotItemsChanged(UUnitSlot* ChangedSlot)
{
	// 요청한 슬롯이 바뀌었다고 답이 온 것은 아니다: 다른 플레이어가 넘긴 아이템도 같은 알림을 낸다.
	// 요청의 결과가 보일 때만 푼다
	if (IsWaitingForRequest() && IsPendingRequestAnswered())
	{
		PendingRequest = FPendingItemRequest();
	}
	RefreshAll();
}

void UEquipmentWindowWidget::HandleEquipItemRejected(EEquipItemResult Reason, int32 UnitSlotIndex)
{
	// 요청은 한 번에 하나라 이 슬롯의 거부는 기다리던 요청의 답이다
	if (UnitSlotIndex == PendingRequest.UnitSlotIndex)
	{
		PendingRequest = FPendingItemRequest();
	}
	LastRejectMessage = GetRejectMessage(Reason);
	RefreshAll();
}

void UEquipmentWindowWidget::HandleCloseClicked()
{
	CloseItemMenu();
	SelectedItem.Reset();
	if (ASPHUD* HUD = GetOwningPlayer() ? GetOwningPlayer()->GetHUD<ASPHUD>() : nullptr)
	{
		HUD->SetEquipmentWindowOpen(false);
	}
}

void UEquipmentWindowWidget::HandleSlotTabClicked(int32 UnitSlotIndex)
{
	if (ShownSlotIndex == UnitSlotIndex)
	{
		return;
	}
	ShownSlotIndex = UnitSlotIndex;
	SelectedItem.Reset();
	CloseItemMenu();
	LastRejectMessage = FText::GetEmpty();
	RefreshAll();
}

void UEquipmentWindowWidget::HandleItemCellClicked(UItemCellWidget* Cell)
{
	if (Cell == nullptr || ShownSlotIndex == INDEX_NONE)
	{
		return;
	}
	LastRejectMessage = FText::GetEmpty();

	// 바꿀 칸을 고르는 중 (칸이 여럿이고 다 찼을 때): 맞는 부위 칸을 누르면 거기에 낀다
	UItemBase* ItemToEquip = SelectedItem.Get();
	const UItemDataAsset* SelectedData = ItemToEquip ? ItemToEquip->GetItemDataAsset() : nullptr;
	SelectedItem.Reset();
	if (Cell->IsEquipmentCell() && SelectedData && SelectedData->EquipmentTag == Cell->GetEquipmentTag())
	{
		RequestEquip(ItemToEquip, Cell->GetEquipSlotIndex());
		return;
	}

	// 그 밖에는 정보 카드 + 메뉴. 다른 아이템을 누르면 그 아이템으로 바뀐다
	if (Cell->GetItem())
	{
		OpenItemMenu(Cell->GetItem());
		return;
	}
	CloseItemMenu();
	RefreshAll();
}

void UEquipmentWindowWidget::HandleItemCellRightClicked(UItemCellWidget* Cell)
{
	UItemBase* Item = Cell ? Cell->GetItem() : nullptr;
	if (Item == nullptr)
	{
		return;
	}
	CloseItemMenu();
	SelectedItem.Reset();
	LastRejectMessage = FText::GetEmpty();
	if (CanChangeShownSlot() == false)
	{
		RefreshAll();	// 왜 못 바꾸는지는 안내 문구가 보인다
		return;
	}

	if (Cell->IsEquipmentCell())
	{
		RequestUnequip(Item);
		return;
	}
	// 바로 장착은 고르지 않는다: 빈칸이 없으면 0번 칸과 바꾼다
	UUnitSlotComponent* SlotComponent = UUnitSlotComponent::Get(this);
	const UUnitSlot* UnitSlot = SlotComponent ? SlotComponent->GetUnitSlotByIndex(ShownSlotIndex) : nullptr;
	bool bNeedsChoice = false;
	RequestEquip(Item, FindEquipSlotIndexToEquip(UnitSlot, Item->GetItemDataAsset(), bNeedsChoice));
}

void UEquipmentWindowWidget::HandleItemMenuEquipClicked()
{
	UItemBase* Item = MenuItem.Get();
	CloseItemMenu();
	if (Item == nullptr)
	{
		RefreshAll();
		return;
	}
	LastRejectMessage = FText::GetEmpty();

	UUnitSlotComponent* SlotComponent = UUnitSlotComponent::Get(this);
	const UUnitSlot* UnitSlot = SlotComponent ? SlotComponent->GetUnitSlotByIndex(ShownSlotIndex) : nullptr;
	bool bNeedsChoice = false;
	const int32 EquipSlotIndex = FindEquipSlotIndexToEquip(UnitSlot, Item->GetItemDataAsset(), bNeedsChoice);
	if (bNeedsChoice)
	{
		SelectedItem = Item;	// 맞는 부위 칸이 강조된다 → 그 칸을 누르면 HandleItemCellClicked가 낀다
		RefreshAll();
		return;
	}
	RequestEquip(Item, EquipSlotIndex);
}

void UEquipmentWindowWidget::HandleItemMenuUnequipClicked()
{
	UItemBase* Item = MenuItem.Get();
	CloseItemMenu();
	LastRejectMessage = FText::GetEmpty();
	if (Item == nullptr)
	{
		RefreshAll();
		return;
	}
	RequestUnequip(Item);
}

void UEquipmentWindowWidget::HandleItemMenuGiveTargetChosen(int32 ToUnitSlotIndex)
{
	UItemBase* Item = MenuItem.Get();
	CloseItemMenu();
	LastRejectMessage = FText::GetEmpty();
	if (Item == nullptr)
	{
		RefreshAll();
		return;
	}
	RequestTransfer(Item, ToUnitSlotIndex);
}

void UEquipmentWindowWidget::HandleItemMenuCloseClicked()
{
	CloseItemMenu();
	RefreshAll();
}

void UEquipmentWindowWidget::HandleItemMenuLayoutChanged()
{
	KeepItemMenuInsideCanvas();
}

void UEquipmentWindowWidget::RequestEquip(UItemBase* Item, int32 EquipSlotIndex)
{
	ASPPlayerController* PC = Cast<ASPPlayerController>(GetOwningPlayer());
	if (PC && Item && IsWaitingForRequest() == false)
	{
		PendingRequest = { EItemRequestType::Equip, ShownSlotIndex, Item };
		PC->Server_EquipItem(ShownSlotIndex, Item, EquipSlotIndex);
	}
	// 리슨 서버 호스트는 RPC가 그 자리에서 실행되어 답이 이미 왔을 수 있다 → 지금 상태로 다시 그린다
	RefreshAll();
}

void UEquipmentWindowWidget::RequestUnequip(UItemBase* Item)
{
	ASPPlayerController* PC = Cast<ASPPlayerController>(GetOwningPlayer());
	if (PC && Item && IsWaitingForRequest() == false)
	{
		PendingRequest = { EItemRequestType::Unequip, ShownSlotIndex, Item };
		PC->Server_UnequipItem(ShownSlotIndex, Item);
	}
	RefreshAll();
}

void UEquipmentWindowWidget::RequestTransfer(UItemBase* Item, int32 ToUnitSlotIndex)
{
	ASPPlayerController* PC = Cast<ASPPlayerController>(GetOwningPlayer());
	if (PC && Item && IsWaitingForRequest() == false)
	{
		// 성공하면 보낸 슬롯에서 빠진다 → 보낸 슬롯을 기다린다
		PendingRequest = { EItemRequestType::Transfer, ShownSlotIndex, Item };
		PC->Server_TransferItem(ShownSlotIndex, Item, ToUnitSlotIndex);
	}
	RefreshAll();
}

bool UEquipmentWindowWidget::IsPendingRequestAnswered() const
{
	UUnitSlotComponent* SlotComponent = UUnitSlotComponent::Get(this);
	const UUnitSlot* UnitSlot = SlotComponent ? SlotComponent->GetUnitSlotByIndex(PendingRequest.UnitSlotIndex) : nullptr;
	const UItemBase* Item = PendingRequest.Item.Get();
	// 슬롯이나 아이템이 없어졌으면 더 기다릴 것이 없다
	if (UnitSlot == nullptr || Item == nullptr)
	{
		return true;
	}

	const bool bIsEquipped = UnitSlot->GetEquippedItemEntries().ContainsByPredicate(
		[Item](const FEquippedItemEntry& Entry) { return Entry.Item == Item; });
	switch (PendingRequest.RequestType)
	{
	case EItemRequestType::Equip:		return bIsEquipped;
	case EItemRequestType::Unequip:		return UnitSlot->IsInInventory(Item);
	case EItemRequestType::Transfer:	return UnitSlot->ContainsItem(Item) == false;
	default:							return true;
	}
}

int32 UEquipmentWindowWidget::FindEquipSlotIndexToEquip(const UUnitSlot* UnitSlot, const UItemDataAsset* ItemData, bool& bOutNeedsChoice) const
{
	bOutNeedsChoice = false;
	const UUnitSlotComponent* SlotComponent = UUnitSlotComponent::Get(this);
	if (UnitSlot == nullptr || ItemData == nullptr || SlotComponent == nullptr)
	{
		return 0;
	}
	// 칸 구성에 없는 부위면 0 → 서버가 NoSlotForTag로 거부하고 이유를 보인다
	const int32 SlotCount = SlotComponent->GetEquipmentSlotCount(ItemData->EquipmentTag);
	for (int32 EquipSlotIndex = 0; EquipSlotIndex < SlotCount; ++EquipSlotIndex)
	{
		if (UnitSlot->GetEquippedItemByTag(ItemData->EquipmentTag, EquipSlotIndex) == nullptr)
		{
			return EquipSlotIndex;
		}
	}
	bOutNeedsChoice = SlotCount > 1;
	return 0;
}

EEquipItemResult UEquipmentWindowWidget::GetShownSlotChangeCheck() const
{
	const UUnitSlotComponent* SlotComponent = UUnitSlotComponent::Get(this);
	const APlayerController* PC = GetOwningPlayer();
	if (SlotComponent == nullptr)
	{
		return EEquipItemResult::InvalidSlot;
	}
	return SlotComponent->CanPlayerChangeEquipment(PC ? PC->PlayerState.Get() : nullptr, ShownSlotIndex);
}

bool UEquipmentWindowWidget::CanChangeShownSlot() const
{
	return GetShownSlotChangeCheck() == EEquipItemResult::Success && IsWaitingForRequest() == false;
}

void UEquipmentWindowWidget::OpenItemMenu(UItemBase* Item)
{
	if (ItemActionMenu_Item == nullptr || Item == nullptr)
	{
		return;
	}
	MenuItem = Item;
	ItemActionMenu_Item->ShowActions();
	ItemActionMenu_Item->SetVisibility(ESlateVisibility::Visible);
	RefreshAll();	// 메뉴 내용은 RefreshItemMenu가 채운다
	PlaceItemMenuAtCursor();
}

void UEquipmentWindowWidget::CloseItemMenu()
{
	MenuItem.Reset();
	if (ItemActionMenu_Item)
	{
		ItemActionMenu_Item->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void UEquipmentWindowWidget::RefreshItemMenu(const UUnitSlot* UnitSlot, bool bCanChange)
{
	UItemBase* Item = MenuItem.Get();
	if (ItemActionMenu_Item == nullptr || Item == nullptr)
	{
		CloseItemMenu();
		return;
	}
	// 아이템이 이 슬롯에서 빠졌으면 (넘겨졌음, 다른 기기에서 바뀜, 슬롯을 바꿔 봄) 닫는다
	const UItemDataAsset* ItemData = Item->GetItemDataAsset();
	if (UnitSlot == nullptr || ItemData == nullptr || UnitSlot->ContainsItem(Item) == false)
	{
		CloseItemMenu();
		return;
	}

	const bool bIsEquipped = UnitSlot->IsInInventory(Item) == false;

	// 끼면 빠질 장비. 칸을 플레이어가 고르는 경우는 어느 것이 빠질지 아직 모른다
	const UItemDataAsset* ComparedItemData = nullptr;
	if (bIsEquipped == false)
	{
		bool bNeedsChoice = false;
		const int32 EquipSlotIndex = FindEquipSlotIndexToEquip(UnitSlot, ItemData, bNeedsChoice);
		const UItemBase* ReplacedItem = bNeedsChoice ? nullptr : UnitSlot->GetEquippedItemByTag(ItemData->EquipmentTag, EquipSlotIndex);
		ComparedItemData = ReplacedItem ? ReplacedItem->GetItemDataAsset() : nullptr;
	}

	// 받을 슬롯: 유닛이 있는 다른 슬롯 전부 (서버 S_RequestTransferItem과 같은 조건)
	TArray<FItemGiveTarget> GiveTargets;
	UUnitSlotComponent* SlotComponent = UUnitSlotComponent::Get(this);
	const APlayerController* PC = GetOwningPlayer();
	const APlayerState* MyPS = PC ? PC->PlayerState.Get() : nullptr;
	if (SlotComponent)
	{
		const TArray<UUnitSlot*>& UnitSlots = SlotComponent->GetUnitSlots();
		for (int32 SlotIndex = 0; SlotIndex < UnitSlots.Num(); ++SlotIndex)
		{
			const UUnitSlot* Candidate = UnitSlots[SlotIndex];
			if (SlotIndex == ShownSlotIndex || Candidate == nullptr || Candidate->GetCurrentUnit() == nullptr)
			{
				continue;
			}
			FItemGiveTarget& Target = GiveTargets.AddDefaulted_GetRef();
			Target.UnitSlotIndex = SlotIndex;
			Target.Unit = Candidate->GetCurrentUnit();
			Target.OwnerPlayerState = Cast<ASPPlayerState>(Candidate->GetOwnerPlayerState());
			Target.bIsMine = MyPS != nullptr && Candidate->GetOwnerPlayerState() == MyPS;
		}
	}

	ItemActionMenu_Item->SetMenu(ItemData, ComparedItemData, bIsEquipped, bCanChange, GiveTargets);
}

void UEquipmentWindowWidget::PlaceItemMenuAtCursor()
{
	if (bPlaceItemMenuAtCursor == false || ItemActionMenu_Item == nullptr || FSlateApplication::IsInitialized() == false)
	{
		return;
	}
	// Canvas Panel 안에 있을 때만 옮긴다. 다른 상자면 WBP에 놓은 자리 그대로
	UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(ItemActionMenu_Item->Slot);
	const UPanelWidget* CanvasPanel = ItemActionMenu_Item->GetParent();
	if (CanvasSlot == nullptr || CanvasPanel == nullptr)
	{
		return;
	}
	CanvasSlot->SetPosition(CanvasPanel->GetCachedGeometry().AbsoluteToLocal(FSlateApplication::Get().GetCursorPos()));
	KeepItemMenuInsideCanvas();
}

void UEquipmentWindowWidget::KeepItemMenuInsideCanvas()
{
	if (ItemActionMenu_Item == nullptr || ItemActionMenu_Item->GetVisibility() == ESlateVisibility::Collapsed)
	{
		return;
	}
	UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(ItemActionMenu_Item->Slot);
	const UPanelWidget* CanvasPanel = ItemActionMenu_Item->GetParent();
	if (CanvasSlot == nullptr || CanvasPanel == nullptr)
	{
		return;
	}

	// Size To Content 칸은 새 DesiredSize로 그려진다 (엔진 SConstraintCanvas.cpp ArrangeChildren의 AutoSize).
	// 내용이 바뀐 직후라 크기를 먼저 다시 잰다
	ItemActionMenu_Item->ForceLayoutPrepass();
	const FVector2D MenuSize = ItemActionMenu_Item->GetDesiredSize();
	const FVector2D CanvasSize = CanvasPanel->GetCachedGeometry().GetLocalSize();

	// 앵커가 왼쪽 위라고 가정 (WBP 작업 단계에 적음)
	FVector2D MenuLocalPosition = CanvasSlot->GetPosition();
	MenuLocalPosition.X = FMath::Clamp(MenuLocalPosition.X, 0.0, FMath::Max(0.0, CanvasSize.X - MenuSize.X));
	MenuLocalPosition.Y = FMath::Clamp(MenuLocalPosition.Y, 0.0, FMath::Max(0.0, CanvasSize.Y - MenuSize.Y));
	CanvasSlot->SetPosition(MenuLocalPosition);
}

void UEquipmentWindowWidget::RefreshAll()
{
	UUnitSlotComponent* SlotComponent = UUnitSlotComponent::Get(this);
	if (SlotComponent == nullptr)
	{
		return;
	}

	// 유닛이 있는 슬롯만 탭으로 (유닛 없는 슬롯은 담당자가 없다)
	TArray<int32> ShownSlotIndices;
	const TArray<UUnitSlot*>& UnitSlots = SlotComponent->GetUnitSlots();
	for (int32 SlotIndex = 0; SlotIndex < UnitSlots.Num(); ++SlotIndex)
	{
		if (UnitSlots[SlotIndex] && UnitSlots[SlotIndex]->GetCurrentUnit())
		{
			ShownSlotIndices.Add(SlotIndex);
		}
	}
	ChooseShownSlot(ShownSlotIndices);
	RefreshSlotTabs(ShownSlotIndices);

	const UUnitSlot* UnitSlot = UnitSlots.IsValidIndex(ShownSlotIndex) ? UnitSlots[ShownSlotIndex] : nullptr;

	// 서버 검사와 같은 규칙으로 버튼을 잠근다
	const EEquipItemResult ChangeCheck = GetShownSlotChangeCheck();
	const bool bCanChange = UnitSlot != nullptr && CanChangeShownSlot();

	// 고른 아이템이 이 슬롯 인벤토리에서 빠졌으면 (다른 기기에서 바뀜 등) 선택을 푼다
	if (SelectedItem.IsValid() && (UnitSlot == nullptr || UnitSlot->IsInInventory(SelectedItem.Get()) == false || bCanChange == false))
	{
		SelectedItem.Reset();
	}

	RefreshEquipmentCells(UnitSlot, bCanChange);
	RefreshInventoryCells(UnitSlot);
	RefreshStats(UnitSlot);
	RefreshItemMenu(UnitSlot, bCanChange);

	if (TextBlock_UnitName)
	{
		const AUnit* Unit = UnitSlot ? UnitSlot->GetCurrentUnit() : nullptr;
		const UUnitDataAsset* UnitData = Unit ? Unit->GetUnitData() : nullptr;
		TextBlock_UnitName->SetText(UnitData ? UnitData->UnitName : FText::GetEmpty());
	}

	if (LastRejectMessage.IsEmpty() == false)
	{
		SetMessage(LastRejectMessage);
	}
	else if (UnitSlot != nullptr && ChangeCheck == EEquipItemResult::WrongPhase)
	{
		SetMessage(WrongPhaseHint);
	}
	else if (UnitSlot != nullptr && ChangeCheck == EEquipItemResult::NotSlotOwner)
	{
		SetMessage(NotMySlotHint);
	}
	else if (SelectedItem.IsValid())
	{
		SetMessage(SelectSlotHint);
	}
	else
	{
		SetMessage(FText::GetEmpty());
	}
}

void UEquipmentWindowWidget::ChooseShownSlot(const TArray<int32>& ShownSlotIndices)
{
	if (ShownSlotIndices.Contains(ShownSlotIndex))
	{
		return;
	}
	SelectedItem.Reset();
	ShownSlotIndex = ShownSlotIndices.IsEmpty() ? INDEX_NONE : ShownSlotIndices[0];

	UUnitSlotComponent* SlotComponent = UUnitSlotComponent::Get(this);
	const APlayerController* PC = GetOwningPlayer();
	const APlayerState* MyPS = PC ? PC->PlayerState.Get() : nullptr;
	if (SlotComponent == nullptr || MyPS == nullptr)
	{
		return;
	}
	for (const int32 SlotIndex : ShownSlotIndices)
	{
		if (SlotComponent->GetUnitSlots()[SlotIndex]->GetOwnerPlayerState() == MyPS)
		{
			ShownSlotIndex = SlotIndex;
			return;
		}
	}
}

void UEquipmentWindowWidget::RefreshSlotTabs(const TArray<int32>& ShownSlotIndices)
{
	UUnitSlotComponent* SlotComponent = UUnitSlotComponent::Get(this);
	if (Panel_SlotTabs == nullptr || SlotTabClass == nullptr || SlotComponent == nullptr)
	{
		return;
	}

	while (Panel_SlotTabs->GetChildrenCount() < ShownSlotIndices.Num())
	{
		UUnitSlotTabWidget* Tab = CreateWidget<UUnitSlotTabWidget>(this, SlotTabClass);
		Tab->OnUnitSlotTabClickedEvent.AddUObject(this, &UEquipmentWindowWidget::HandleSlotTabClicked);
		Panel_SlotTabs->AddChild(Tab);
	}
	while (Panel_SlotTabs->GetChildrenCount() > ShownSlotIndices.Num())
	{
		Panel_SlotTabs->RemoveChildAt(Panel_SlotTabs->GetChildrenCount() - 1);
	}

	const APlayerController* PC = GetOwningPlayer();
	const APlayerState* MyPS = PC ? PC->PlayerState.Get() : nullptr;
	const TArray<UUnitSlot*>& UnitSlots = SlotComponent->GetUnitSlots();
	for (int32 ChildIndex = 0; ChildIndex < ShownSlotIndices.Num(); ++ChildIndex)
	{
		UUnitSlotTabWidget* Tab = Cast<UUnitSlotTabWidget>(Panel_SlotTabs->GetChildAt(ChildIndex));
		const int32 SlotIndex = ShownSlotIndices[ChildIndex];
		const UUnitSlot* UnitSlot = UnitSlots[SlotIndex];
		if (Tab == nullptr)
		{
			continue;
		}
		const bool bIsMine = MyPS != nullptr && UnitSlot->GetOwnerPlayerState() == MyPS;
		Tab->SetTab(SlotIndex, UnitSlot->GetCurrentUnit(), Cast<ASPPlayerState>(UnitSlot->GetOwnerPlayerState()), bIsMine, SlotIndex == ShownSlotIndex);
	}
}

void UEquipmentWindowWidget::RefreshEquipmentCells(const UUnitSlot* UnitSlot, bool bCanChange)
{
	UUnitSlotComponent* SlotComponent = UUnitSlotComponent::Get(this);
	if (Panel_EquipmentCells == nullptr || SlotComponent == nullptr)
	{
		return;
	}

	int32 CellCount = 0;
	for (const FEquipmentSlotRule& Rule : SlotComponent->GetEquipmentSlotRules())
	{
		CellCount += FMath::Max(Rule.SlotCount, 0);
	}
	ResizeCells(Panel_EquipmentCells, UnitSlot ? CellCount : 0);
	if (UnitSlot == nullptr)
	{
		return;
	}

	const UItemDataAsset* SelectedData = SelectedItem.IsValid() ? SelectedItem->GetItemDataAsset() : nullptr;
	int32 ChildIndex = 0;
	for (const FEquipmentSlotRule& Rule : SlotComponent->GetEquipmentSlotRules())
	{
		for (int32 EquipSlotIndex = 0; EquipSlotIndex < Rule.SlotCount; ++EquipSlotIndex)
		{
			UItemCellWidget* Cell = Cast<UItemCellWidget>(Panel_EquipmentCells->GetChildAt(ChildIndex++));
			if (Cell == nullptr)
			{
				continue;
			}
			UItemBase* EquippedItem = UnitSlot->GetEquippedItemByTag(Rule.EquipmentTag, EquipSlotIndex);
			const bool bIsTarget = SelectedData != nullptr && SelectedData->EquipmentTag == Rule.EquipmentTag;
			// 아이템이 있는 칸은 늘 누를 수 있다 (정보는 언제든 본다). 빈칸은 바꿀 칸을 고르는 중일 때 맞는 부위만
			const bool bIsCellEnabled = EquippedItem != nullptr || (bCanChange && bIsTarget);
			const bool bIsHighlighted = bIsTarget || (EquippedItem != nullptr && EquippedItem == MenuItem.Get());
			Cell->SetCell(EquippedItem, Rule.EquipmentTag, EquipSlotIndex, GetEquipmentLabel(Rule.EquipmentTag), bIsCellEnabled, bIsHighlighted);
		}
	}
}

void UEquipmentWindowWidget::RefreshInventoryCells(const UUnitSlot* UnitSlot)
{
	if (Panel_Inventory == nullptr)
	{
		return;
	}

	// 클라에서는 항목이 아이템 객체·DA보다 먼저 올 수 있다. 다 온 것만 보이고 다음 알림을 기다린다
	TArray<UItemBase*> ShownItems;
	if (UnitSlot)
	{
		for (const FInventoryEntry& Entry : UnitSlot->GetInventoryEntries())
		{
			if (Entry.Item && Entry.Item->GetItemDataAsset())
			{
				ShownItems.Add(Entry.Item);
			}
		}
	}

	ResizeCells(Panel_Inventory, ShownItems.Num());
	for (int32 ChildIndex = 0; ChildIndex < ShownItems.Num(); ++ChildIndex)
	{
		if (UItemCellWidget* Cell = Cast<UItemCellWidget>(Panel_Inventory->GetChildAt(ChildIndex)))
		{
			// 늘 누를 수 있다: 좌클릭은 정보 카드, 바꿀 수 있는지는 메뉴 버튼과 우클릭이 따로 본다
			const bool bIsHighlighted = SelectedItem.Get() == ShownItems[ChildIndex] || MenuItem.Get() == ShownItems[ChildIndex];
			Cell->SetCell(ShownItems[ChildIndex], FGameplayTag(), INDEX_NONE, FText::GetEmpty(), true, bIsHighlighted);
		}
	}
}

void UEquipmentWindowWidget::RefreshStats(const UUnitSlot* UnitSlot)
{
	if (TextBlock_Stats == nullptr)
	{
		return;
	}
	const AUnit* Unit = UnitSlot ? UnitSlot->GetCurrentUnit() : nullptr;
	const UStatComponent* Stats = Unit ? Unit->GetStatComponent() : nullptr;
	if (Stats == nullptr)
	{
		TextBlock_Stats->SetText(FText::GetEmpty());
		return;
	}

	TArray<FText> Lines;
	for (const FEquipmentStatRow& Row : StatRows)
	{
		FFormatNamedArguments Args;
		Args.Add(TEXT("Label"), Row.Label);

		if (Row.StatTag == SPTags::Stat::Combat::Primary::MaxHealth)
		{
			Args.Add(TEXT("Current"), Stats->GetCurrentHealth());
			Args.Add(TEXT("Max"), Stats->GetStat(Row.StatTag));
			Lines.Add(FText::Format(HealthLineFormat, Args));
			continue;
		}

		switch (UStatComponent::GetModifierTarget(Row.StatTag))
		{
		case EStatModifierTarget::Gimmick:
			Args.Add(TEXT("Value"), Stats->GetGimmickStat(Row.StatTag));
			Lines.Add(FText::Format(StatLineFormat, Args));
			break;
		case EStatModifierTarget::Resistance:
			Args.Add(TEXT("Value"), FText::FromString(StatMath::PercentToString(Stats->GetResistance(Row.StatTag))));
			Lines.Add(FText::Format(ResistanceLineFormat, Args));
			break;
		default:
			Args.Add(TEXT("Value"), Stats->GetStat(Row.StatTag));
			Lines.Add(FText::Format(StatLineFormat, Args));
			break;
		}
	}
	TextBlock_Stats->SetText(FText::Join(FText::FromString(TEXT("\n")), Lines));
}

void UEquipmentWindowWidget::ResizeCells(UPanelWidget* Panel, int32 Count)
{
	if (Panel == nullptr || ItemCellClass == nullptr)
	{
		return;
	}
	while (Panel->GetChildrenCount() < Count)
	{
		UItemCellWidget* Cell = CreateWidget<UItemCellWidget>(this, ItemCellClass);
		Cell->OnItemCellClickedEvent.AddUObject(this, &UEquipmentWindowWidget::HandleItemCellClicked);
		Cell->OnItemCellRightClickedEvent.AddUObject(this, &UEquipmentWindowWidget::HandleItemCellRightClicked);
		Panel->AddChild(Cell);
	}
	while (Panel->GetChildrenCount() > Count)
	{
		Panel->RemoveChildAt(Panel->GetChildrenCount() - 1);
	}
}

void UEquipmentWindowWidget::SetMessage(const FText& Message)
{
	if (TextBlock_Message)
	{
		TextBlock_Message->SetText(Message);
	}
}

FText UEquipmentWindowWidget::GetEquipmentLabel(const FGameplayTag& EquipmentTag) const
{
	const FText* Label = EquipmentLabels.Find(EquipmentTag);
	return Label ? *Label : FText::FromName(EquipmentTag.GetTagName());
}

FText UEquipmentWindowWidget::GetRejectMessage(EEquipItemResult Reason) const
{
	const FText* Message = RejectMessages.Find(Reason);
	return Message ? *Message : DefaultRejectMessage;
}

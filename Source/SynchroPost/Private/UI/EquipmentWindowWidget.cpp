#include "UI/EquipmentWindowWidget.h"

#include "Components/Button.h"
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
	UUnitSlotComponent* SlotComponent = UUnitSlotComponent::Get(this);
	const int32 ChangedSlotIndex = SlotComponent ? SlotComponent->GetUnitSlots().IndexOfByKey(ChangedSlot) : INDEX_NONE;

	// 요청한 슬롯이 바뀌었으면 답이 온 것이다
	if (ChangedSlotIndex != INDEX_NONE && ChangedSlotIndex == PendingSlotIndex)
	{
		PendingSlotIndex = INDEX_NONE;
	}
	RefreshAll();
}

void UEquipmentWindowWidget::HandleEquipItemRejected(EEquipItemResult Reason, int32 UnitSlotIndex)
{
	if (UnitSlotIndex == PendingSlotIndex)
	{
		PendingSlotIndex = INDEX_NONE;
	}
	LastRejectMessage = GetRejectMessage(Reason);
	RefreshAll();
}

void UEquipmentWindowWidget::HandleCloseClicked()
{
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
	LastRejectMessage = FText::GetEmpty();
	RefreshAll();
}

void UEquipmentWindowWidget::HandleItemCellClicked(UItemCellWidget* Cell)
{
	ASPPlayerController* PC = Cast<ASPPlayerController>(GetOwningPlayer());
	if (Cell == nullptr || PC == nullptr || ShownSlotIndex == INDEX_NONE || PendingSlotIndex != INDEX_NONE)
	{
		return;
	}
	LastRejectMessage = FText::GetEmpty();

	// 인벤토리 칸: 고르기 (다시 누르면 취소)
	if (Cell->IsEquipmentCell() == false)
	{
		SelectedItem = (SelectedItem.Get() == Cell->GetItem()) ? nullptr : Cell->GetItem();
		RefreshAll();
		return;
	}

	UItemBase* ItemToEquip = SelectedItem.Get();
	const UItemDataAsset* SelectedData = ItemToEquip ? ItemToEquip->GetItemDataAsset() : nullptr;
	if (SelectedData && SelectedData->EquipmentTag == Cell->GetEquipmentTag())
	{
		PendingSlotIndex = ShownSlotIndex;
		SelectedItem.Reset();
		PC->Server_EquipItem(ShownSlotIndex, ItemToEquip, Cell->GetEquipSlotIndex());
	}
	else if (ItemToEquip == nullptr && Cell->GetItem())
	{
		PendingSlotIndex = ShownSlotIndex;
		PC->Server_UnequipItem(ShownSlotIndex, Cell->GetEquipmentTag(), Cell->GetEquipSlotIndex());
	}
	// 리슨 서버 호스트는 RPC가 그 자리에서 실행되어 답이 이미 왔을 수 있다 → 지금 상태로 다시 그린다
	RefreshAll();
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
	const APlayerController* PC = GetOwningPlayer();
	const EEquipItemResult ChangeCheck = SlotComponent->CanPlayerChangeEquipment(PC ? PC->PlayerState.Get() : nullptr, ShownSlotIndex);
	const bool bCanChange = UnitSlot != nullptr && ChangeCheck == EEquipItemResult::Success && PendingSlotIndex == INDEX_NONE;

	// 고른 아이템이 이 슬롯 인벤토리에서 빠졌으면 (다른 기기에서 바뀜 등) 선택을 푼다
	if (SelectedItem.IsValid() && (UnitSlot == nullptr || UnitSlot->IsInInventory(SelectedItem.Get()) == false || bCanChange == false))
	{
		SelectedItem.Reset();
	}

	RefreshEquipmentCells(UnitSlot, bCanChange);
	RefreshInventoryCells(UnitSlot, bCanChange);
	RefreshStats(UnitSlot);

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
			// 고른 아이템이 있으면 맞는 부위 칸만, 없으면 해제할 수 있는 (차 있는) 칸만 누를 수 있다
			const bool bIsCellEnabled = bCanChange && (SelectedData ? bIsTarget : EquippedItem != nullptr);
			Cell->SetCell(EquippedItem, Rule.EquipmentTag, EquipSlotIndex, GetEquipmentLabel(Rule.EquipmentTag), bIsCellEnabled, bIsTarget);
		}
	}
}

void UEquipmentWindowWidget::RefreshInventoryCells(const UUnitSlot* UnitSlot, bool bCanChange)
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
			Cell->SetCell(ShownItems[ChildIndex], FGameplayTag(), INDEX_NONE, FText::GetEmpty(), bCanChange, SelectedItem.Get() == ShownItems[ChildIndex]);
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
			Args.Add(TEXT("Value"), Stats->GetResistance(Row.StatTag));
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

#include "UI/ResultWidget.h"

#include "Components/PanelWidget.h"
#include "Components/TextBlock.h"
#include "Framework/RunProgressComponent.h"
#include "Framework/SPPlayerController.h"
#include "Framework/SPPlayerState.h"
#include "Item/ItemDataAsset.h"
#include "Slot/UnitSlot.h"
#include "Slot/UnitSlotComponent.h"
#include "UI/RewardSlotButtonWidget.h"
#include "SynchroPost.h"

namespace ResultWidgetPrivate
{
	FText GetRejectMessage(ERewardClaimRejectReason Reason)
	{
		switch (Reason)
		{
		case ERewardClaimRejectReason::AlreadyClaimed:	return NSLOCTEXT("Reward", "AlreadyClaimed", "다른 사람이 먼저 가져갔어요");
		case ERewardClaimRejectReason::NotMySlot:		return NSLOCTEXT("Reward", "NotMySlot", "내가 맡은 슬롯이 아니에요");
		case ERewardClaimRejectReason::NotRewardPhase:	return NSLOCTEXT("Reward", "NotRewardPhase", "보상을 받을 수 없는 때예요");
		default:										return NSLOCTEXT("Reward", "ClaimFailed", "보상을 받지 못했어요");
		}
	}
}

void UResultWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (URunProgressComponent* RunProgress = URunProgressComponent::Get(this))
	{
		RunProgress->OnPlayerProgressChangedEvent.AddUniqueDynamic(this, &UResultWidget::HandlePlayerProgressChanged);
	}
	// 끊긴 사람의 슬롯이 호스트에게 넘어가면 누를 수 있는 칸이 바뀐다
	if (UUnitSlotComponent* SlotComponent = UUnitSlotComponent::Get(this))
	{
		SlotComponent->OnSlotOwnerChangedEvent.AddUniqueDynamic(this, &UResultWidget::HandleSlotOwnerChanged);
	}
	if (ASPPlayerController* PC = Cast<ASPPlayerController>(GetOwningPlayer()))
	{
		PC->OnRewardClaimRejectedEvent.Remove(RewardClaimRejectedHandle);
		RewardClaimRejectedHandle = PC->OnRewardClaimRejectedEvent.AddUObject(this, &UResultWidget::HandleRewardClaimRejected);
	}
	RefreshAll();
}

void UResultWidget::NativeDestruct()
{
	if (URunProgressComponent* RunProgress = URunProgressComponent::Get(this))
	{
		RunProgress->OnPlayerProgressChangedEvent.RemoveDynamic(this, &UResultWidget::HandlePlayerProgressChanged);
	}
	if (UUnitSlotComponent* SlotComponent = UUnitSlotComponent::Get(this))
	{
		SlotComponent->OnSlotOwnerChangedEvent.RemoveDynamic(this, &UResultWidget::HandleSlotOwnerChanged);
	}
	if (ASPPlayerController* PC = Cast<ASPPlayerController>(GetOwningPlayer()))
	{
		PC->OnRewardClaimRejectedEvent.Remove(RewardClaimRejectedHandle);
	}
	RewardClaimRejectedHandle.Reset();
	Super::NativeDestruct();
}

void UResultWidget::HandlePlayerProgressChanged()
{
	RefreshAll();
}

void UResultWidget::HandleSlotOwnerChanged(UUnitSlot* ChangedSlot)
{
	RefreshAll();
}

void UResultWidget::RefreshAll()
{
	const URunProgressComponent* RunProgress = URunProgressComponent::Get(this);
	if (RunProgress == nullptr)
	{
		return;
	}

	const FRewardReveal& Reveal = RunProgress->GetRewardReveal();
	const bool bIsThisStage = Reveal.StageSerial == RunProgress->GetStageLoadSerial();
	const bool bIsRevealing = bIsThisStage && RunProgress->IsRewardFinished() == false;
	UItemDataAsset* CurrentItem = bIsRevealing ? Reveal.CurrentItem.Get() : nullptr;

	// 새 아이템이 공개됐다: 지난 요청·거부 메시지는 이제 의미가 없다
	if (Reveal.StageSerial != ShownStageSerial || Reveal.RevealIndex != ShownRevealIndex)
	{
		ShownStageSerial = Reveal.StageSerial;
		ShownRevealIndex = Reveal.RevealIndex;
		PendingClaimStageSerial = INDEX_NONE;
		PendingClaimRevealIndex = INDEX_NONE;
		if (TextBlock_RejectMessage)
		{
			TextBlock_RejectMessage->SetText(FText::GetEmpty());
		}
		BP_OnRewardItemSet(CurrentItem);
	}

	if (TextBlock_ItemName)
	{
		TextBlock_ItemName->SetText(CurrentItem ? CurrentItem->ItemName : FText::GetEmpty());
	}
	if (TextBlock_RevealCount)
	{
		TextBlock_RevealCount->SetText(bIsRevealing
			? FText::Format(NSLOCTEXT("Reward", "RevealCount", "{0} / {1}"), Reveal.RevealIndex + 1, Reveal.TotalCount)
			: FText::GetEmpty());
	}
	if (TextBlock_LastClaim)
	{
		const FRewardClaim& LastClaim = Reveal.LastClaim;
		TextBlock_LastClaim->SetText((bIsThisStage && LastClaim.Item)
			? FText::Format(NSLOCTEXT("Reward", "LastClaim", "{0} → 슬롯 {1} ({2})"),
				LastClaim.Item->ItemName, LastClaim.UnitSlotIndex + 1,
				FText::FromString(LastClaim.Claimer ? LastClaim.Claimer->GetPlayerName() : FString()))
			: FText::GetEmpty());
	}

	RefreshRewardSlots(Reveal, bIsRevealing);
}

void UResultWidget::RefreshRewardSlots(const FRewardReveal& Reveal, bool bIsRevealing)
{
	UUnitSlotComponent* SlotComponent = UUnitSlotComponent::Get(this);
	if (Panel_RewardSlots == nullptr || RewardSlotButtonClass == nullptr || SlotComponent == nullptr)
	{
		return;
	}

	const APlayerController* PC = GetOwningPlayer();
	const APlayerState* MyPS = PC ? PC->PlayerState.Get() : nullptr;
	const bool bIsWaitingAnswer = PendingClaimRevealIndex == Reveal.RevealIndex;

	// 유닛이 있는 슬롯만 칸으로 (유닛 없는 슬롯은 담당자가 없다)
	TArray<int32> ShownSlotIndices;
	const TArray<UUnitSlot*>& UnitSlots = SlotComponent->GetUnitSlots();
	for (int32 SlotIndex = 0; SlotIndex < UnitSlots.Num(); ++SlotIndex)
	{
		if (UnitSlots[SlotIndex] && UnitSlots[SlotIndex]->GetCurrentUnit())
		{
			ShownSlotIndices.Add(SlotIndex);
		}
	}

	while (Panel_RewardSlots->GetChildrenCount() < ShownSlotIndices.Num())
	{
		URewardSlotButtonWidget* SlotButton = CreateWidget<URewardSlotButtonWidget>(this, RewardSlotButtonClass);
		SlotButton->OnRewardSlotPressedEvent.AddUObject(this, &UResultWidget::HandleRewardSlotPressed);
		SlotButton->OnRewardSlotClickedEvent.AddUObject(this, &UResultWidget::HandleRewardSlotClicked);
		Panel_RewardSlots->AddChild(SlotButton);
	}
	while (Panel_RewardSlots->GetChildrenCount() > ShownSlotIndices.Num())
	{
		Panel_RewardSlots->RemoveChildAt(Panel_RewardSlots->GetChildrenCount() - 1);
	}

	for (int32 ChildIndex = 0; ChildIndex < ShownSlotIndices.Num(); ++ChildIndex)
	{
		URewardSlotButtonWidget* SlotButton = Cast<URewardSlotButtonWidget>(Panel_RewardSlots->GetChildAt(ChildIndex));
		const UUnitSlot* UnitSlot = UnitSlots[ShownSlotIndices[ChildIndex]];
		if (SlotButton == nullptr)
		{
			continue;
		}
		const bool bIsMine = MyPS != nullptr && UnitSlot->GetOwnerPlayerState() == MyPS;
		SlotButton->SetSlot(ShownSlotIndices[ChildIndex], UnitSlot->GetCurrentUnit(),
			Cast<ASPPlayerState>(UnitSlot->GetOwnerPlayerState()), bIsMine,
			bIsMine && bIsRevealing && bIsWaitingAnswer == false);
	}
}

void UResultWidget::HandleRewardSlotPressed(int32 UnitSlotIndex)
{
	const URunProgressComponent* RunProgress = URunProgressComponent::Get(this);
	if (RunProgress == nullptr)
	{
		return;
	}
	PressedStageSerial = RunProgress->GetRewardReveal().StageSerial;
	PressedRevealIndex = RunProgress->GetRewardReveal().RevealIndex;
	PressedSlotIndex = UnitSlotIndex;
}

void UResultWidget::HandleRewardSlotClicked(int32 UnitSlotIndex)
{
	const URunProgressComponent* RunProgress = URunProgressComponent::Get(this);
	ASPPlayerController* PC = Cast<ASPPlayerController>(GetOwningPlayer());
	if (RunProgress == nullptr || PC == nullptr)
	{
		return;
	}

	// 버튼은 뗄 때 클릭된다 (UButton 기본 ClickMethod = DownAndUp, SButton::OnMouseButtonUp).
	// 누른 채로 다음 아이템이 공개됐으면 누를 때 본 아이템이 아니므로 보내지 않는다
	const FRewardReveal& Reveal = RunProgress->GetRewardReveal();
	const bool bIsSameAsPressed = PressedStageSerial == Reveal.StageSerial
		&& PressedRevealIndex == Reveal.RevealIndex
		&& PressedSlotIndex == UnitSlotIndex;
	PressedStageSerial = INDEX_NONE;
	PressedRevealIndex = INDEX_NONE;
	PressedSlotIndex = INDEX_NONE;
	if (bIsSameAsPressed == false)
	{
		UE_LOG(LogSP, Log, TEXT("[Reward] 누른 뒤 공개 아이템이 바뀌어 요청 취소 | 슬롯=%d 순번=%d"), UnitSlotIndex, Reveal.RevealIndex);
		return;
	}

	// 그사이 다른 사람이 가져갔으면 서버가 순번 불일치로 거부한다
	PendingClaimStageSerial = Reveal.StageSerial;
	PendingClaimRevealIndex = Reveal.RevealIndex;
	PC->Server_ClaimReward(RunProgress->GetStageLoadSerial(), Reveal.RevealIndex, UnitSlotIndex);
	RefreshAll();
}

void UResultWidget::HandleRewardClaimRejected(ERewardClaimRejectReason Reason, int32 StageSerial, int32 RevealIndex)
{
	// 지난 요청의 거부 (그사이 다음 아이템이 공개되어 새로 요청했을 수 있다): 지금 대기를 풀지 않는다.
	// 지난 아이템을 누가 받았는지는 LastClaim으로 이미 보인다
	if (StageSerial != PendingClaimStageSerial || RevealIndex != PendingClaimRevealIndex)
	{
		return;
	}

	PendingClaimStageSerial = INDEX_NONE;
	PendingClaimRevealIndex = INDEX_NONE;
	if (TextBlock_RejectMessage)
	{
		TextBlock_RejectMessage->SetText(ResultWidgetPrivate::GetRejectMessage(Reason));
	}
	RefreshAll();
}

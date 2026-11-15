#include "UI/NodeSelectionWidget.h"
#include "UI/NodeButtonWidget.h"
#include "Components/HorizontalBox.h"
#include "Components/TextBlock.h"
#include "Framework/RunProgressComponent.h"
#include "Framework/SPPlayerController.h"
#include "Framework/SPPlayerState.h"

void UNodeSelectionWidget::RefreshNodeButtons()
{
	if (!NodeButtonContainer || !NodeButtonWidgetClass)
	{
		return;
	}
	NodeButtonContainer->ClearChildren();

	const URunProgressComponent* RunProgress = URunProgressComponent::Get(this);
	if (!RunProgress)
	{
		return;
	}

	// 서버 그래프가 아니라 복제된 선택지를 읽는다 (원격 클라에는 그래프가 없다)
	for (const FNodeChoice& Choice : RunProgress->GetReachableNodes())
	{
		UNodeButtonWidget* NodeButton = CreateWidget<UNodeButtonWidget>(this, NodeButtonWidgetClass);
		if (!NodeButton)
		{
			continue;
		}
		NodeButton->SetNodeChoice(Choice);
		NodeButton->OnNodeSelected.AddDynamic(this, &UNodeSelectionWidget::HandleNodeSelected);
		NodeButtonContainer->AddChild(NodeButton);
	}

	RefreshVoteState();
}

void UNodeSelectionWidget::NativeConstruct()
{
	Super::NativeConstruct();
	if (URunProgressComponent* RunProgress = URunProgressComponent::Get(this))
	{
		RunProgress->OnPlayerProgressChanged.AddUniqueDynamic(this, &UNodeSelectionWidget::HandlePlayerProgressChanged);
	}
}

void UNodeSelectionWidget::NativeDestruct()
{
	if (URunProgressComponent* RunProgress = URunProgressComponent::Get(this))
	{
		RunProgress->OnPlayerProgressChanged.RemoveDynamic(this, &UNodeSelectionWidget::HandlePlayerProgressChanged);
	}
	Super::NativeDestruct();
}

void UNodeSelectionWidget::RefreshVoteState()
{
	const URunProgressComponent* RunProgress = URunProgressComponent::Get(this);
	if (!RunProgress || !NodeButtonContainer)
	{
		return;
	}

	// 추첨 전에는 언제든 표를 바꿀 수 있다
	const bool bResolved = RunProgress->IsVoteResolved();
	NodeButtonContainer->SetIsEnabled(!bResolved);

	if (WaitingText)
	{
		const APlayerController* PC = GetOwningPlayer();
		const bool bVoted = RunProgress->GetVotedNode(PC ? PC->GetPlayerState<ASPPlayerState>() : nullptr) != INDEX_NONE;

		if (bResolved)
		{
			WaitingText->SetText(NSLOCTEXT("NodeSelect", "Resolved", "추첨 완료"));
		}
		else if (bVoted)
		{
			WaitingText->SetText(NSLOCTEXT("NodeSelect", "Voted", "투표함 · 다른 플레이어를 기다리는 중 (다시 누르면 변경)"));
		}
		WaitingText->SetVisibility(bResolved || bVoted ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
}

void UNodeSelectionWidget::HandleNodeSelected(int32 NodeIndex)
{
	const URunProgressComponent* RunProgress = URunProgressComponent::Get(this);
	ASPPlayerController* PC = Cast<ASPPlayerController>(GetOwningPlayer());
	if (PC && RunProgress)
	{
		PC->Server_VoteNode(RunProgress->GetStageLoadSerial(), NodeIndex);
	}
	// 잠그지 않는다: 표 바꾸기 허용. 결과가 나오면 RefreshVoteState가 잠근다
}

void UNodeSelectionWidget::HandlePlayerProgressChanged()
{
	RefreshVoteState();
}
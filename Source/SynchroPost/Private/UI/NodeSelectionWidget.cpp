#include "UI/NodeSelectionWidget.h"
#include "UI/NodeButtonWidget.h"
#include "Components/HorizontalBox.h"
#include "Components/TextBlock.h"
#include "Framework/RunProgressComponent.h"
#include "Framework/SPPlayerController.h"
#include "Framework/SPPlayerState.h"
#include "GameFramework/GameStateBase.h"
#include "UI/PlayerMarkerWidget.h"
#include "Framework/SynchroPostSettings.h"
#include "TimerManager.h"


void UNodeSelectionWidget::RefreshNodeButtons()
{
	if (HorizontalBox_NodeButtons == nullptr || NodeButtonWidgetClass == nullptr)
	{
		return;
	}
	StopReveal();
	HorizontalBox_NodeButtons->ClearChildren();

	const URunProgressComponent* RunProgress = URunProgressComponent::Get(this);
	if (RunProgress == nullptr)
	{
		return;
	}

	// 서버 그래프가 아니라 복제된 선택지를 읽는다 (원격 클라에는 그래프가 없다)
	for (const FNodeChoice& Choice : RunProgress->GetReachableNodes())
	{
		UNodeButtonWidget* NodeButton = CreateWidget<UNodeButtonWidget>(this, NodeButtonWidgetClass);
		if (NodeButton == nullptr)
		{
			continue;
		}
		NodeButton->SetNodeChoice(Choice);
		NodeButton->OnNodeSelectedEvent.AddDynamic(this, &UNodeSelectionWidget::HandleNodeSelected);
		HorizontalBox_NodeButtons->AddChild(NodeButton);
	}

	// 창을 여는 순간 이미 추첨이 끝나 있으면 (발표 중 접속 등) 룰렛 없이 결과만
	const bool bAlreadyResolved = RunProgress->IsVoteResolved();
	if (bAlreadyResolved)
	{
		RevealedSerial = RunProgress->GetVoteResult().StageSerial;
	}

	RefreshVoteState();

	if (bAlreadyResolved)
	{
		CollectRevealMarkers();
		ShowRevealResult();
	}
}

void UNodeSelectionWidget::NativeConstruct()
{
	Super::NativeConstruct();
	if (URunProgressComponent* RunProgress = URunProgressComponent::Get(this))
	{
		RunProgress->OnPlayerProgressChangedEvent.AddUniqueDynamic(this, &UNodeSelectionWidget::HandlePlayerProgressChanged);
	}
}

void UNodeSelectionWidget::NativeDestruct()
{
	StopReveal();
	if (URunProgressComponent* RunProgress = URunProgressComponent::Get(this))
	{
		RunProgress->OnPlayerProgressChangedEvent.RemoveDynamic(this, &UNodeSelectionWidget::HandlePlayerProgressChanged);
	}
	Super::NativeDestruct();
}

void UNodeSelectionWidget::RefreshVoteState()
{
	const URunProgressComponent* RunProgress = URunProgressComponent::Get(this);
	if (RunProgress == nullptr || HorizontalBox_NodeButtons == nullptr)
	{
		return;
	}

	// 추첨 전에는 언제든 표를 바꿀 수 있다
	const bool bResolved = RunProgress->IsVoteResolved();
	HorizontalBox_NodeButtons->SetIsEnabled(bResolved == false);

	const APlayerController* PC = GetOwningPlayer();
	const int32 MyVote = RunProgress->GetVotedNode(PC ? PC->GetPlayerState<ASPPlayerState>() : nullptr);
	
	// 노드별 투표자: 추첨 후엔 결과의 표 목록(룰렛과 일치), 전엔 실시간 표
	TMap<int32, TArray<const ASPPlayerState*>> VotersByNode;
	if (bResolved)
	{
		for (const FNodeBallot& Ballot : RunProgress->GetVoteResult().Ballots)
		{
			VotersByNode.FindOrAdd(Ballot.NodeIndex).Add(Ballot.Voter);
		}
	}
	else if (const AGameStateBase* GameState = GetWorld() ? GetWorld()->GetGameState() : nullptr)
	{
		TArray<const ASPPlayerState*> Players;
		for (const APlayerState* PS : GameState->PlayerArray)
		{
			if (const ASPPlayerState* SPPS = Cast<ASPPlayerState>(PS))
			{
				Players.Add(SPPS);
			}
		}
		Players.Sort([](const ASPPlayerState& A, const ASPPlayerState& B) { return A.GetPlayerNumber() < B.GetPlayerNumber(); });

		for (const ASPPlayerState* PS : Players)
		{
			const int32 Voted = RunProgress->GetVotedNode(PS);
			if (Voted != INDEX_NONE)
			{
				VotersByNode.FindOrAdd(Voted).Add(PS);
			}
		}
	}

	for (UWidget* Child : HorizontalBox_NodeButtons->GetAllChildren())
	{
		if (UNodeButtonWidget* NodeButton = Cast<UNodeButtonWidget>(Child))
		{
			NodeButton->SetVoters(VotersByNode.FindRef(NodeButton->GetNodeIndex()), NodeButton->GetNodeIndex() == MyVote);
		}
	}

	// 추첨 결과가 이 기기에 처음 도착했다 → 룰렛 (마커가 결과의 표 목록으로 다시 그려진 뒤)
	if (bResolved && RevealedSerial != RunProgress->GetVoteResult().StageSerial)
	{
		RevealedSerial = RunProgress->GetVoteResult().StageSerial;
		StartReveal();
	}
	else if (bResolved == false && TextBlock_Reveal)
	{
		TextBlock_Reveal->SetVisibility(ESlateVisibility::Collapsed);
	}


	if (TextBlock_Waiting)
	{
		const bool bVoted = MyVote != INDEX_NONE;
		if (bResolved)
		{
			TextBlock_Waiting->SetText(NSLOCTEXT("NodeSelect", "Resolved", "추첨 완료"));
		}
		else if (bVoted)
		{
			TextBlock_Waiting->SetText(NSLOCTEXT("NodeSelect", "Voted", "투표함 · 다른 플레이어를 기다리는 중 (다시 누르면 변경)"));
		}
		TextBlock_Waiting->SetVisibility(bResolved || bVoted ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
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

void UNodeSelectionWidget::CollectRevealMarkers()
{
	RevealMarkers.Reset();

	const URunProgressComponent* RunProgress = URunProgressComponent::Get(this);
	if (RunProgress == nullptr || HorizontalBox_NodeButtons == nullptr)
	{
		return;
	}

	TMap<int32, UNodeButtonWidget*> ButtonByNode;
	for (UWidget* Child : HorizontalBox_NodeButtons->GetAllChildren())
	{
		if (UNodeButtonWidget* NodeButton = Cast<UNodeButtonWidget>(Child))
		{
			ButtonByNode.Add(NodeButton->GetNodeIndex(), NodeButton);
		}
	}

	// 마커는 표 순서대로 노드별로 만들어졌다 → "그 노드의 몇 번째 표"로 짝짓는다
	TMap<int32, int32> NextIndexInNode;
	for (const FNodeBallot& Ballot : RunProgress->GetVoteResult().Ballots)
	{
		int32& IndexInNode = NextIndexInNode.FindOrAdd(Ballot.NodeIndex);
		UNodeButtonWidget* const* Button = ButtonByNode.Find(Ballot.NodeIndex);
		RevealMarkers.Add(Button ? (*Button)->GetVoterMarker(IndexInNode) : nullptr);
		++IndexInNode;
	}
}

void UNodeSelectionWidget::StartReveal()
{
	StopReveal();
	CollectRevealMarkers();

	const URunProgressComponent* RunProgress = URunProgressComponent::Get(this);
	const float SpinTime = GetDefault<USynchroPostSettings>()->VoteRevealDuration * RevealSpinRatio;

	// 표가 하나뿐이거나 시간이 없으면 바로 결과
	if (RunProgress == nullptr || RevealMarkers.Num() <= 1 || SpinTime <= 0.f)
	{
		ShowRevealResult();
		return;
	}

	// 간격이 Growth배씩 늘어나는 등비수열의 합 = SpinTime 이 되도록 첫 간격을 정한다
	const int32 Steps = RevealStepCount;
	RevealInterval = FMath::IsNearlyEqual(RevealIntervalGrowth, 1.f)
		? SpinTime / Steps
		: SpinTime * (RevealIntervalGrowth - 1.f) / (FMath::Pow(RevealIntervalGrowth, Steps) - 1.f);

	RevealStepsLeft = Steps;
	RevealCurrent = INDEX_NONE;
	GetWorld()->GetTimerManager().SetTimer(RevealTimerHandle, this, &UNodeSelectionWidget::HandleRevealStep, RevealInterval, false);
}

void UNodeSelectionWidget::HandleRevealStep()
{
	const URunProgressComponent* RunProgress = URunProgressComponent::Get(this);
	if (RunProgress == nullptr)
	{
		return;
	}
	const int32 Winner = RunProgress->GetVoteResult().WinnerBallotIndex;

	--RevealStepsLeft;
	if (RevealStepsLeft <= 0)
	{
		ShowRevealResult();
		return;
	}

	// 같은 표에 연달아 머물지 않는다. 마지막 직전에는 당첨 표를 피해서 마지막 한 칸이 눈에 보이게
	TArray<int32> Candidates;
	for (int32 Index = 0; Index < RevealMarkers.Num(); ++Index)
	{
		const bool bSameAsNow = Index == RevealCurrent;
		const bool bWinnerTooEarly = RevealStepsLeft == 1 && Index == Winner;
		if (bSameAsNow == false && bWinnerTooEarly == false)
		{
			Candidates.Add(Index);
		}
	}
	const int32 Next = Candidates.Num() > 0 ? Candidates[FMath::RandRange(0, Candidates.Num() - 1)] : RevealCurrent;

	SetBallotHighlight(RevealCurrent, false, false);
	RevealCurrent = Next;
	SetBallotHighlight(RevealCurrent, true, false);

	if (TextBlock_Reveal)
	{
		TextBlock_Reveal->SetText(FText::Format(NSLOCTEXT("NodeSelect", "BallotOf", "{0}의 표"), GetBallotOwnerName(RevealCurrent)));
		TextBlock_Reveal->SetVisibility(ESlateVisibility::HitTestInvisible);
	}

	RevealInterval *= RevealIntervalGrowth;
	GetWorld()->GetTimerManager().SetTimer(RevealTimerHandle, this, &UNodeSelectionWidget::HandleRevealStep, RevealInterval, false);
}

void UNodeSelectionWidget::ShowRevealResult()
{
	const URunProgressComponent* RunProgress = URunProgressComponent::Get(this);
	if (RunProgress == nullptr)
	{
		return;
	}
	const int32 Winner = RunProgress->GetVoteResult().WinnerBallotIndex;

	if (RevealCurrent != Winner)
	{
		SetBallotHighlight(RevealCurrent, false, false);
	}
	RevealCurrent = Winner;
	SetBallotHighlight(Winner, true, true);

	if (TextBlock_Reveal)
	{
		TextBlock_Reveal->SetText(FText::Format(NSLOCTEXT("NodeSelect", "ChoiceOf", "{0}의 선택!"), GetBallotOwnerName(Winner)));
		TextBlock_Reveal->SetVisibility(ESlateVisibility::HitTestInvisible);
	}
}

void UNodeSelectionWidget::StopReveal()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(RevealTimerHandle);
	}
	RevealMarkers.Reset();
	RevealCurrent = INDEX_NONE;
	RevealStepsLeft = 0;
}

void UNodeSelectionWidget::SetBallotHighlight(int32 BallotIndex, bool bHighlighted, bool bFinal)
{
	if (RevealMarkers.IsValidIndex(BallotIndex))
	{
		if (UPlayerMarkerWidget* Marker = RevealMarkers[BallotIndex].Get())
		{
			Marker->SetRevealHighlight(bHighlighted, bFinal);
		}
	}
}

FText UNodeSelectionWidget::GetBallotOwnerName(int32 BallotIndex) const
{
	const URunProgressComponent* RunProgress = URunProgressComponent::Get(this);
	const TArray<FNodeBallot>* Ballots = RunProgress ? &RunProgress->GetVoteResult().Ballots : nullptr;
	if (Ballots && Ballots->IsValidIndex(BallotIndex) && (*Ballots)[BallotIndex].Voter)
	{
		return FText::FromString((*Ballots)[BallotIndex].Voter->GetPlayerName());
	}
	return NSLOCTEXT("NodeSelect", "LeftPlayer", "떠난 플레이어");
}
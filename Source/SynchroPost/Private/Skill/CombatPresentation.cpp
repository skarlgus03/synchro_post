#include "Skill/CombatPresentation.h"
#include "Skill/Step_Branch.h"
#include "SynchroPost.h"

void UCombatPresentation::CopyStepsFrom(const TArray<TObjectPtr<UPresentationStep>>& Templates)
{
	for (const UPresentationStep* Template : Templates)
	{
		if (Template != nullptr)   // 에디터에서 비워둔 슬롯은 건너뛴다
		{
			Steps.Add(DuplicateObject<UPresentationStep>(Template, this));
		}
	}
}

void UCombatPresentation::Play(const FEffectEventPayload& InPayload)
{
	UE_LOG(LogSP, Verbose, TEXT("[SP] 대본 시작: %s (Steps=%d)"), *GetNameSafe(InPayload.SourceAsset), Steps.Num());

	Payload = InPayload;
	Results.Build(Payload.Records);

	CollectPlayingSteps(Steps);
	ClaimResults();

	Advance();
}

void UCombatPresentation::CollectPlayingSteps(const TArray<TObjectPtr<UPresentationStep>>& InSteps)
{
	for (UPresentationStep* Step : InSteps)
	{
		if (const UStep_Branch* Branch = Cast<UStep_Branch>(Step))
		{
			CollectPlayingSteps(Branch->ChooseSteps(Payload));
		}
		else if (Step != nullptr)   // 에디터에서 비워둔 슬롯은 건너뛴다
		{
			PlayingSteps.Add(Step);
		}
	}
}

void UCombatPresentation::ClaimResults()
{
	const TArray<FPresentationResults::FPiece>& Pieces = Results.GetPieces();
	StepIndexByPiece.Init(INDEX_NONE, Pieces.Num());

	int32 RestStepIndex = INDEX_NONE;
	for (int32 StepIndex = 0; StepIndex < PlayingSteps.Num(); ++StepIndex)
	{
		const TArray<FName>* Names = PlayingSteps[StepIndex]->GetResultNames();
		if (Names == nullptr)
		{
			continue;
		}
		if (Names->IsEmpty())
		{
			RestStepIndex = RestStepIndex == INDEX_NONE ? StepIndex : RestStepIndex;
			continue;
		}
		for (int32 PieceIndex = 0; PieceIndex < Pieces.Num(); ++PieceIndex)
		{
			if (StepIndexByPiece[PieceIndex] == INDEX_NONE && Names->Contains(Results.GetRecord(Pieces[PieceIndex]).EffectName))
			{
				StepIndexByPiece[PieceIndex] = StepIndex;
			}
		}
	}

	for (int32& StepIndex : StepIndexByPiece)
	{
		StepIndex = StepIndex == INDEX_NONE ? RestStepIndex : StepIndex;
	}
}

TArray<int32> UCombatPresentation::GetClaimedPieces(const UPresentationStep* Step) const
{
	TArray<int32> PieceIndices;
	for (int32 PieceIndex = 0; PieceIndex < StepIndexByPiece.Num(); ++PieceIndex)
	{
		const int32 StepIndex = StepIndexByPiece[PieceIndex];
		if (StepIndex != INDEX_NONE && PlayingSteps[StepIndex] == Step)
		{
			PieceIndices.Add(PieceIndex);
		}
	}
	return PieceIndices;
}

void UCombatPresentation::Advance()
{
	// 이미 Advance 루프 안이면 재귀하지 말고 루프에게 맡긴다.
	if (bIsAdvancing)
	{
		bAdvanceRequested = true;
		return;
	}

	bIsAdvancing = true;

	do
	{
		bAdvanceRequested = false;

		// 직전 스텝의 바인딩을 해제
		if (PlayingSteps.IsValidIndex(CurrentIndex))
		{
			PlayingSteps[CurrentIndex]->OnStepFinishedEvent.Unbind();
		}

		++CurrentIndex;
		if (PlayingSteps.IsValidIndex(CurrentIndex) == false)
		{
			bIsAdvancing = false;
			TryFinish();
			return;
		}

		UPresentationStep* Step = PlayingSteps[CurrentIndex];
		Step->OnStepFinishedEvent.BindUObject(this, &UCombatPresentation::Advance);

		UE_LOG(LogSP, Verbose, TEXT("[SP] Step[%d] 시작: %s"), CurrentIndex, *GetNameSafe(Step));
		Step->Begin(this);
	} while (bAdvanceRequested);

	bIsAdvancing = false;
	OnWaitStartedEvent.ExecuteIfBound(PlayingSteps[CurrentIndex]->GetExpectedSeconds());
}

void UCombatPresentation::NotifyBackgroundWorkFinished()
{
	if (CurrentIndex >= PlayingSteps.Num())
	{
		TryFinish();
	}
}

void UCombatPresentation::TryFinish()
{
	if (bFinished)
	{
		return;
	}

	float ExpectedSeconds = 0.f;
	bool bStillPlaying = false;
	for (const UPresentationStep* Step : PlayingSteps)
	{
		if (Step->HasBackgroundWork())
		{
			bStillPlaying = true;
			ExpectedSeconds = FMath::Max(ExpectedSeconds, Step->GetExpectedSeconds());
		}
	}
	if (bStillPlaying)
	{
		if (bWaitingForBackground == false)
		{
			bWaitingForBackground = true;
			OnWaitStartedEvent.ExecuteIfBound(ExpectedSeconds);
		}
		return;
	}
	bFinished = true;

	// 대본이 비어 있으면 결과만 보여주는 것이 정상이다
	ShowUnclaimedResults(/*bWarn*/ PlayingSteps.Num() > 0);

	UE_LOG(LogSP, Verbose, TEXT("[SP] 대본 종료"));
	OnFinishedEvent.ExecuteIfBound();
}

void UCombatPresentation::Abort()
{
	if (bFinished)
	{
		return;
	}
	bFinished = true;
	OnFinishedEvent.Unbind();
	OnWaitStartedEvent.Unbind();

	const int32 StartedCount = FMath::Min(CurrentIndex + 1, PlayingSteps.Num());
	for (int32 StepIndex = 0; StepIndex < StartedCount; ++StepIndex)
	{
		PlayingSteps[StepIndex]->OnStepFinishedEvent.Unbind();
		PlayingSteps[StepIndex]->Abort();
	}
	ShowUnclaimedResults(/*bWarn*/ false);
}

void UCombatPresentation::ShowUnclaimedResults(bool bWarn)
{
	for (int32 PieceIndex = 0; PieceIndex < Results.GetPieces().Num(); ++PieceIndex)
	{
		const FPresentationResults::FPiece& Piece = Results.GetPieces()[PieceIndex];
		if (Piece.bShown)
		{
			continue;
		}
		// 상태 변화는 아직 화면에 그리는 것이 없어 경고하지 않는다
		if (bWarn && Piece.Amount != 0)
		{
			UE_LOG(LogSP, Warning, TEXT("[SP] 대본이 보여주지 않은 결과 → 끝에 표시 | 출처=%s Effect=%s 양=%d"),
				*GetNameSafe(Payload.SourceAsset), *Results.GetRecord(Piece).EffectName.ToString(), Piece.Amount - Piece.ShownAmount);
		}
		Results.ShowRemaining(PieceIndex, /*bDoHitMontage*/ false);
	}
}

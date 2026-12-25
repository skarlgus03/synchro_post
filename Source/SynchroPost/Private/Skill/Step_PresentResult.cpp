#include "Skill/Step_PresentResult.h"
#include "Skill/CombatPresentation.h"
#include "Unit/SkillComponent.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "SynchroPost.h"

void UStep_PresentResult::Start()
{
	MyPieces = GetPresentation()->GetClaimedPieces(this);
	AssignTracks();

	// 트랙 없음, 또는 트랙이 맡은 조각이 없음(빗나감·전부 면역) → 기다릴 이유 없음
	if (AllTracksDone())
	{
		Complete(/*bWarn*/ Tracks.Num() > 0);
		return;
	}

	USkillComponent* SkillComp = GetCueSource();
	if (SkillComp == nullptr)
	{
		UE_LOG(LogSP, Warning, TEXT("[SP] 결과 표시: 큐를 받을 연출 주체 없음 → 한 번에 표시"));
		Complete(false);
		return;
	}

	BoundSkillComp = SkillComp;
	CueHandle = SkillComp->OnSkillCueEvent.AddUObject(this, &UStep_PresentResult::HandleSkillCue);

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(TimeoutHandle, this, &UStep_PresentResult::HandleTimeout, MaxWaitSeconds, false);
	}
}

void UStep_PresentResult::AssignTracks()
{
	TrackPlays.Reset();
	TrackPlays.SetNum(Tracks.Num());

	const TArray<FPresentationResults::FPiece>& Pieces = GetPresentation()->GetResults().GetPieces();
	for (const int32 PieceIndex : MyPieces)
	{
		const int32 TrackIndex = Tracks.IndexOfByPredicate([&Pieces, PieceIndex](const FResultTrack& Track)
		{
			return Track.HitFilter.IsEmpty() || Pieces[PieceIndex].Tags.HasAny(Track.HitFilter);
		});
		if (TrackIndex != INDEX_NONE)
		{
			TrackPlays[TrackIndex].PieceIndices.Add(PieceIndex);
		}
	}
}

bool UStep_PresentResult::AllTracksDone() const
{
	for (int32 i = 0; i < Tracks.Num(); ++i)
	{
		if (TrackPlays[i].PieceIndices.Num() > 0 && TrackPlays[i].Received < Tracks[i].CueCount)
		{
			return false;
		}
	}
	return true;
}

void UStep_PresentResult::HandleSkillCue(FGameplayTag CueTag)
{
	if (IsFinished())
	{
		return;
	}

	for (int32 i = 0; i < Tracks.Num(); ++i)
	{
		const FResultTrack& Track = Tracks[i];
		FTrackPlay& TrackPlay = TrackPlays[i];
		if (CueTag.MatchesTagExact(Track.CueTag) == false || TrackPlay.Received >= Track.CueCount)
		{
			continue;   // 다른 트랙의 큐, 또는 이미 다 받은 트랙 (남는 큐는 무시)
		}

		for (const int32 PieceIndex : TrackPlay.PieceIndices)
		{
			GetPresentation()->GetResults().ShowPart(PieceIndex, TrackPlay.Received, Track.CueCount, bPlayHitMontage);
		}
		++TrackPlay.Received;
	}

	if (AllTracksDone())
	{
		Complete(/*bWarn*/ true);
	}
}

void UStep_PresentResult::HandleTimeout()
{
	if (IsFinished())
	{
		return;
	}
	UE_LOG(LogSP, Warning, TEXT("[SP] 결과 표시: %.1f초 안에 큐가 다 오지 않음 → 남은 토막 몰아서 표시"), MaxWaitSeconds);
	Complete(true);
}

void UStep_PresentResult::Complete(bool bWarn)
{
	Unbind();

	FPresentationResults& Results = GetPresentation()->GetResults();
	for (const int32 PieceIndex : MyPieces)
	{
		const FPresentationResults::FPiece& Piece = Results.GetPieces()[PieceIndex];
		if (bWarn && Piece.bShown == false && Piece.Amount != 0)
		{
			UE_LOG(LogSP, Warning, TEXT("[SP] 결과 표시: 표시 안 된 조각 %d (%s) → 몰아서 표시. 트랙 필터·큐 확인"),
				Piece.Amount - Piece.ShownAmount, *Piece.Tags.ToStringSimple());
		}
		Results.ShowRemaining(PieceIndex, bPlayHitMontage);
	}
	Finish();
}

void UStep_PresentResult::Unbind()
{
	if (USkillComponent* SkillComp = BoundSkillComp.Get())
	{
		SkillComp->OnSkillCueEvent.Remove(CueHandle);
	}
	CueHandle.Reset();
	BoundSkillComp.Reset();

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(TimeoutHandle);
	}
}

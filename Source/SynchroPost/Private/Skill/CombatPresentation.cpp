#include "Skill/CombatPresentation.h"
#include "SynchroPost.h"

void UCombatPresentation::Play(const FPresentationContext& InCtx)
{
	UE_LOG(LogSP, Verbose, TEXT("[SP] 2. Presentation::Play (Steps=%d)"), Steps.Num());


	Ctx = InCtx;
	CurrentIndex = INDEX_NONE;
	bFinished = false;
	bIsAdvancing = false;
	bAdvanceRequested = false;

	Advance();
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
		if (Steps.IsValidIndex(CurrentIndex) && Steps[CurrentIndex])
		{
			Steps[CurrentIndex]->OnStepFinishedEvent.Unbind();
		}

		// 인덱스를 1더하고 다음 유효 스텝 찾기 (에디터에서 비워둔 슬롯은 건너뜀)
		do
		{
			++CurrentIndex;
		} while (Steps.IsValidIndex(CurrentIndex) && Steps[CurrentIndex] == nullptr);

		// 대본 배열을 전부 소진했으면, 연출을 종료함.
		if (Steps.IsValidIndex(CurrentIndex) == false)
		{
			bIsAdvancing = false;
			FinishPresentation();
			return;
		}

		UPresentationStep* Step = Steps[CurrentIndex];
		Step->OnStepFinishedEvent.BindUObject(this, &UCombatPresentation::Advance);

		UE_LOG(LogSP, Verbose, TEXT("[SP] 3. Step[%d] 시작: %s"), CurrentIndex, *GetNameSafe(Step));
		Step->Start(Ctx);
	} while (bAdvanceRequested);

	bIsAdvancing = false;
}

void UCombatPresentation::Abort()
{
	// 현재 스탭이 있으면 Abort()를 호출하고 바인딩 해제
	if (Steps.IsValidIndex(CurrentIndex) && Steps[CurrentIndex])
	{
		Steps[CurrentIndex]->OnStepFinishedEvent.Unbind();
		Steps[CurrentIndex]->Abort();
	}
	// 연출을 종료함. CurrentIndex를 Steps.Num()으로 설정하면 Advance()가 더 이상 진행되지 않는다.
	CurrentIndex = Steps.Num();
	FinishPresentation();
}

void UCombatPresentation::FinishPresentation()
{
	if (bFinished)
	{
		return;
	}
	UE_LOG(LogSP, Verbose, TEXT("[SP] 4. Presentation 종료"));

	bFinished = true;
	OnFinishedEvent.ExecuteIfBound();
}
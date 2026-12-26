#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "Skill/PresentationResults.h"
#include "Skill/PresentationStep.h"
#include "CombatPresentation.generated.h"

/**
 * 연출 한 번의 재생. 스킬·상태이상·설치물이 같이 쓴다.
 * Step 배열을 위에서부터 하나씩 실행하고, 전부 끝나면 OnFinished를 알린다.
 * 결과(피해·상태)를 어느 Step이 보여줄지 시작할 때 나누고, 끝날 때 남은 것이 없게 한다.
 *
 * DA에는 Step 목록만 있고(FCombatEffectSet::PresentationSteps) 이 객체는 재생할 때마다 새로 만든다.
 * 월드는 Outer로 찾으므로 월드가 있는 객체(이벤트 큐) 아래에 만든다.
 */
UCLASS()
class SYNCHROPOST_API UCombatPresentation : public UObject
{
	GENERATED_BODY()

	// ========================================== EVENTS ==========================================
public:
	DECLARE_DELEGATE(FOnPresentationFinished);
	FOnPresentationFinished OnFinishedEvent;

	// 바로 끝나지 않는 Step을 시작했거나 남은 투사체를 기다리기 시작했을 때. 시간 제한을 다시 센다
	DECLARE_DELEGATE_OneParam(FOnWaitStarted, float /*ExpectedSeconds*/);
	FOnWaitStarted OnWaitStartedEvent;

	// ========================================= FUNCTIONS ========================================
public:
	// DA의 Step은 모두가 공유하는 템플릿이라 복제해서 넣는다. Play 전에 부른다
	void CopyStepsFrom(const TArray<TObjectPtr<UPresentationStep>>& Templates);

	void Play(const FEffectEventPayload& InPayload);

	// 연출 중단(타임아웃). 실행한 Step을 전부 정리하고 남은 결과를 한꺼번에 보여준다. 완료는 알리지 않는다
	void Abort();

	const FEffectEventPayload& GetPayload() const { return Payload; }
	FPresentationResults& GetResults() { return Results; }

	// 이 Step이 맡은 결과 (Results의 조각 번호)
	TArray<int32> GetClaimedPieces(const UPresentationStep* Step) const;

	// 끝난 뒤에도 남아 있던 Step의 일(기다리지 않는 투사체)이 끝났을 때 그 Step이 부른다
	void NotifyBackgroundWorkFinished();

private:
	// 분기를 고른 갈래로 바꿔 넣으며 실행할 Step을 모은다
	void CollectPlayingSteps(const TArray<TObjectPtr<UPresentationStep>>& InSteps);
	void ClaimResults();
	void Advance();
	void TryFinish();
	void ShowUnclaimedResults(bool bWarn);

	// ======================================== PROPERTIES ========================================
public:
	UPROPERTY(Transient)
	TArray<TObjectPtr<UPresentationStep>> Steps;

private:
	UPROPERTY(Transient)
	FEffectEventPayload Payload;

	// 이번에 실제로 실행할 Step (분기는 고른 갈래로 펼친 뒤)
	UPROPERTY(Transient)
	TArray<TObjectPtr<UPresentationStep>> PlayingSteps;

	FPresentationResults Results;

	// 조각마다 맡은 Step (PlayingSteps 인덱스). 아무도 안 맡았으면 INDEX_NONE
	TArray<int32> StepIndexByPiece;

	int32 CurrentIndex = INDEX_NONE;

	// Step이 Start() 안에서 즉시 Finish()를 부르면 Advance()가 재귀한다.
	// 스텝이 많으면 스택이 깊어지므로 루프로 평탄화하기 위한 플래그.
	bool bIsAdvancing = false;
	bool bAdvanceRequested = false;
	bool bFinished = false;
	bool bWaitingForBackground = false;
};

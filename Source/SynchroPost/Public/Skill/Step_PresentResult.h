#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "Skill/PresentationStep.h"
#include "Step_PresentResult.generated.h"

class USkillComponent;

/* 큐 한 줄기: 이 큐가 올 때마다, 맡은 피해 조각들을 한 토막씩 보여준다 */
USTRUCT()
struct FResultTrack
{
	GENERATED_BODY()

	// 이 태그와 정확히 같은 큐만 받는다
	UPROPERTY(EditAnywhere, Category = "Track", meta = (Categories = "Skill.Cue"))
	FGameplayTag CueTag;

	// 맡은 조각 하나를 몇 토막으로 나누나 = 이 큐가 몇번 오는가
	UPROPERTY(EditAnywhere, Category = "Track", meta = (ClampMin = "1"))
	int32 CueCount = 1;

	// 맡을 조각의 태그  (예: Trait.DamageType.Fire).
	// 비우면 남은 조각 전부. 위 트랙부터 가져감.
	UPROPERTY(EditAnywhere, Category = "Track")
	FGameplayTagContainer HitFilter;
};


/*
* 서버 결과를 화면에 표시한다 (체력바/ 숫자/ 피격반응). 표시 단위는 피해 조각
* 트랙이 없으면 맡은 결과를 즉시 표시하고 끝
* 트랙이 있으면 큐에 맞춰 나눠 표시하고, 모든 트랙이 끝나면 끝난다.
* 큐가 덜 와도 MaxWaitSeconds가 지나면 남은 토막을 몰아서 표시함
*/
UCLASS(DisplayName = "결과 표시")
class SYNCHROPOST_API UStep_PresentResult : public UPresentationStep
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	virtual void Abort() override { Unbind(); }
	virtual float GetExpectedSeconds() const override { return MaxWaitSeconds; }
	virtual const TArray<FName>* GetResultNames() const override { return &EffectNames; }

protected:
	virtual void Start() override;

private:
	struct FTrackPlay
	{
		TArray<int32> PieceIndices;
		int32 Received = 0;
	};

	// 맡은 조각을 트랙에 나눈다. 위 트랙부터 필터가 맞는 걸 가져가고, 아무도 안 가져간 조각은 끝날 때 몰아서 표시한다
	void AssignTracks();
	bool AllTracksDone() const;

	void HandleSkillCue(FGameplayTag CueTag);
	void HandleTimeout();

	// 남은 것을 보여주고 다음 Step으로. bWarn = 트랙이 못 가져간 조각을 경고한다
	void Complete(bool bWarn);
	void Unbind();

	// ======================================== PROPERTIES ========================================
public:
	// 보여줄 Effect 줄의 이름. 비우면 다른 Step이 맡지 않은 나머지 전부
	UPROPERTY(EditAnywhere, Category = "Result")
	TArray<FName> EffectNames;

	UPROPERTY(EditAnywhere, Category = "Result")
	TArray<FResultTrack> Tracks;

	// 피해를 보여줄 때 맞은 유닛의 피격 모션도 튼다. 독 피해처럼 맞는 순간이 없으면 끈다
	UPROPERTY(EditAnywhere, Category = "Result")
	bool bPlayHitMontage = true;

	// 큐가 다 안 와도 이 시간 지나면 남은 토막을 몰아서 표시하고 끝낸다 최소 0.1초. 
	UPROPERTY(EditAnywhere, Category = "Result", meta = (ClampMin = "0.1"))
	float MaxWaitSeconds = 5.f;

private:
	TArray<int32> MyPieces;
	TArray<FTrackPlay> TrackPlays;

	FDelegateHandle CueHandle;
	TWeakObjectPtr<USkillComponent> BoundSkillComp;
	FTimerHandle TimeoutHandle;
};

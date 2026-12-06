
#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "NodeSelectionWidget.generated.h"

class UHorizontalBox;
class UNodeButtonWidget;
class UTextBlock;
class UPlayerMarkerWidget;


UCLASS()
class SYNCHROPOST_API UNodeSelectionWidget : public UUserWidget
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	UFUNCTION(BlueprintCallable, Category = "Node Selection")
	void RefreshNodeButtons();

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	UFUNCTION()
	void HandleNodeSelected(int32 NodeIndex);

private:
	// 버튼은 그대로 두고 잠금 안내만 상태에 맞춤
	void RefreshVoteState();

	UFUNCTION()
	void HandlePlayerProgressChanged();

	void StartReveal();
	void StopReveal();
	void HandleRevealStep();
	void ShowRevealResult();

	// 결과의 표 순서대로 노드 밑 마커를 모은다
	void CollectRevealMarkers();
	void SetBallotHighlight(int32 BallotIndex, bool bHighlighted, bool bFinal);
	FText GetBallotOwnerName(int32 BallotIndex) const;

	// ======================================== PROPERTIES ========================================
protected:
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UHorizontalBox> HorizontalBox_NodeButtons;

	UPROPERTY(EditDefaultsOnly, Category = "Node Selection")
	TSubclassOf<UNodeButtonWidget> NodeButtonWidgetClass;

	// (선택) 투표 상태 안내. BP에 없으면 무시됨
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<class UTextBlock> TextBlock_Waiting;

	// (선택) 룰렛 중 "○○의 표", 끝나면 "○○의 선택!"
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> TextBlock_Reveal;

	// 룰렛이 VoteRevealDuration 중 몇 %를 쓰는가 (나머지는 결과 표시. 네트워크 지연 여유)
	UPROPERTY(EditDefaultsOnly, Category = "Node Selection|Reveal", meta = (ClampMin = "0.1", ClampMax = "0.95"))
	float RevealSpinRatio = 0.7f;

	// 강조가 몇 번 옮겨 다니는가 (마지막 = 당첨 표)
	UPROPERTY(EditDefaultsOnly, Category = "Node Selection|Reveal", meta = (ClampMin = "2"))
	int32 RevealStepCount = 14;

	// 한 번 옮길 때마다 간격이 몇 배로 늘어나는가 (1이면 일정)
	UPROPERTY(EditDefaultsOnly, Category = "Node Selection|Reveal", meta = (ClampMin = "1.0"))
	float RevealIntervalGrowth = 1.15f;

private:
	// 이 기기에서 룰렛을 시작했(거나 건너뛴) 추첨의 스테이지 번호
	int32 RevealedSerial = 0;

	TArray<TWeakObjectPtr<UPlayerMarkerWidget>> RevealMarkers;
	int32 RevealCurrent = INDEX_NONE;
	int32 RevealStepsLeft = 0;
	float RevealInterval = 0.f;
	FTimerHandle RevealTimerHandle;
};

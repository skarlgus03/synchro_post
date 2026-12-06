#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Types/SPGameFlowStructure.h"
#include "NodeButtonWidget.generated.h"

class UButton;
class ASPPlayerState;
class UPanelWidget;
class UPlayerMarkerWidget;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnNodeButtonClicked, int32, NodeIndex);

UCLASS()
class SYNCHROPOST_API UNodeButtonWidget : public UUserWidget
{
	GENERATED_BODY()

	// ========================================== EVENTS ==========================================
public:
	UPROPERTY(BlueprintAssignable)
	FOnNodeButtonClicked OnNodeSelectedEvent;

	// ========================================= FUNCTIONS ========================================
public:
	void SetNodeChoice(const FNodeChoice& InChoice);

	int32 GetNodeIndex() const { return NodeChoice.NodeIndex; }

	// 이 노드에 투표한 사람들. 밑의 마커를 그 수만큼 맞춤.
	void SetVoters(const TArray<const ASPPlayerState*>& Voters, bool bIsMyVote);

	// 이 노드 밑 Index번째 투표자 마커 (SetVoters에 넘긴 순서). 없으면 nullptr
	UPlayerMarkerWidget* GetVoterMarker(int32 Index) const;

protected:
	virtual void NativeOnInitialized() override;

	// BP에서 버튼 글자/아이콘을 갱신함
	UFUNCTION(BlueprintImplementableEvent, Category = "Node Selection")
	void BP_OnNodeChoiceSet(const FNodeChoice& Choice);

	UFUNCTION()
	void HandleClicked();

	UFUNCTION(BlueprintImplementableEvent, Category = "Node Selection")
	void BP_OnVoteStateSet(int32 VoteCount, bool bIsMyVote);

	// ======================================== PROPERTIES ========================================
protected:
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> Button_Node;

	// 노드 밑 투표자 마커를 담는 상자임.
	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UPanelWidget> Panel_Voters;

	UPROPERTY(EditDefaultsOnly, Category = "Node Selection")
	TSubclassOf<UPlayerMarkerWidget> VoterMarkerClass;

private:
	FNodeChoice NodeChoice;

	int32 ShownVoteCount = INDEX_NONE;
	bool bShownIsMyVote = false;
};

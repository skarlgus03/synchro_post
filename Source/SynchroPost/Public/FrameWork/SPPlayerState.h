
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerState.h"
#include "Types/SPGameFlowStructure.h"
#include "SPPlayerState.generated.h"


UCLASS()
class SYNCHROPOST_API ASPPlayerState : public APlayerState
{
	GENERATED_BODY()

public:

	ASPPlayerState();

	void BeginPlay() override;

	virtual void OnRep_PlayerName() override;

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// 이 플레이어가 준비한 스테이지 번호. 현재 StageSerial과 같아야 준비 완료로 간주. 0 = 준비 안함
	int32 GetReadyStageSerial() const { return ReadyStageSerial; }

	// 이 플레이어가 보상 단계를 끝낸 스테이지 번호
	int32 GetRewardDoneSerial() const { return RewardDoneSerial; }

	// 이번 노드 선택의 내 표 (유효 여부는 RunProgressComponent::GetVoteNode)
	const FNodeVote& GetNodeVote() const { return NodeVote; }

	// 서버 전용
	void SetNodeVote(int32 StageSerial, int32 NodeIndex);


	// 서버 전용
	void SetReadyStageSerial(int32 NewSerial);

	void SetRewardDoneSerial(int32 NewSerial);
protected:

	UPROPERTY(ReplicatedUsing = OnRep_ReadyStageSerial)
	int32 ReadyStageSerial = 0;

	UPROPERTY(ReplicatedUsing = OnRep_RewardDoneSerial)
	int32 RewardDoneSerial = 0;

	UFUNCTION()
	void OnRep_ReadyStageSerial();

	UFUNCTION()
	void OnRep_RewardDoneSerial();

	UPROPERTY(ReplicatedUsing = OnRep_NodeVote)
	FNodeVote NodeVote;

	UFUNCTION()
	void OnRep_NodeVote();
};
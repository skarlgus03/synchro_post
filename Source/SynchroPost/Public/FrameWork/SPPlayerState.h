
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerState.h"
#include "Types/SPGameFlowStructure.h"
#include "SPPlayerState.generated.h"


UCLASS()
class SYNCHROPOST_API ASPPlayerState : public APlayerState
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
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
	void S_SetNodeVote(int32 StageSerial, int32 NodeIndex);

	/*
	* 플레이어 순번, 색상 관련 함수들
	*/

	int32 GetPlayerNumber() const { return PlayerNumber; }

	// PlayerNumber에 따라 색상을 돌려줌. 색상은 SynchroPostSettings 에 있음.
	UFUNCTION(BlueprintPure, Category = "Player")
	FLinearColor GetPlayerColor() const;

	void S_SetPlayerNumber(int32 NewNumber); // 서버 전용

	// 서버 전용
	void S_SetReadyStageSerial(int32 NewSerial);

	void S_SetRewardDoneSerial(int32 NewSerial);

protected:
	// 재접속 복원용. 엔진은 나갈 때 이 PS를 복제해 보관하고(AddInactivePlayer → Duplicate),
	// 같은 사람이 돌아오면 그 복제본을 되살린다(FindInactivePlayer). 여기서 복사한 값만 살아남는다.
	virtual void CopyProperties(APlayerState* PlayerState) override;

	UFUNCTION()
	void OnRep_ReadyStageSerial();

	UFUNCTION()
	void OnRep_RewardDoneSerial();

	UFUNCTION()
	void OnRep_NodeVote();

	UFUNCTION()
	void OnRep_PlayerNumber();

	// ======================================== PROPERTIES ========================================
protected:
	UPROPERTY(ReplicatedUsing = OnRep_ReadyStageSerial)
	int32 ReadyStageSerial = 0;

	UPROPERTY(ReplicatedUsing = OnRep_RewardDoneSerial)
	int32 RewardDoneSerial = 0;

	UPROPERTY(ReplicatedUsing = OnRep_NodeVote)
	FNodeVote NodeVote;

	/*
	* 플레이어가 몇 번째 플레이어인지 나타내는 번호.
	* 0부터 시작함. 서버에 접속 시 비어있는 가장 작은 번호를 준다.
	* 화면 표시는 +1
	* 1P ... 2P... 3P .. 방식임
	*/
	UPROPERTY(ReplicatedUsing = OnRep_PlayerNumber)
	int32 PlayerNumber = INDEX_NONE;
};

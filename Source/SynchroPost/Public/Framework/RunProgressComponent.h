#pragma once

#include "CoreMinimal.h"
#include "Types/SPGameFlowStructure.h"
#include "Components/ActorComponent.h"
#include "RunProgressComponent.generated.h"

class UFloorDataAsset;
class ULevelStreamingDynamic;
class ULevel;
class ASPPlayerController;
class AUnit;
class ASPPlayerState;
class UItemDataAsset;
struct FTile;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnRunPhaseChanged, ERunPhase, NewPhase);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLocalDeployReadyChanged, bool, bCanReady);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnPlayerProgressChanged);


UCLASS()
class SYNCHROPOST_API URunProgressComponent : public UActorComponent
{
	GENERATED_BODY()

#if WITH_DEV_AUTOMATION_TESTS
	// 테스트 월드에서 서브레벨 스트리밍 없이 로딩 완료 시점을 재현한다.
	friend class FFreeDeployTest;
#endif

	// ========================================== EVENTS ==========================================
public:
	// 단계가 바뀔 때 (서버: S_SetRunPhase, 클라: OnRep). 모든 기기에서 한 번씩 불린다
	UPROPERTY(BlueprintAssignable)
	FOnRunPhaseChanged OnRunPhaseChangedEvent;

	UPROPERTY(BlueprintAssignable)
	FOnLocalDeployReadyChanged OnLocalDeployReadyChangedEvent;

	// 플레이어별 진행상태가 바뀔 때 (준비 변경, 입장/퇴장, 새 스테이지)
	UPROPERTY(BlueprintAssignable)
	FOnPlayerProgressChanged OnPlayerProgressChangedEvent;

	// ========================================= FUNCTIONS ========================================
public:
	URunProgressComponent();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// 플레이어별 진행상태가 바뀌었음을 알린다
	void NotifyPlayerProgressChanged();

	// Run Progress
	
	// FloorDA 를 기반으로 노드 그래프를 절차 생성한다.
	void S_GenerateFloor(UFloorDataAsset* Floor);

	// 현재 노드에 진입한다. 
	void S_EnterNode(int32 NodeIndex);

	// 현재 스테이지의 예산을 계산한다.
	int32 CalculateEncounterBudget(EStageType Type) const;

	// 이 플레이어가 준비 버튼을 누를 수 있는가? (레벨 로딩 완료, 참가유닛 전원 도착)
	bool CanLocalPlayerReady() const { return bLocalCanReady; }

	// 서버 전용. 조립이 끝난 스테이지의 참가자를 등록하고, 이미 전원 준비면 바로 시작
	void S_SetStageParticipants(const TArray<AUnit*>& Participants);

	// 서버 전용. 플레이어의 준비/취소 요청을 검증하고 반영
	void S_RequestSetReady(const APlayerController* Requester, int32 StageSerial, bool bReady);

	// 배치 미리보기와 서버가 같은 참가자·담당자·점유 규칙을 사용한다.
	bool CanDeployUnit(const APlayerController* Requester, int32 StageSerial, const AUnit* Unit) const;
	static bool IsDeployTile(const FTile& Tile);
	void S_RequestPlaceUnit(const APlayerController* Requester, int32 StageSerial, AUnit* Unit, const FIntPoint& Coord);

	// 서버 전용. 조립 완료 + 접속 중인 전원 준비면 전투 시작 (준비 변경, 조립 완료, 플레이어 퇴장 때 호출)
	void S_TryStartCombat();

	const TArray<TObjectPtr<AUnit>>& GetStageParticipants() const { return StageParticipants; }

	// 이 기기에서 이번 스테이지의 전투 연출이 마지막 장면(전투 종료)까지 재생됐는가
	bool IsCombatEndPresentedLocally() const { return StageLoadSerial > 0 && LocallyPresentedCombatEndSerial == StageLoadSerial; }

	// 연출 큐가 전투 종료 이벤트를 처리했을 때 (모든 기기, 로컬)
	void MarkCombatEndPresented(int32 StageSerial);

	/*
		----- 보상 (결정 0030) -----
	*/

	// 공개 중인 보상을 그 슬롯으로 받겠다는 요청. 스테이지 번호 → 단계 → 공개 순번 → 슬롯 담당자를 검사하고,
	// 지급에 성공한 뒤에만 순번을 넘긴다. 거부하면 요청자에게 Client_RewardClaimRejected를 보낸다
	void S_RequestClaimReward(ASPPlayerController* Requester, int32 StageSerial, int32 RevealIndex, int32 UnitSlotIndex);

	// 이번 스테이지 보상을 다 나눠 줬나 (서버, 클라 공통). 모두에게 같은 값이다
	bool IsRewardFinished() const;

	// StageSerial이 현재 번호와 같을 때만 유효
	const FRewardReveal& GetRewardReveal() const { return RewardReveal; }

	// 이 플레이어가 이번 스테이지 준비를 마쳤나 (서버, 클라 공통)
	bool IsPlayerReady(const ASPPlayerState* PS) const;

	// 이 플레이어가 어떤 행동을 하고 있는가. (이 기기 화면 기준)
	EPlayerActivity GetPlayerActivity(const ASPPlayerState* PS) const;

	// 이 기기에서 현재 RunPhase를 반환한다. (UI 전용)
	ERunPhase GetDisplayPhase() const;

	/*
		----- 투표용 -----	
	*/

	// 서버 전용. 노드 투표 요청을 검증하고 반영 (다시 보내면 표 바꾸기)
	void S_RequestVote(const APlayerController* Requester, int32 StageSerial, int32 NodeIndex);

	// 서버 전용. 접속 중 전원이 투표했으면 추첨한다 (투표, 플레이어 목록 변경 때 호출)
	void S_TryResolveVote();

	// 이 플레이어의 이번 스테이지 표. 없으면 INDEX_NONE (서버·클라 공통)
	int32 GetVotedNode(const ASPPlayerState* PS) const;

	// 이번 스테이지 추첨이 끝났나
	bool IsVoteResolved() const { return StageLoadSerial > 0 && VoteResult.StageSerial == StageLoadSerial; }

	const FNodeVoteResult& GetVoteResult() const { return VoteResult; }

	// ---- Debug ----

	// 디버그용으로 현재 층의 노드 그래프를 출력한다.
	UFUNCTION(BlueprintCallable, Category = "Run Progress|Debug")
	void DebugPrintFloor() const;

	// 디버그용으로 현재 층의 노드 그래프들을 검증한다.
	UFUNCTION(BlueprintCallable, Category = "Run Progress|Debug")
	void ValidateFloorGraph() const;

	// ---- Getters / Setters ----

	// WorldContext를 기반으로 URunProgressComponent를 반환한다. 없으면 nullptr 반환 
	static URunProgressComponent* Get(const UObject* WorldContext);

	ERunPhase GetRunPhase() const { return RunPhase; }
	
	// 서버에서만 호출. 클라에서는 OnRep_RunPhase()로 RunPhase를 갱신한다.
	void S_SetRunPhase(ERunPhase NewPhase);

	// 서버 전용. 런을 끝낸다 (패배, 또는 다음 노드가 없는 노드에서 승리)
	void S_EndRun(ECombatResult Result);

	// 런이 어떻게 끝났나. RunEnd 단계에서만 의미 있다
	ECombatResult GetRunResult() const { return RunResult; }

	// 현재 스테이지 서브레벨을 반환한다. 없으면 nullptr 반환
	ULevel* GetCurrentStageLevel() const;

	// 현재 노드에서 이동 가능한 노드들의 인덱스를 반환한다.
	UFUNCTION(BlueprintCallable, Category = "Run Progress")
	TArray<int32> GetReachableNodeIndices() const;

	// 스테이지 서브레벨 번호. 인스턴스 이름에 쓴다 (서버와 클라가 같은 이름이어야 레벨 속 액터가 복제로 짝지어진다)
	int32 GetStageLoadSerial() const { return StageLoadSerial; }

	const TArray<FNodeChoice>& GetReachableNodes() const { return ReachableNodes; }

protected:
	virtual void BeginPlay() override;

private:
	UFUNCTION()
	void OnRep_RunPhase();

	UFUNCTION()
	void OnRep_StageLoadSerial();

	UFUNCTION()
	void OnRep_StageParticipants();

	UFUNCTION()
	void OnRep_VoteResult();

	UFUNCTION()
	void OnRep_RewardReveal();

	// 노드 선택 단계로 넘어갈 때 현재 노드 종류의 보상 목록에서 아이템을 뽑아 대기열을 채운다
	void S_BuildRewardQueue();

	// 대기열의 RevealIndex번 아이템을 공개 상태로 맞춘다
	void S_RevealReward(int32 RevealIndex, const FRewardClaim& LastClaim);

	bool AreAllPlayersVoted() const;

	// 서버 전용. 발표 시간이 끝나면 뽑힌 노드로 진입
	void HandleVoteRevealFinished();

	bool AreAllPlayersReady() const;

	// 조건을 다시 계산하고, 바뀌었으면 OnLocalDeployReadyChanged를 호출한다
	void RefreshLocalDeployReady();

	// 층/레인 격자 노드 생성 + 인접 층 끼리 간선 연결
	TArray<FStageNode> GenerateTopology(const FFloorGenerationConfig& Config);
	
	// 특정 층 강제 타입 지정	(보스, 이벤트 등) + 나머지 가중치 랜덤 배정
	void AssignStageTypes(TArray<FStageNode>& Nodes, const FFloorGenerationConfig& Config);

	// Combat/Elite 노드의 실제 스폰 결과 확정
	void ResolveEncounter(FStageNode& Node, UFloorDataAsset* Floor);

	// Boss 노드 별도 처리
	void ResolveBossEncounter(FStageNode& BossNode, UFloorDataAsset* Floor);

	// 전투 스테이지가 아닌 노드의 스테이지 데이터 확정
	void ResolveNonCombatStageData(FStageNode& Node, UFloorDataAsset* Floor);

	// 스테이지의 종류를 랜덤으로 결정한다
	EStageType RollRandomStageType(const FFloorGenerationConfig& Config);

	// 가중치에 따라 전투 스테이지가 아닌곳을 랜덤으로 결정한다
	EStageType PickWeightedNonCombatType(const TMap<EStageType, float>& Weights);

	// 스폰 테이블을 기반으로 예산이 소진될 때까지 유닛을 랜덤으로 뽑는다.
	TArray<FEnemySpawnInfo> RollSpawnTableUntilBudgetSpent(const TMap<TObjectPtr<UUnitDataAsset>, int32>& SpawnList, int32 Budget);

	UFUNCTION()
	void HandleStageLevelShown();

	void StreamInStageLevel(const TSoftObjectPtr<UWorld>& LevelAsset, int32 Serial);

	UFUNCTION()
	void HandlePlayerListChanged();

	// ======================================== PROPERTIES ========================================
public:
	UPROPERTY()
	int32 CurrentFloorIndex = 0;

	UPROPERTY()
	TObjectPtr<UFloorDataAsset> CurrentFloor;

	// 절차 생성된 노드 그래프를 저장하는 배열
	UPROPERTY()
	TArray<FStageNode> ResolvedNodeGraph;

	UPROPERTY()
	int32 CurrentNodeIndex = 0;

	UPROPERTY()
	EGameDifficulty CurrentDifficulty = EGameDifficulty::Normal;

private:
	// 현재 스트리밍중인 스테이지 서브레벨
	UPROPERTY()
	TObjectPtr<ULevelStreamingDynamic> CurrentStageLevel;

	// 현재 RunPhase. 복제됨. 서버만 S_SetRunPhase()로 바꿈 클라는 OnRep_RunPhase() 호출
	UPROPERTY(ReplicatedUsing = OnRep_RunPhase)
	ERunPhase RunPhase = ERunPhase::None;

	// 런 결과. S_EndRun이 RunPhase보다 먼저 쓴다 (같은 컴포넌트라 같은 번들로 도착)
	UPROPERTY(Replicated)
	ECombatResult RunResult = ECombatResult::Defeat;

	// 서버가 스테이지를 불러올 때마다 1씩 올림.
	UPROPERTY(ReplicatedUsing = OnRep_StageLoadSerial)
	int32 StageLoadSerial = 0;

	// 현재 스테이지 레벨 (클라이언트가 OnRep으로 불러올 때 사용)
	UPROPERTY(Replicated)
	TSoftObjectPtr<UWorld> StageLevel;

	// 이 기기가 마지막으로 불러온 스테이지 번호 (복제 안 함)
	int32 LocallyLoadedSerial = 0;

	// NodeSelect 단계에서만 채워진다. 갈 수 있는 노드들의 정보 배열
	UPROPERTY(Replicated)
	TArray<FNodeChoice> ReachableNodes;

	// 이번 스테이지 참가 유닛. 클라가 "유닛이 다 도착했나"를 확인하는 데 쓴다 
	UPROPERTY(ReplicatedUsing = OnRep_StageParticipants)
	TArray<TObjectPtr<AUnit>> StageParticipants;

	// 서버 전용. 이번 스테이지 조립이 끝났는가
	bool bStageAssembled = false;

	UPROPERTY(ReplicatedUsing = OnRep_VoteResult)
	FNodeVoteResult VoteResult;

	FTimerHandle VoteRevealTimerHandle;

	// 이번 스테이지 보상 대기열. 서버만 안다 (하나씩 공개 → 다음 아이템은 복제하지 않는다)
	UPROPERTY()
	TArray<TObjectPtr<UItemDataAsset>> PendingRewardItems;

	UPROPERTY(ReplicatedUsing = OnRep_RewardReveal)
	FRewardReveal RewardReveal;

	// 이 기기에서 화면에 뜬 스테이지 번호
	int32 LocallyShownSerial = 0;

	// 마지막으로 판정한 준비 가능 여부
	bool bLocalCanReady = false;

	// 이 기기에서 전투 종료 연출까지 끝난 스테이지 번호 (복제 안 함)
	int32 LocallyPresentedCombatEndSerial = 0;
};

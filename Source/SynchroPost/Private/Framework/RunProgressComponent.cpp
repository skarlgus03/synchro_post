
#include "Framework/RunProgressComponent.h"
#include "Framework/GridManager.h"
#include "Grid/GridStateComponent.h"
#include "GameFlow/FloorDataAsset.h"
#include "GameFlow/SpawnTableDataAsset.h"
#include "GameFlow/RewardTableDataAsset.h"
#include "Item/ItemDataAsset.h"
#include "Slot/UnitSlot.h"
#include "Slot/UnitSlotComponent.h"
#include "Framework/SynchroPostSettings.h"
#include "GameFlow/StageDataAsset.h"
#include "Engine/LevelStreamingDynamic.h"
#include "Framework/StageGameMode.h"
#include "Framework/SPPlayerController.h"
#include "Framework/SPGameState.h"
#include "Net/UnrealNetwork.h"
#include "SynchroPost.h"
#include "Unit/Unit.h"
#include "Framework/SPPlayerState.h"
#include "Framework/TurnManager.h"
#include "GameFramework/GameStateBase.h"


URunProgressComponent::URunProgressComponent()
{
	SetIsReplicatedByDefault(true);
}

URunProgressComponent* URunProgressComponent::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	const ASPGameState* GS = World ? World->GetGameState<ASPGameState>() : nullptr;
	return GS ? GS->GetRunProgressComponent() : nullptr;
}

void URunProgressComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(URunProgressComponent, RunPhase);
	DOREPLIFETIME(URunProgressComponent, RunResult);
	DOREPLIFETIME(URunProgressComponent, StageLoadSerial);
	DOREPLIFETIME(URunProgressComponent, StageLevel);
	DOREPLIFETIME(URunProgressComponent, ReachableNodes);
	DOREPLIFETIME(URunProgressComponent, StageParticipants);
	DOREPLIFETIME(URunProgressComponent, VoteResult);
	DOREPLIFETIME(URunProgressComponent, RewardReveal);
}

void URunProgressComponent::S_SetRunPhase(ERunPhase NewPhase)
{
	if (GetOwner() == nullptr || GetOwner()->HasAuthority() == false || RunPhase == NewPhase)
	{
		return;
	}

	RunPhase = NewPhase;

	// 노드 선택 단계에서만 갈 수 있는 노드를 보여준다
	ReachableNodes.Reset();
	if (NewPhase == ERunPhase::NodeSelect)
	{
		for (int32 NodeIndex : GetReachableNodeIndices())
		{
			FNodeChoice& Choice = ReachableNodes.AddDefaulted_GetRef();
			Choice.NodeIndex = NodeIndex;
			Choice.StageType = ResolvedNodeGraph[NodeIndex].StageType;
		}

		// 단계 알림보다 먼저 채워서, 알림을 받은 화면이 보상을 바로 읽을 수 있게
		S_BuildRewardQueue();
	}

	// 서버는 직접 호출함
	OnRep_RunPhase();
}

void URunProgressComponent::S_EndRun(ECombatResult Result)
{
	if (GetOwner() == nullptr || GetOwner()->HasAuthority() == false)
	{
		return;
	}
	RunResult = Result;
	S_SetRunPhase(ERunPhase::RunEnd);
}

void URunProgressComponent::S_GenerateFloor(UFloorDataAsset* Floor)
{
	if (Floor == nullptr)
	{
		UE_LOG(LogSP, Warning, TEXT("S_GenerateFloor: Floor is null"));
		return;
	}

	ResolvedNodeGraph.Empty();
	CurrentFloor = Floor;

	// 노드 껍데기 + 연결관계 생성
	ResolvedNodeGraph = GenerateTopology(Floor->GenerationConfig);
	
	// 특정 층 강제 타입 지정	(이벤트 등) + 나머지 가중치 랜덤 배정
	AssignStageTypes(ResolvedNodeGraph, Floor->GenerationConfig);

	// Combat/Elite 노드의 실제 스폰 결과 확정
	for (FStageNode& Node : ResolvedNodeGraph)
	{
		if (Node.StageType == EStageType::Combat || Node.StageType == EStageType::Elite)
		{
			ResolveEncounter(Node, Floor);
		}
		else
		{
			ResolveNonCombatStageData(Node, Floor);
		}
	}

	// Boss 노드 별도 생성해서 그래프 끝에 이어붙인다.
	FStageNode BossNode;
	BossNode.StageType = EStageType::Boss;
	BossNode.Depth = Floor->GenerationConfig.StageCount; // 명시적으로 설정 — 마지막 층 다음 단계
	ResolveBossEncounter(BossNode, Floor);

	int32 BossIndex = ResolvedNodeGraph.Add(BossNode);
	for (FStageNode& Node : ResolvedNodeGraph)
	{
		if (Node.Depth == Floor->GenerationConfig.StageCount - 1)
		{
			Node.NextNodeIndices.Add(BossIndex);
		}
	}

	CurrentFloorIndex++;
	CurrentNodeIndex = 0;
}

void URunProgressComponent::S_EnterNode(int32 NodeIndex)
{
	if (GetWorld() == nullptr || GetWorld()->GetAuthGameMode() == nullptr)
	{
		UE_LOG(LogSP, Warning, TEXT("S_EnterNode: Server authority not found (or World is null)"));
		return;
	}

	if (ResolvedNodeGraph.IsValidIndex(NodeIndex) == false)
	{
		UE_LOG(LogSP, Warning, TEXT("S_EnterNode: Wrong NodeIndex(%d), ResolvedNodeGraph.Num()=%d"), NodeIndex, ResolvedNodeGraph.Num());
		return;
	}

	CurrentNodeIndex = NodeIndex;

	const FStageNode& Node = ResolvedNodeGraph[NodeIndex];
	UStageDataAsset* LoadedStageData = Node.StageData.LoadSynchronous();

	if (LoadedStageData == nullptr)
	{
		UE_LOG(LogSP, Warning, TEXT("S_EnterNode: Node[%d](Type=%s) has no StageData"), NodeIndex, *UEnum::GetValueAsString(Node.StageType));
		return;
	}

	if (LoadedStageData->Level.IsNull())
	{
		UE_LOG(LogSP, Warning, TEXT("S_EnterNode: Node[%d]'s StageData(%s) has no Level assigned"), NodeIndex, *LoadedStageData->GetName());
		return;
	}

	// 스테이지 진입 시점에 조립 상태 초기화
	bStageAssembled = false;
	StageParticipants.Reset();

	// 서버에서만 StageLoadSerial을 증가시킴
	++StageLoadSerial;
	StageLevel = LoadedStageData->Level;
	S_SetRunPhase(ERunPhase::Deploy);
	StreamInStageLevel(LoadedStageData->Level, StageLoadSerial);

	if (CurrentStageLevel == nullptr)
	{
		UE_LOG(LogSP, Error, TEXT("S_EnterNode: 서브레벨 스트리밍 시작 실패"));
		return;
	}

	UE_LOG(LogSP, Log, TEXT("S_EnterNode: Node[%d] 진입, 서브레벨 로드 시작"), NodeIndex);

}


int32 URunProgressComponent::CalculateEncounterBudget(EStageType Type) const
{
	const USynchroPostSettings* Settings = GetDefault<USynchroPostSettings>();
	const float DifficultyMultiplier = Settings->DifficultySettings[CurrentDifficulty].BudgetMultiplier;

	int32 BaseBudget = Settings->BaseCombatBudget;
	if (Type == EStageType::Elite)
	{
		BaseBudget = Settings->BaseEliteBudget;
	}
	else if (Type == EStageType::Boss)
	{
		BaseBudget = Settings->BaseBossEscortBudget;
	}

	return (BaseBudget + CurrentFloorIndex * Settings->BudgetPerFloor) * DifficultyMultiplier;
}

void URunProgressComponent::MarkCombatEndPresented(int32 StageSerial)
{
	LocallyPresentedCombatEndSerial = StageSerial;
	UE_LOG(LogSP, Log, TEXT("[RunProgress] 전투 연출 끝 Stage=%d (%s)"), StageSerial,
		GetOwner() && GetOwner()->HasAuthority() ? TEXT("Server") : TEXT("Client"));

	// 내 화면 상태가 바뀌었다 → 창들이 다시 계산하게
	NotifyPlayerProgressChanged();
}

bool URunProgressComponent::IsRewardFinished() const
{
	return StageLoadSerial > 0
		&& RewardReveal.StageSerial == StageLoadSerial
		&& RewardReveal.RevealIndex >= RewardReveal.TotalCount;
}

bool URunProgressComponent::IsPlayerReady(const ASPPlayerState* PS) const
{
	return PS && StageLoadSerial > 0 && PS->GetReadyStageSerial() == StageLoadSerial;
}

EPlayerActivity URunProgressComponent::GetPlayerActivity(const ASPPlayerState* PS) const
{
	if (PS == nullptr)
	{
		return EPlayerActivity::None;
	}
	switch (GetDisplayPhase())
	{
	case ERunPhase::Deploy:		return IsPlayerReady(PS) ? EPlayerActivity::Ready : EPlayerActivity::Deploying;
	case ERunPhase::NodeSelect:
		if (IsRewardFinished() == false)
		{
			return EPlayerActivity::Rewarding;
		}
		return GetVotedNode(PS) != INDEX_NONE ? EPlayerActivity::Voted : EPlayerActivity::Voting;
	default:					return EPlayerActivity::None;
	}
}

ERunPhase URunProgressComponent::GetDisplayPhase() const
{
	// RunPhase 가 NodeSelect 혹은 RunEnd 단계라면, 전투가 끝난 후 보상/선택 단계로 간주한다.
	const bool bAfterCombat = RunPhase == ERunPhase::NodeSelect || RunPhase == ERunPhase::RunEnd;
	if (bAfterCombat && IsCombatEndPresentedLocally() == false)
	{
		return ERunPhase::Combat;
	}
	return RunPhase;
}

void URunProgressComponent::S_RequestClaimReward(ASPPlayerController* Requester, int32 StageSerial, int32 RevealIndex, int32 UnitSlotIndex)
{
	if (GetOwner() == nullptr || GetOwner()->HasAuthority() == false)
	{
		return;
	}

	ASPPlayerState* PS = Requester ? Requester->GetPlayerState<ASPPlayerState>() : nullptr;
	UUnitSlotComponent* SlotComponent = UUnitSlotComponent::Get(this);
	const UUnitSlot* TargetSlot = SlotComponent ? SlotComponent->GetUnitSlotByIndex(UnitSlotIndex) : nullptr;

	ERewardClaimRejectReason RejectReason = ERewardClaimRejectReason::None;
	if (PS == nullptr || StageSerial != StageLoadSerial || RunPhase != ERunPhase::NodeSelect
		|| RewardReveal.StageSerial != StageLoadSerial)
	{
		RejectReason = ERewardClaimRejectReason::NotRewardPhase;
	}
	// RPC는 게임 스레드에서 하나씩 처리된다. 같은 아이템에 두 요청이 와도 앞의 것이 순번을 넘기므로 뒤의 것은 여기서 걸린다
	else if (IsRewardFinished() || RevealIndex != RewardReveal.RevealIndex)
	{
		RejectReason = ERewardClaimRejectReason::AlreadyClaimed;
	}
	else if (TargetSlot == nullptr)
	{
		RejectReason = ERewardClaimRejectReason::InvalidSlot;
	}
	// 담당자 기준: 죽은 유닛의 슬롯도 받을 수 있고, 끊긴 사람의 슬롯은 대신 맡은 호스트가 받는다
	else if (TargetSlot->GetOwnerPlayerState() != PS)
	{
		RejectReason = ERewardClaimRejectReason::NotMySlot;
	}
	else if (PendingRewardItems.IsValidIndex(RevealIndex) == false
		|| SlotComponent->S_GiveItem(UnitSlotIndex, PendingRewardItems[RevealIndex]) == nullptr)
	{
		RejectReason = ERewardClaimRejectReason::GiveFailed;
	}

	if (RejectReason != ERewardClaimRejectReason::None)
	{
		UE_LOG(LogSP, Warning, TEXT("[RunProgress] 보상 받기 거부: %s | 요청자=%s Serial=%d(현재 %d) 순번=%d(현재 %d) 슬롯=%d"),
			*UEnum::GetValueAsString(RejectReason), *GetNameSafe(Requester), StageSerial, StageLoadSerial,
			RevealIndex, RewardReveal.RevealIndex, UnitSlotIndex);
		if (Requester)
		{
			Requester->Client_RewardClaimRejected(RejectReason, StageSerial, RevealIndex);
		}
		return;
	}

	// 지급에 성공한 뒤에만 순번을 넘긴다 (결정 0030)
	FRewardClaim Claim;
	Claim.Item = PendingRewardItems[RevealIndex];
	Claim.UnitSlotIndex = UnitSlotIndex;
	Claim.Claimer = PS;
	UE_LOG(LogSP, Log, TEXT("[RunProgress] 보상 %d/%d → 슬롯 %d (%s, %s)"), RevealIndex + 1, RewardReveal.TotalCount,
		UnitSlotIndex, *GetNameSafe(Claim.Item), *GetNameSafe(PS));

	S_RevealReward(RevealIndex + 1, Claim);
}

void URunProgressComponent::S_BuildRewardQueue()
{
	PendingRewardItems.Reset();

	const URewardTableDataAsset* RewardTable = nullptr;
	if (CurrentFloor && ResolvedNodeGraph.IsValidIndex(CurrentNodeIndex))
	{
		switch (ResolvedNodeGraph[CurrentNodeIndex].StageType)
		{
		case EStageType::Combat:	RewardTable = CurrentFloor->CombatRewardTable; break;
		case EStageType::Elite:		RewardTable = CurrentFloor->EliteRewardTable; break;
		default:					break;
		}
	}
	if (RewardTable)
	{
		PendingRewardItems.Append(RewardTable->RollRewardItems());
	}

	UE_LOG(LogSP, Log, TEXT("[RunProgress] 보상 대기열 %d개 (Stage %d, 표=%s)"),
		PendingRewardItems.Num(), StageLoadSerial, *GetNameSafe(RewardTable));

	S_RevealReward(0, FRewardClaim());
}

void URunProgressComponent::S_RevealReward(int32 RevealIndex, const FRewardClaim& LastClaim)
{
	RewardReveal.StageSerial = StageLoadSerial;
	RewardReveal.RevealIndex = RevealIndex;
	RewardReveal.TotalCount = PendingRewardItems.Num();
	RewardReveal.CurrentItem = PendingRewardItems.IsValidIndex(RevealIndex) ? PendingRewardItems[RevealIndex] : nullptr;
	RewardReveal.LastClaim = LastClaim;

	// 서버는 직접 호출함
	OnRep_RewardReveal();
}

void URunProgressComponent::S_RequestVote(const APlayerController* Requester, int32 StageSerial, int32 NodeIndex)
{
	if (GetOwner() == nullptr || GetOwner()->HasAuthority() == false)
	{
		return;
	}

	ASPPlayerState* PS = Requester ? Requester->GetPlayerState<ASPPlayerState>() : nullptr;

	const TCHAR* RejectReason = nullptr;
	if (PS == nullptr)
	{
		RejectReason = TEXT("PlayerState 없음");
	}
	else if (StageSerial != StageLoadSerial)
	{
		RejectReason = TEXT("지난 스테이지의 요청");
	}
	else if (RunPhase != ERunPhase::NodeSelect)
	{
		RejectReason = TEXT("노드 선택 단계가 아님");
	}
	else if (IsRewardFinished() == false)
	{
		RejectReason = TEXT("보상을 다 나눠 주기 전");
	}
	else if (IsVoteResolved())
	{
		RejectReason = TEXT("이미 추첨됨");
	}
	else if (ReachableNodes.ContainsByPredicate([NodeIndex](const FNodeChoice& Choice) { return Choice.NodeIndex == NodeIndex; }) == false)
	{
		RejectReason = TEXT("갈 수 없는 노드");
	}

	if (RejectReason)
	{
		UE_LOG(LogSP, Warning, TEXT("[RunProgress] 투표 거부: %s | 요청자=%s Serial=%d(현재 %d) Node=%d"),
			RejectReason, *GetNameSafe(Requester), StageSerial, StageLoadSerial, NodeIndex);
		return;
	}

	PS->S_SetNodeVote(StageSerial, NodeIndex);
	UE_LOG(LogSP, Log, TEXT("[RunProgress] %s 투표 → Node %d (Stage %d)"), *GetNameSafe(PS), NodeIndex, StageSerial);

	S_TryResolveVote();
}

void URunProgressComponent::S_TryResolveVote()
{
	if (GetOwner() == nullptr || GetOwner()->HasAuthority() == false)
	{
		return;
	}
	if (RunPhase != ERunPhase::NodeSelect || IsVoteResolved() || AreAllPlayersVoted() == false)
	{
		return;
	}

	// 추첨 당시의 표를 그대로 결과에 담는다
	FNodeVoteResult NewResult;
	NewResult.StageSerial = StageLoadSerial;
	for (APlayerState* PS : GetWorld()->GetGameState()->PlayerArray)
	{
		ASPPlayerState* SPPS = Cast<ASPPlayerState>(PS);
		FNodeBallot& Ballot = NewResult.Ballots.AddDefaulted_GetRef();
		Ballot.Voter = SPPS;
		Ballot.NodeIndex = GetVotedNode(SPPS);
	}
	NewResult.Ballots.Sort([](const FNodeBallot& A, const FNodeBallot& B)
		{
			return A.Voter->GetPlayerNumber() < B.Voter->GetPlayerNumber();	// AreAllPlayersVoted 통과 = 전원 ASPPlayerState
		});

	// 추첨권: 1인 1표 중 하나를 무작위로 → 표 수에 비례한 확률. 뽑기는 서버만
	NewResult.WinnerBallotIndex = FMath::RandRange(0, NewResult.Ballots.Num() - 1);
	NewResult.NodeIndex = NewResult.Ballots[NewResult.WinnerBallotIndex].NodeIndex;

	VoteResult = MoveTemp(NewResult);
	OnRep_VoteResult();

	UE_LOG(LogSP, Log, TEXT("[RunProgress] 추첨 → Node %d (%s의 표, 전체 %d표)"), VoteResult.NodeIndex,
		*GetNameSafe(VoteResult.Ballots[VoteResult.WinnerBallotIndex].Voter), VoteResult.Ballots.Num());


	// SetTimer는 0초면 타이머를 지우므로 최소값을 둔다
	const float RevealDuration = FMath::Max(GetDefault<USynchroPostSettings>()->VoteRevealDuration, 0.01f);
	GetWorld()->GetTimerManager().SetTimer(VoteRevealTimerHandle, this, &URunProgressComponent::HandleVoteRevealFinished, RevealDuration, false);
}

int32 URunProgressComponent::GetVotedNode(const ASPPlayerState* PS) const
{
	if (PS == nullptr || StageLoadSerial <= 0)
	{
		return INDEX_NONE;
	}
	const FNodeVote& Vote = PS->GetNodeVote();
	return Vote.StageSerial == StageLoadSerial ? Vote.NodeIndex : INDEX_NONE;
}

void URunProgressComponent::DebugPrintFloor() const
{
	for (int32 Depth = 0; Depth <= CurrentFloor->GenerationConfig.StageCount; ++Depth)
	{
		UE_LOG(LogSP, Log, TEXT("=== Depth %d ==="), Depth);

		for (int32 i = 0; i < ResolvedNodeGraph.Num(); ++i)
		{
			const FStageNode& Node = ResolvedNodeGraph[i];
			if (Node.Depth != Depth)
			{
				continue;
			}

			FString EnemyList;
			for (const FEnemySpawnInfo& Enemy : Node.ResolvedEnemyComposition)
			{
				EnemyList += Enemy.UnitData ? Enemy.UnitData.GetName() + TEXT(", ") : TEXT("NULL, ");
			}

			UE_LOG(LogSP, Log, TEXT(" [%d] Type=%s Next=%s Enemies=[%s]"),
				i, *UEnum::GetValueAsString(Node.StageType),
				*FString::JoinBy(Node.NextNodeIndices, TEXT(","),
					[](int32 Idx) { return FString::FromInt(Idx); }), *EnemyList);
		}
	}
}

void URunProgressComponent::ValidateFloorGraph() const
{
	const int32 LastDepth = CurrentFloor->GenerationConfig.StageCount - 1;

	for (const FStageNode& Node : ResolvedNodeGraph)
	{
		// 막다른 길 체크 (마지막 층 제외)
		if (Node.StageType != EStageType::Boss && Node.Depth < LastDepth && Node.NextNodeIndices.Num() == 0)
		{
			UE_LOG(LogSP, Error, TEXT("[검증 실패] Depth %d 노드에 나가는 간선이 없음"), Node.Depth);
		}

		// 보스 앞 휴식 보장이면 마지막 층은 전부 Rest여야 함
		if (CurrentFloor->GenerationConfig.bGuaranteeRestBeforeBoss && Node.Depth == LastDepth && Node.StageType != EStageType::Rest)
		{
			UE_LOG(LogSP, Error, TEXT("[검증 실패] 마지막 층인데 Rest가 아님: %s"),
				*UEnum::GetValueAsString(Node.StageType));
		}

		// Combat/Elite인데 적이 하나도 없으면
		if ((Node.StageType == EStageType::Combat || Node.StageType == EStageType::Elite )
			&& Node.ResolvedEnemyComposition.Num() == 0)
		{
			UE_LOG(LogSP, Error, TEXT("[검증 실패] Depth %d 전투 노드에 적이 0마리"), Node.Depth);
		}
	}
}

ULevel* URunProgressComponent::GetCurrentStageLevel() const
{
	return CurrentStageLevel ? CurrentStageLevel->GetLoadedLevel() : nullptr;
}

TArray<int32> URunProgressComponent::GetReachableNodeIndices() const
{
	if (ResolvedNodeGraph.IsValidIndex(CurrentNodeIndex) == false)
	{
		return {};
	}

	return ResolvedNodeGraph[CurrentNodeIndex].NextNodeIndices;
}

void URunProgressComponent::BeginPlay()
{
	Super::BeginPlay();

	if (ASPGameState* SPGameState = Cast<ASPGameState>(GetOwner()))
	{
		SPGameState->OnPlayerListChangedEvent.AddDynamic(this, &URunProgressComponent::HandlePlayerListChanged);
	}
}

void URunProgressComponent::HandlePlayerListChanged()
{
	// 서버: 입장·퇴장으로 "전원" 조건이 바뀌었을 수 있다.
	// 퇴장은 Logout 시점엔 아직 PlayerArray에 있으므로, 실제로 빠지는 여기서 다시 판정한다
	if (GetOwner() && GetOwner()->HasAuthority())
	{
		S_TryStartCombat();
		S_TryResolveVote();
	}
	NotifyPlayerProgressChanged();
}

void URunProgressComponent::NotifyPlayerProgressChanged()
{
	UE_LOG(LogSP, Verbose, TEXT("[RunProgress] PlayerProgressChanged (%s)"),
		GetOwner() && GetOwner()->HasAuthority() ? TEXT("Server") : TEXT("Client"));
	OnPlayerProgressChangedEvent.Broadcast();
}

void URunProgressComponent::OnRep_RunPhase()
{
	UE_LOG(LogSP, Log, TEXT("[RunProgress] RunPhase → %s (%s), ReachableNodes=%d"),
		*UEnum::GetValueAsString(RunPhase),
		GetOwner() && GetOwner()->HasAuthority() ? TEXT("Server") : TEXT("Client"),
		ReachableNodes.Num());

	OnRunPhaseChangedEvent.Broadcast(RunPhase);

	RefreshLocalDeployReady();
}

void URunProgressComponent::OnRep_StageLoadSerial()
{
	UE_LOG(LogSP, Log, TEXT("[RunProgress] StageLoadSerial → %d (Client)"), StageLoadSerial);
	NotifyPlayerProgressChanged();

	// 이미 같은 스테이지를 불러왔으면 무시
	if (StageLoadSerial <= 0 || StageLoadSerial == LocallyLoadedSerial)
	{
		return;
	}
	if (StageLevel.IsNull())
	{
		UE_LOG(LogSP, Warning, TEXT("[RunProgress] StageLoadSerial %d 인데 StageLevel이 비어 있음"), StageLoadSerial);
		return;
	}

	/*
	* 늦은 참가 : 이 스테이지를 처음 본 순간 이미 전투가 끝난 단계라면 전투 종료 이벤트는 오지 않음.
	* 보여줄 연출이 없다 -> 본 걸로 기록
	*/
	if (RunPhase == ERunPhase::NodeSelect || RunPhase == ERunPhase::RunEnd)
	{
		MarkCombatEndPresented(StageLoadSerial);
	}

	// 서버와 같은 이름(CombatStage_<번호>)으로 불러와야 레벨 속 액터가 복제로 짝지어진다
	StreamInStageLevel(StageLevel, StageLoadSerial);
	RefreshLocalDeployReady();

}

void URunProgressComponent::RefreshLocalDeployReady()
{
	bool bAllArrived = StageParticipants.Num() > 0;
	for (const AUnit* Unit : StageParticipants)
	{
		if (Unit == nullptr)
		{
			bAllArrived = false;	// 아직 이 기기에 안 온 유닛
			break;
		}
	}

	// 준비 가능 조건: Deploy 단계, 스테이지 로딩 완료, 참가자 전원 도착
	const bool bNewCanReady =
		RunPhase == ERunPhase::Deploy
		&& StageLoadSerial > 0	 
		&& LocallyShownSerial == StageLoadSerial // 스테이지 로딩 완료
		&& bAllArrived;
	
	if (bNewCanReady == bLocalCanReady)
	{
		return;
	}
	bLocalCanReady = bNewCanReady;

	UE_LOG(LogSP, Log, TEXT("[RunProgress] 준비 가능 %s (%s) Stage=%d"),
		bLocalCanReady ? TEXT("O") : TEXT("X"),
		GetOwner() && GetOwner()->HasAuthority() ? TEXT("Server") : TEXT("Client"),
		StageLoadSerial);

	OnLocalDeployReadyChangedEvent.Broadcast(bLocalCanReady);
}

TArray<FStageNode> URunProgressComponent::GenerateTopology(const FFloorGenerationConfig& Config)
{
	TArray<FStageNode> Nodes;
	TArray<TArray<int32>> LayerNodeIndices; // 층별 실제 배열 인덱스 

	// 노드 격자 생성
	for (int32 Depth = 0; Depth < Config.StageCount; ++Depth)
	{
		int32 NodeCount = (Depth == 0) ? 1 : Config.LaneCount;
		TArray<int32> ThisLayer;

		for (int32 Lane = 0; Lane < NodeCount; ++Lane)
		{
			FStageNode NewNode;
			NewNode.Depth = Depth;
			ThisLayer.Add(Nodes.Add(NewNode));
		}
		LayerNodeIndices.Add(ThisLayer);
	}

	// 2. 층마다 간선 연결
	for (int32 Depth = 0; Depth < Config.StageCount - 1; ++Depth)
	{
		const TArray<int32>& CurrentLayer = LayerNodeIndices[Depth];
		const TArray<int32>& NextLayer = LayerNodeIndices[Depth + 1];

		// 2-1. 일단 각 노드마다 1~3개 랜덤 연결
		for (int32 CurLane = 0; CurLane < CurrentLayer.Num(); ++CurLane)
		{
			int32 ConnectionCount = FMath::RandRange(1, 3);
			for (int32 c = 0; c < ConnectionCount; ++c)
			{
				int32 TargetLane = FMath::Clamp(CurLane + FMath::RandRange(-1, 1), 0, NextLayer.Num() - 1);
				Nodes[CurrentLayer[CurLane]].NextNodeIndices.AddUnique(NextLayer[TargetLane]);
			}
		}

		// 2-2. 다음 층에서 "들어오는 간선 없는" 노드 찾아서 강제 연결
		for (int32 NextLane : NextLayer)
		{
			bool bHasIncoming = CurrentLayer.ContainsByPredicate([&](int32 Idx) {
				return Nodes[Idx].NextNodeIndices.Contains(NextLane);
				});

			if (bHasIncoming == false)
			{
				int32 RandomSource = CurrentLayer[FMath::RandRange(0, CurrentLayer.Num() - 1)];
				Nodes[RandomSource].NextNodeIndices.AddUnique(NextLane);
			}
		}

		// 2-3. 현재 층에서 "나가는 간선 없는" 노드(막다른 길) 찾아서 강제 연결
		for (int32 CurLane : CurrentLayer)
		{
			if (Nodes[CurLane].NextNodeIndices.Num() == 0)
			{
				int32 RandomTarget = NextLayer[FMath::RandRange(0, NextLayer.Num() - 1)];
				Nodes[CurLane].NextNodeIndices.Add(RandomTarget);
			}
		}
	}

	return Nodes;

}

void URunProgressComponent::AssignStageTypes(TArray<FStageNode>& Nodes, const FFloorGenerationConfig& Config)
{
	const int32 RestDepth = Config.bGuaranteeRestBeforeBoss ? Config.StageCount - 1 : INDEX_NONE;
	const bool bForceDraftAtStart = (CurrentFloorIndex > 0);

	// 강화 깊이: 휴식·시작 드래프트 자리를 뺀 깊이에서 GuaranteedUpgradeCount개 (자리가 모자라면 있는 만큼)
	TArray<int32> FreeDepths;
	for (int32 Depth = 0; Depth < Config.StageCount; ++Depth)
	{
		if (Depth != RestDepth && (bForceDraftAtStart && Depth == 0) == false)
		{
			FreeDepths.Add(Depth);
		}
	}
	TArray<int32> UpgradeDepths;
	while (UpgradeDepths.Num() < Config.GuaranteedUpgradeCount && FreeDepths.Num() > 0)
	{
		const int32 Pick = FMath::RandRange(0, FreeDepths.Num() - 1);
		UpgradeDepths.Add(FreeDepths[Pick]);
		FreeDepths.RemoveAtSwap(Pick);
	}

	for (FStageNode& Node : Nodes)
	{
		if (bForceDraftAtStart && Node.Depth == 0)
		{
			Node.StageType = EStageType::Draft;
		}
		else if (Node.Depth == RestDepth)
		{
			Node.StageType = EStageType::Rest;
		}
		else if (UpgradeDepths.Contains(Node.Depth))
		{
			Node.StageType = EStageType::Upgrade;
		}
		else
		{
			Node.StageType = RollRandomStageType(Config);
		}
	}
}

void URunProgressComponent::ResolveEncounter(FStageNode& Node, UFloorDataAsset* Floor)
{
	const TArray<TObjectPtr<USpawnTableDataAsset>>& Pool =
		(Node.StageType == EStageType::Elite) ? Floor->ElitePool : Floor->NormalPool;

	if (Pool.Num() == 0 || Floor->CombatArenaPool.Num() == 0)
	{
		return;
	}

	USpawnTableDataAsset* ChosenTable = Pool[FMath::RandRange(0, Pool.Num() - 1)];
	Node.StageData = Floor->CombatArenaPool[FMath::RandRange(0, Floor->CombatArenaPool.Num() - 1)];

	const int32 Budget = CalculateEncounterBudget(Node.StageType); // Depth → StageType
	Node.ResolvedEnemyComposition = RollSpawnTableUntilBudgetSpent(ChosenTable->SpawnList, Budget);
}

void URunProgressComponent::ResolveBossEncounter(FStageNode& BossNode, UFloorDataAsset* Floor)
{
	if (Floor->BossPool.Num() == 0)
	{
		return;
	}

	UBossSpawnTableDataAsset* ChosenBoss = Floor->BossPool[FMath::RandRange(0, Floor->BossPool.Num() - 1)];
	if (ChosenBoss == nullptr)
	{
		return;
	}

	BossNode.StageData = ChosenBoss->StageTemplate;

	FEnemySpawnInfo BossEntry;
	BossEntry.UnitData = ChosenBoss->Boss;
	BossNode.ResolvedEnemyComposition.Add(BossEntry);

	const int32 EscortBudget = CalculateEncounterBudget(EStageType::Boss); // Depth → 고정 Boss
	TArray<FEnemySpawnInfo> Escorts = RollSpawnTableUntilBudgetSpent(ChosenBoss->SpawnList, EscortBudget);
	BossNode.ResolvedEnemyComposition.Append(Escorts);
}

void URunProgressComponent::ResolveNonCombatStageData(FStageNode& Node, UFloorDataAsset* Floor)
{
	UStageDataAsset* ChosenStage = nullptr;

	switch (Node.StageType)
	{
	case EStageType::Rest:
		if (Floor->RestStagePool.Num() > 0)
		{
			ChosenStage = Floor->RestStagePool[FMath::RandRange(0, Floor->RestStagePool.Num() - 1)];
		}
		break;
	case EStageType::Shop:
		if (Floor->ShopStagePool.Num() > 0)
		{
			ChosenStage = Floor->ShopStagePool[FMath::RandRange(0, Floor->ShopStagePool.Num() - 1)];
		}
		break;
	case EStageType::Upgrade:
		if (Floor->UpgradeStagePool.Num() > 0)
		{
			ChosenStage = Floor->UpgradeStagePool[FMath::RandRange(0, Floor->UpgradeStagePool.Num() - 1)];
		}			
		break;
	case EStageType::Draft:
		if (Floor->DraftStagePool.Num() > 0)
		{
			ChosenStage = Floor->DraftStagePool[FMath::RandRange(0, Floor->DraftStagePool.Num() - 1)];
		}
		break;
	case EStageType::Event:
		if (Floor->EventStagePool.Num() > 0)
		{
			ChosenStage = Floor->EventStagePool[FMath::RandRange(0, Floor->EventStagePool.Num() - 1)];
		}
		break;
	default:
		break;
	}

	if (ChosenStage)
	{
		Node.StageData = TSoftObjectPtr<UStageDataAsset>(ChosenStage);
	}
}

EStageType URunProgressComponent::RollRandomStageType(const FFloorGenerationConfig& Config)
{
	if (FMath::FRand() < Config.CombatStageRatio)
	{
		const USynchroPostSettings* Settings = GetDefault<USynchroPostSettings>();
		const float EliteChance = Settings->DifficultySettings[CurrentDifficulty].EliteChance;
		return (FMath::FRand() < EliteChance) ? EStageType::Elite : EStageType::Combat;
	}
	return PickWeightedNonCombatType(Config.NonCombatWeights);
}

EStageType URunProgressComponent::PickWeightedNonCombatType(const TMap<EStageType, float>& Weights)
{
	// 전체 가중치 합 구하기
	float TotalWeight = 0.0f;

	for (const auto& Pair : Weights)
	{
		TotalWeight += Pair.Value;
	}

	if (TotalWeight <= 0.0f)
	{
		return EStageType::Event; // 기본값
	}

	// 0 ~ TotalWeight 범위에서 랜덤 값 생성
	const float Roll = FMath::FRandRange(0.0f, TotalWeight);

	// 맵을 순회하며 누적값이 Roll을 넘는 순간 그 항목이 당첨
	float Accumulated = 0.0f;

	for (const auto& Pair : Weights)
	{
		Accumulated += Pair.Value;
		if (Roll <= Accumulated)
		{
			return Pair.Key;
		}
	}
	return EStageType::Event; // 기본값
}

TArray<FEnemySpawnInfo> URunProgressComponent::RollSpawnTableUntilBudgetSpent(const TMap<TObjectPtr<UUnitDataAsset>, int32>& SpawnList, int32 Budget)
{
	TArray<FEnemySpawnInfo> Result;
	if (SpawnList.Num() == 0)
	{
		return Result;
	}

	int32 RemainingBudget = Budget;
	int32 SafetyCounter = 0; // 안전장치: 무한루프 방지

	while (RemainingBudget > 0 && SafetyCounter < 100)
	{
		++SafetyCounter;

		// 가중치 기반 랜덤 선택
		float TotalWeight = 0.0f;
		for (const auto& Pair : SpawnList)
		{
			TotalWeight += 1.0f / FMath::Max(Pair.Value, 1);
		}

		const float Roll = FMath::FRandRange(0.0f, TotalWeight);
		float Accumulated = 0.0f;

		// 선택된 유닛이 남은 예산을 초과하면 선택하지 않고 루프를 계속
		for (const auto& Pair : SpawnList)
		{
			Accumulated += 1.0f / FMath::Max(Pair.Value, 1);
			if (Roll <= Accumulated)
			{
				FEnemySpawnInfo NewEntry;
				NewEntry.UnitData = Pair.Key;
				Result.Add(NewEntry);
				RemainingBudget -= Pair.Value; // 예산 초과해도 이번 픽은 인정하고 종료
				break;
			}
		}
	}
	return Result;
}

void URunProgressComponent::HandleStageLevelShown()
{
	LocallyShownSerial = StageLoadSerial;

	if (GetOwner() && GetOwner()->HasAuthority())
	{
		if (AStageGameMode* StageGameMode = Cast<AStageGameMode>(GetWorld()->GetAuthGameMode()))
		{
			StageGameMode->AssembleCurrentStage();
		}
	}

	RefreshLocalDeployReady();
}

void URunProgressComponent::StreamInStageLevel(const TSoftObjectPtr<UWorld>& LevelAsset, int32 Serial)
{
	// 이전 스테이지는 언로드 "요청"만 된다 (비동기). 다음 틱까지 스트리밍 목록에 남아 있으므로
	// 새 스테이지는 다른 이름이어야 한다
	if (CurrentStageLevel)
	{
		CurrentStageLevel->SetIsRequestingUnloadAndRemoval(true);
		CurrentStageLevel = nullptr;
	}

	const FString InstanceName = FString::Printf(TEXT("CombatStage_%d"), Serial);

	bool bSuccess = false;
	CurrentStageLevel = ULevelStreamingDynamic::LoadLevelInstanceBySoftObjectPtr(
		this, LevelAsset, FVector::ZeroVector, FRotator::ZeroRotator, bSuccess, InstanceName);
	if (bSuccess == false || CurrentStageLevel == nullptr)
	{
		UE_LOG(LogSP, Error, TEXT("StreamInStageLevel: 서브레벨 로드 실패 (%s)"), *InstanceName);
	}
	LocallyLoadedSerial = Serial;

	CurrentStageLevel->OnLevelShown.AddDynamic(this, &URunProgressComponent::HandleStageLevelShown);
}

void URunProgressComponent::S_SetStageParticipants(const TArray<AUnit*>& Participants)
{
	if (GetOwner() == nullptr || GetOwner()->HasAuthority() == false)
	{
		return;
	}
	StageParticipants.Reset();
	for (AUnit* Unit : Participants)
	{
		StageParticipants.Add(Unit);
	}
	bStageAssembled = true;

	RefreshLocalDeployReady();

	S_TryStartCombat();
}

void URunProgressComponent::S_RequestSetReady(const APlayerController* Requester, int32 StageSerial, bool bReady)
{
	if (GetOwner() == nullptr || GetOwner()->HasAuthority() == false)
	{
		return;
	}

	ASPPlayerState* PS = Requester ? Requester->GetPlayerState<ASPPlayerState>() : nullptr;

	const TCHAR* RejectReason = nullptr;
	if (PS == nullptr)
	{
		RejectReason = TEXT("PlayerState 없음");
	}
	else if (RunPhase != ERunPhase::Deploy)
	{
		RejectReason = TEXT("배치 단계가 아님");
	}
	else if (StageSerial != StageLoadSerial)
	{
		// 요청 검증: 지난 스테이지에서 늦게 도착한 요청 (준비 여부 판정이 아니다)
		RejectReason = TEXT("지난 스테이지의 요청");
	}

	if (RejectReason)
	{
		UE_LOG(LogSP, Warning, TEXT("[RunProgress] 준비 거부: %s | 요청자=%s Serial=%d(현재 %d)"),
			RejectReason, *GetNameSafe(Requester), StageSerial, StageLoadSerial);
		return;
	}

	PS->S_SetReadyStageSerial(bReady ? StageSerial : 0);
	UE_LOG(LogSP, Log, TEXT("[RunProgress] %s 준비 %s (Stage %d)"),
		*GetNameSafe(PS), bReady ? TEXT("완료") : TEXT("취소"), StageSerial);

	if (bReady)
	{
		S_TryStartCombat();
	}
}

bool URunProgressComponent::CanDeployUnit(const APlayerController* Requester, int32 StageSerial, const AUnit* Unit) const
{
	if (RunPhase != ERunPhase::Deploy || StageSerial <= 0 || StageSerial != StageLoadSerial
		|| IsValid(Requester) == false || IsValid(Unit) == false || StageParticipants.Contains(Unit) == false)
	{
		return false;
	}

	const UGridManager* Grid = GetWorld()->GetSubsystem<UGridManager>();
	return Unit->IsControlledBy(Requester->GetPlayerState<ASPPlayerState>())
		&& Grid && Grid->IsGridReady() && Grid->GetUnitAt(Unit->GetGridPosition()) == Unit;
}

bool URunProgressComponent::IsDeployTile(const FTile& Tile)
{
	return Tile.TileType == ETileType::SpawnPoint && Tile.IsWalkable();
}

void URunProgressComponent::S_RequestPlaceUnit(const APlayerController* Requester, int32 StageSerial, AUnit* Unit, const FIntPoint& Coord)
{
	if (GetOwner() == nullptr || GetOwner()->HasAuthority() == false)
	{
		return;
	}

	UGridStateComponent* GridState = UGridStateComponent::Get(this);
	const FTile* Target = GridState ? GridState->GetTileGrid().Find(Coord) : nullptr;
	if (bStageAssembled == false || CanDeployUnit(Requester, StageSerial, Unit) == false
		|| Target == nullptr || IsDeployTile(*Target) == false)
	{
		UE_LOG(LogSP, Warning, TEXT("[Deploy] 배치 거부 | 요청자=%s Stage=%d(현재 %d) Unit=%s Coord=%s"),
			*GetNameSafe(Requester), StageSerial, StageLoadSerial, *GetNameSafe(Unit), *Coord.ToString());
		return;
	}

	// 원래 칸을 비우고 목적지를 점유한다. 전투 이동 경로와 이동력은 사용하지 않는다.
	GetWorld()->GetSubsystem<UGridManager>()->MoveUnitAt(Coord, Unit);
	Unit->S_PlaceForStage(StageSerial, Coord);
	S_RequestSetReady(Requester, StageSerial, false);

	// 클라는 OnRep_TileGrid에서, 리슨 서버는 여기서 다른 플레이어의 배치를 반영한다.
	GridState->OnTileGridUpdatedEvent.Broadcast();
}

void URunProgressComponent::OnRep_VoteResult()
{
	NotifyPlayerProgressChanged();
}

void URunProgressComponent::OnRep_RewardReveal()
{
	NotifyPlayerProgressChanged();
}

bool URunProgressComponent::AreAllPlayersVoted() const
{
	const AGameStateBase* GameState = GetWorld() ? GetWorld()->GetGameState() : nullptr;
	if (GameState == nullptr || GameState->PlayerArray.Num() == 0)
	{
		return false;
	}
	for (const APlayerState* PS : GameState->PlayerArray)
	{
		if (GetVotedNode(Cast<ASPPlayerState>(PS)) == INDEX_NONE)
		{
			return false;
		}
	}
	return true;
}

void URunProgressComponent::HandleVoteRevealFinished()
{
	// 발표 사이에 상황이 바뀌었으면 진입하지 않는다
	if (RunPhase != ERunPhase::NodeSelect || IsVoteResolved() == false)
	{
		return;
	}
	S_EnterNode(VoteResult.NodeIndex);	// 번호가 올라가 결과·표가 저절로 무효가 된다
}

bool URunProgressComponent::AreAllPlayersReady() const
{
	const AGameStateBase* GameState = GetWorld() ? GetWorld()->GetGameState() : nullptr;
	if (GameState == nullptr || GameState->PlayerArray.Num() == 0)
	{
		return false;
	}
	// PlayerArray는 접속 중인 플레이어만 담는다 → 나간 사람은 자동 제외, 배치 중 들어온 사람은 자동 포함
	for (const APlayerState* PS : GameState->PlayerArray)
	{
		if (IsPlayerReady(Cast<ASPPlayerState>(PS)) == false)
		{
			return false;
		}
	}
	return true;
}

void URunProgressComponent::S_TryStartCombat()
{
	if (GetOwner() == nullptr || GetOwner()->HasAuthority() == false)
	{
		return;
	}
	if (RunPhase != ERunPhase::Deploy || bStageAssembled == false || AreAllPlayersReady() == false)
	{
		return;
	}

	UTurnManager* TurnManager = GetWorld()->GetSubsystem<UTurnManager>();
	if (TurnManager == nullptr)
	{
		return;
	}

	TArray<AUnit*> Participants;
	for (AUnit* Unit : StageParticipants)
	{
		if (Unit)
		{
			Participants.Add(Unit);
		}
	}

	S_SetRunPhase(ERunPhase::Combat);	// 먼저 바꿔서 같은 프레임에 다시 불려도 두 번 시작하지 않게
	TurnManager->StartCombat(Participants);
}

void URunProgressComponent::OnRep_StageParticipants()
{
	// 2번 조각에서 "유닛이 다 도착했나" 확인에 쓴다. 지금은 로그만
	int32 Resolved = 0;
	for (const AUnit* Unit : StageParticipants)
	{
		Resolved += Unit ? 1 : 0;
	}
	UE_LOG(LogSP, Log, TEXT("[RunProgress] StageParticipants %d/%d 도착 (Client)"), Resolved, StageParticipants.Num());

	RefreshLocalDeployReady();
}

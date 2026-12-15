#include "Framework/SPRunDebug.h"
#include "Framework/RunProgressComponent.h"
#include "Framework/CombatEventComponent.h"
#include "Unit/Unit.h"
#include "Unit/StatComponent.h"
#include "SynchroPost.h"
#include "HAL/IConsoleManager.h"

namespace SPRunDebugPrivate
{
	static URunProgressComponent* GetServerRunProgress(UWorld* World)
	{
		if (World == nullptr || World->GetNetMode() == NM_Client)
		{
			UE_LOG(LogSP, Warning, TEXT("[RunDebug] 서버(호스트) 창에서 실행할 것"));
			return nullptr;
		}
		return URunProgressComponent::Get(World);
	}
}

bool SPRunDebug::S_ForceCombatResult(UWorld* World, ECombatResult Result)
{
	URunProgressComponent* RunProgress = SPRunDebugPrivate::GetServerRunProgress(World);
	if (RunProgress == nullptr)
	{
		return false;
	}
	if (RunProgress->GetRunPhase() != ERunPhase::Combat)
	{
		UE_LOG(LogSP, Warning, TEXT("[RunDebug] 전투 단계가 아니다 | 단계=%s"), *UEnum::GetValueAsString(RunProgress->GetRunPhase()));
		return false;
	}

	const EFaction LosingFaction = (Result == ECombatResult::Victory) ? EFaction::Enemy : EFaction::Player;

	// 사망이 승패 판정을 부르면 참가자 목록을 거치므로, 순회는 복사본으로 한다
	const TArray<TObjectPtr<AUnit>> Participants = RunProgress->GetStageParticipants();
	int32 KilledCount = 0;
	{
		// 한 행동으로 묶는다: 사망 반응을 다 모은 뒤 행동 끝에서 승패를 한 번 판정한다 (UTurnManager::HandleUnitDied)
		FCombatActionScope ActionScope(UCombatEventComponent::Get(World));
		for (AUnit* Unit : Participants)
		{
			if (IsValid(Unit) == false || Unit->IsDead() || Unit->GetFaction() != LosingFaction)
			{
				continue;
			}
			if (UStatComponent* Stats = Unit->GetStatComponent())
			{
				Stats->S_SetCurrentHealthForDebug(0);
				++KilledCount;
			}
		}
	}

	UE_LOG(LogSP, Display, TEXT("[RunDebug] 전투 강제 종료: %s | 쓰러뜨린 유닛=%d 단계=%s"),
		*UEnum::GetValueAsString(Result), KilledCount, *UEnum::GetValueAsString(RunProgress->GetRunPhase()));
	return KilledCount > 0;
}

bool SPRunDebug::S_JumpToNode(UWorld* World, int32 NodeIndex)
{
	URunProgressComponent* RunProgress = SPRunDebugPrivate::GetServerRunProgress(World);
	if (RunProgress == nullptr)
	{
		return false;
	}

	// 전투 중에 넘어가면 턴 매니저가 지난 스테이지 참가자로 계속 돈다
	const ERunPhase RunPhase = RunProgress->GetRunPhase();
	if (RunPhase != ERunPhase::Deploy && RunPhase != ERunPhase::NodeSelect)
	{
		UE_LOG(LogSP, Warning, TEXT("[RunDebug] 배치·노드 선택 단계에서만 이동한다 (전투 중이면 sp.Run.WinCombat 먼저) | 단계=%s"),
			*UEnum::GetValueAsString(RunPhase));
		return false;
	}
	if (RunProgress->ResolvedNodeGraph.IsValidIndex(NodeIndex) == false)
	{
		UE_LOG(LogSP, Warning, TEXT("[RunDebug] 없는 노드 | Node=%d 전체=%d"), NodeIndex, RunProgress->ResolvedNodeGraph.Num());
		return false;
	}

	UE_LOG(LogSP, Display, TEXT("[RunDebug] 노드 이동 → Node %d (%s)"), NodeIndex,
		*UEnum::GetValueAsString(RunProgress->ResolvedNodeGraph[NodeIndex].StageType));

	// 투표 발표 타이머가 남아 있어도 S_EnterNode가 단계를 Deploy로 바꾸므로 발표 끝 처리는 무시된다 (HandleVoteRevealFinished)
	RunProgress->S_EnterNode(NodeIndex);
	return true;
}

int32 SPRunDebug::FindNodeIndex(const TArray<FStageNode>& Nodes, const FString& NodeIndexOrType)
{
	if (NodeIndexOrType.IsNumeric())
	{
		const int32 NodeIndex = FCString::Atoi(*NodeIndexOrType);
		return Nodes.IsValidIndex(NodeIndex) ? NodeIndex : INDEX_NONE;
	}

	// 대소문자를 가리지 않고 짧은 이름(Elite)도 받는다 (UEnum::GetIndexByNameString)
	const int64 StageTypeValue = StaticEnum<EStageType>()->GetValueByNameString(NodeIndexOrType);
	if (StageTypeValue == INDEX_NONE)
	{
		return INDEX_NONE;
	}
	return FindFirstNodeOfType(Nodes, static_cast<EStageType>(StageTypeValue));
}

int32 SPRunDebug::FindFirstNodeOfType(const TArray<FStageNode>& Nodes, EStageType StageType)
{
	int32 FoundIndex = INDEX_NONE;
	for (int32 NodeIndex = 0; NodeIndex < Nodes.Num(); ++NodeIndex)
	{
		if (Nodes[NodeIndex].StageType != StageType)
		{
			continue;
		}
		if (FoundIndex == INDEX_NONE || Nodes[NodeIndex].Depth < Nodes[FoundIndex].Depth)
		{
			FoundIndex = NodeIndex;
		}
	}
	return FoundIndex;
}

// ===== 콘솔 명령. 모두 서버(호스트) 창에서 =====

static FAutoConsoleCommandWithWorld GRunWinCombat(
	TEXT("sp.Run.WinCombat"),
	TEXT("지금 전투를 바로 이긴다 (적 전원 체력 0 → 보상·노드 선택). 서버 창에서"),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
	{
		SPRunDebug::S_ForceCombatResult(World, ECombatResult::Victory);
	}));

static FAutoConsoleCommandWithWorld GRunLoseCombat(
	TEXT("sp.Run.LoseCombat"),
	TEXT("지금 전투를 바로 진다 (아군 전원 체력 0 → 런 종료). 서버 창에서"),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
	{
		SPRunDebug::S_ForceCombatResult(World, ECombatResult::Defeat);
	}));

static FAutoConsoleCommandWithWorldAndArgs GRunGoNode(
	TEXT("sp.Run.GoNode"),
	TEXT("노드로 바로 들어간다. 배치·노드 선택 단계에서. sp.Run.GoNode <노드 번호|종류: Combat Elite Boss Event Rest Upgrade Shop Draft>"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		const URunProgressComponent* RunProgress = SPRunDebugPrivate::GetServerRunProgress(World);
		if (RunProgress == nullptr)
		{
			return;
		}
		const int32 NodeIndex = (Args.Num() >= 1) ? SPRunDebug::FindNodeIndex(RunProgress->ResolvedNodeGraph, Args[0]) : INDEX_NONE;
		if (NodeIndex == INDEX_NONE)
		{
			UE_LOG(LogSP, Warning, TEXT("[RunDebug] 노드를 찾지 못했다: %s | 사용법: sp.Run.GoNode <번호|종류>, 목록은 sp.Run.Nodes"),
				Args.Num() >= 1 ? *Args[0] : TEXT("(없음)"));
			return;
		}
		SPRunDebug::S_JumpToNode(World, NodeIndex);
	}));

static FAutoConsoleCommandWithWorld GRunNodes(
	TEXT("sp.Run.Nodes"),
	TEXT("이번 층의 노드 번호·종류·다음 노드를 로그로 찍는다 (* = 지금 노드). 서버 창에서"),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
	{
		const URunProgressComponent* RunProgress = SPRunDebugPrivate::GetServerRunProgress(World);
		if (RunProgress == nullptr)
		{
			return;
		}
		UE_LOG(LogSP, Display, TEXT("[RunDebug] ===== 노드 %d개 | 지금=%d 단계=%s ====="), RunProgress->ResolvedNodeGraph.Num(),
			RunProgress->CurrentNodeIndex, *UEnum::GetValueAsString(RunProgress->GetRunPhase()));
		for (int32 NodeIndex = 0; NodeIndex < RunProgress->ResolvedNodeGraph.Num(); ++NodeIndex)
		{
			const FStageNode& Node = RunProgress->ResolvedNodeGraph[NodeIndex];
			const FString NextNodes = FString::JoinBy(Node.NextNodeIndices, TEXT(","), [](int32 NextIndex) { return FString::FromInt(NextIndex); });
			UE_LOG(LogSP, Display, TEXT("[RunDebug] %s[%d] 층=%d %s → %s"),
				NodeIndex == RunProgress->CurrentNodeIndex ? TEXT("*") : TEXT(" "), NodeIndex, Node.Depth,
				*StaticEnum<EStageType>()->GetNameStringByValue(static_cast<int64>(Node.StageType)), *NextNodes);
		}
	}));

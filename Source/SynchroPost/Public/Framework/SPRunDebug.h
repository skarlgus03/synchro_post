#pragma once

#include "CoreMinimal.h"
#include "Types/SPGameFlowStructure.h"

class UWorld;

/*
* 테스트용 런 점프 (sp.Run.* 명령, PIE 시작 시나리오 USPTestSettings가 같이 쓴다).
* 상태를 직접 덮어쓰지 않고 실제 게임 경로(사망 → 행동 끝 승패 판정, S_EnterNode)를 그대로 태운다.
* 그래야 점프한 뒤의 화면·복제가 실제 플레이와 같아 테스트 의미가 있다.
*/
namespace SPRunDebug
{
	// 진 쪽 유닛을 모두 체력 0으로 만들어 전투를 Result로 끝낸다. 전투 단계가 아니면 false
	SYNCHROPOST_API bool S_ForceCombatResult(UWorld* World, ECombatResult Result);

	// 노드로 바로 들어간다. 전투 중에는 거부한다 (전투를 먼저 끝낼 것)
	SYNCHROPOST_API bool S_JumpToNode(UWorld* World, int32 NodeIndex);

	// "3" 같은 노드 번호나 "Elite" 같은 종류 이름으로 노드를 찾는다. 없으면 INDEX_NONE
	SYNCHROPOST_API int32 FindNodeIndex(const TArray<FStageNode>& Nodes, const FString& NodeIndexOrType);

	// 이 종류의 노드 중 가장 앞쪽 층의 것. 없으면 INDEX_NONE
	SYNCHROPOST_API int32 FindFirstNodeOfType(const TArray<FStageNode>& Nodes, EStageType StageType);
}

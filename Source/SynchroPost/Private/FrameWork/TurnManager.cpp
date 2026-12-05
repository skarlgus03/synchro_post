#include "Framework/TurnManager.h"
#include "Unit/Unit.h"
#include "Unit/SkillComponent.h"
#include "Framework/TurnStateComponent.h"
#include "Framework/SPGameState.h"
#include "Framework/CombatEventComponent.h"
#include "Framework/SPGameState.h"

void UTurnManager::StartCombat(const TArray<AUnit*>& InParticipants)
{
	bCombatEndCheckPending = false;

	if (ActionFinishedHandle.IsValid() == false)
	{
		if (UCombatEventComponent* EventComp = GetCombatEventComponent())
		{
			ActionFinishedHandle = EventComp->OnActionFinishedEvent.AddUObject(this, &UTurnManager::HandleActionFinished);
		}
	}

	Participants.Reset();
	for (AUnit* Unit : InParticipants)
	{
		if (Unit)
		{
			Participants.Add(Unit);
			Unit->OnUnitRevivedEvent.AddUniqueDynamic(this, &UTurnManager::HandleUnitRevived);
			Unit->OnUnitDiedEvent.AddUniqueDynamic(this, &UTurnManager::HandleUnitDied);
			UE_LOG(LogTemp, Log, TEXT("StartCombat: 참가자 등록 - %s"), *Unit->GetName());
		}
	}
	UE_LOG(LogTemp, Log, TEXT("StartCombat: 총 %d명 등록됨"), Participants.Num());

	bCombatActive = true;
	if (UTurnStateComponent* TurnState = GetTurnStateComponent())
	{
		TurnState->S_SetCurrentRound(0);
	}

	BeginRound();
}

void UTurnManager::EndCurrentUnitTurn()
{
	UTurnStateComponent* TurnState = GetTurnStateComponent();
	if (TurnState == nullptr || TurnState->GetCurrentUnit() == nullptr)
	{
		return;
	}
	
	ActedThisRound.Add(TurnState->GetCurrentUnit());
	AdvanceToNextUnit();
}

void UTurnManager::EndCombat(ECombatResult Result)
{
	bCombatActive = false;

	if (UTurnStateComponent* TurnState = GetTurnStateComponent())
	{
		TurnState->S_SetCurrentUnit(nullptr);
	}

	OnCombatEndEvent.Broadcast(Result);
}

void UTurnManager::StartUnitTurn(AUnit* Unit)
{
	if (Unit == nullptr)
	{
		return;
	}

	UE_LOG(LogTemp, Log, TEXT("StartUnitTurn: %s의 턴 시작"), *Unit->GetName());
	
	if (UTurnStateComponent* TurnState = GetTurnStateComponent())
	{
		TurnState->S_SetCurrentUnit(Unit);
	}
}

void UTurnManager::CheckCombatEndCondition()
{
	if (bCombatActive == false)
	{
		UE_LOG(LogTemp, Log, TEXT("CheckCombatEndCondition: bCombatActive=false라서 스킵"));
		return;
	}
	bool bAnyPlayerAlive = false;
	bool bAnyEnemyAlive = false;

	for (AUnit* Unit : Participants)
	{
		if (Unit == nullptr || Unit->IsDead())
		{
			continue;
		}
		if (Unit->GetFaction() == EFaction::Player)
		{
			bAnyPlayerAlive = true;
		}
		else if (Unit->GetFaction() == EFaction::Enemy)
		{
			bAnyEnemyAlive = true;
		}
	}

	if (bAnyPlayerAlive && bAnyEnemyAlive == false)
	{
		EndCombat(ECombatResult::Victory);
	}
	else if (bAnyEnemyAlive && bAnyPlayerAlive == false)
	{
		EndCombat(ECombatResult::Defeat);
	}
}

void UTurnManager::HandleUnitRevived(AUnit* Unit)
{
	if (Unit == nullptr || ActedThisRound.Contains(Unit))
	{
		return;
	}
	
	UTurnStateComponent* TurnState = GetTurnStateComponent();
	if (TurnState == nullptr)
	{
		return;
	}

	TArray<TObjectPtr<AUnit>> PendingQueue = TurnState->GetPendingQueue();
	if (PendingQueue.Contains(Unit))
	{
		return;
	}

	PendingQueue.Add(Unit);
	PendingQueue.Sort([](const AUnit& A, const AUnit& B) {
		return A.GetSpeed() > B.GetSpeed();
		});
	TurnState->S_SetPendingQueue(PendingQueue);
}

void UTurnManager::HandleUnitDied(AUnit* Unit)
{
	UE_LOG(LogTemp, Log, TEXT("HandleUnitDied: Unit=%s"), Unit ? *Unit->GetName() : TEXT("NULL"));

	// 행동 중이면 결과가 다 정해진 뒤(행동 끝)에 판정한다
	// (같은 행동 안에서 사망 이벤트가 아직 보류 중이고, 부활 같은 후속 효과가 있을 수 있다)
	const UCombatEventComponent* EventComp = GetCombatEventComponent();
	if (EventComp && EventComp->IsInAction())
	{
		bCombatEndCheckPending = true;
		return;
	}
	CheckCombatEndCondition();
}

void UTurnManager::BeginRound()
{
	UTurnStateComponent* TurnState = GetTurnStateComponent();
	if (TurnState == nullptr)
	{
		return;
	}

	TurnState->S_SetCurrentRound(TurnState->GetCurrentRound() + 1);

	ActedThisRound.Reset();

	TArray<TObjectPtr<AUnit>> NewQueue;

	UE_LOG(LogTemp, Warning, TEXT("BeginRound: Participants=%d"), Participants.Num());
	for (AUnit* Unit : Participants)
	{
		if (IsValidParticipant(Unit))
		{
			NewQueue.Add(Unit);
		}
	}

	// 참가자가 없으면 전투 종료
	if (NewQueue.Num() == 0)
	{
		EndCombat(ECombatResult::Defeat);
		return;
	}


	NewQueue.Sort([](const AUnit& A, const AUnit& B) {
		return A.GetSpeed() > B.GetSpeed();
		});
	
	ActedThisRound.Reset();
	TurnState->S_SetPendingQueue(NewQueue);
	OnRoundStartEvent.Broadcast(GetCurrentRound());

	AdvanceToNextUnit();
}

void UTurnManager::EndRound()
{
	if (UTurnStateComponent* TurnState = GetTurnStateComponent())
	{
		OnRoundEndEvent.Broadcast(TurnState->GetCurrentRound());
	}
	if (bCombatActive)
	{
		BeginRound();
	}
}

void UTurnManager::AdvanceToNextUnit()
{
	if (bCombatActive == false)
	{
		return;
	}

	UTurnStateComponent* TurnState = GetTurnStateComponent();
	if (TurnState == nullptr)
	{
		return;
	}
	
	TArray<TObjectPtr<AUnit>> PendingQueue = TurnState->GetPendingQueue();

	// 남은 유닛이 있지만, 유효하지 않은 유닛이면 제거함.
	while (PendingQueue.Num() > 0 && IsValidParticipant(PendingQueue[0]) == false)
	{
		PendingQueue.RemoveAt(0);
	}

	// 남은 유닛이 없으면 라운드를 종료함.
	if (PendingQueue.Num() == 0)
	{
		TurnState->S_SetPendingQueue(PendingQueue);
		EndRound();
		return;
	}

	AUnit* NextUnit = PendingQueue[0];
	PendingQueue.RemoveAt(0);
	TurnState->S_SetPendingQueue(PendingQueue);

	StartUnitTurn(NextUnit);
}

bool UTurnManager::IsValidParticipant(AUnit* Unit) const
{
	return Unit != nullptr && Unit->IsDead() == false;
}

UTurnStateComponent* UTurnManager::GetTurnStateComponent() const
{
	if (GetWorld() == nullptr)
	{
		return nullptr;
	}
	ASPGameState* GS = GetWorld()->GetGameState<ASPGameState>();
	return GS ? GS->GetTurnStateComponent() : nullptr;
}

AUnit* UTurnManager::GetCurrentUnit() const
{
	UTurnStateComponent* TurnState = GetTurnStateComponent();
	return TurnState ? TurnState->GetCurrentUnit() : nullptr;
}

int32 UTurnManager::GetCurrentRound() const
{
	UTurnStateComponent* TurnState = GetTurnStateComponent();
	return TurnState ? TurnState->GetCurrentRound() : 0;
}

const TArray<AUnit*>& UTurnManager::GetPendingQueue() const
{
	static const TArray<TObjectPtr<AUnit>> EmptyQueue;
	UTurnStateComponent* TurnState = GetTurnStateComponent();
	return TurnState ? TurnState->GetPendingQueue() : EmptyQueue;
}

UCombatEventComponent* UTurnManager::GetCombatEventComponent() const
{
	const ASPGameState* SPGameState = GetWorld() ? GetWorld()->GetGameState<ASPGameState>() : nullptr;
	return SPGameState ? SPGameState->GetCombatEventComponent() : nullptr;
}

void UTurnManager::HandleActionFinished()
{
	if (bCombatEndCheckPending == false)
	{
		return;
	}
	bCombatEndCheckPending = false;
	CheckCombatEndCondition();
}

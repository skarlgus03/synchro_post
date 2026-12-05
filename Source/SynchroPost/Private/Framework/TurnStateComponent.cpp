#include "Framework/TurnStateComponent.h"
#include "Net/UnrealNetwork.h"
#include "Framework/SPGameState.h"

UTurnStateComponent* UTurnStateComponent::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	const ASPGameState* GS = World ? World->GetGameState<ASPGameState>() : nullptr;
	return GS ? GS->GetTurnStateComponent() : nullptr;
}

UTurnStateComponent::UTurnStateComponent()
{

	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void UTurnStateComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(UTurnStateComponent, CurrentUnit);
	DOREPLIFETIME(UTurnStateComponent, CurrentRound);
	DOREPLIFETIME(UTurnStateComponent, PendingQueue);
}

void UTurnStateComponent::S_SetCurrentUnit(AUnit* NewCurrentUnit)
{
	AUnit* OldUnit = CurrentUnit;
	CurrentUnit = NewCurrentUnit;

	if (OldUnit)
	{
		OnUnitTurnEndEvent.Broadcast(OldUnit);
	}
	if (CurrentUnit)
	{
		OnUnitTurnStartEvent.Broadcast(CurrentUnit);
	}
}

void UTurnStateComponent::S_SetCurrentRound(int32 NewRound)
{
	CurrentRound = NewRound;
	OnRoundChangedEvent.Broadcast(CurrentRound);
}

void UTurnStateComponent::S_SetPendingQueue(const TArray<TObjectPtr<AUnit>> NewQueue)
{
	PendingQueue = NewQueue;
	OnPendingQueueChangedEvent.Broadcast();
}

void UTurnStateComponent::OnRep_CurrentUnit(AUnit* OldCurrentUnit)
{
	if (OldCurrentUnit)
	{
		OnUnitTurnEndEvent.Broadcast(OldCurrentUnit);
	}
	if (CurrentUnit)
	{
		OnUnitTurnStartEvent.Broadcast(CurrentUnit);
	}
}

void UTurnStateComponent::OnRep_CurrentRound()
{
	OnRoundChangedEvent.Broadcast(CurrentRound);
}

void UTurnStateComponent::OnRep_PendingQueue()
{
	OnPendingQueueChangedEvent.Broadcast();
}







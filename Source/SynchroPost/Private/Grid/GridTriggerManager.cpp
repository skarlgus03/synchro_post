#include "Framework/GridManager.h"
#include "Framework/RunProgressComponent.h"
#include "Framework/TurnManager.h"
#include "Unit/Unit.h"
#include "SynchroPost.h"

bool UGridManager::CanRunTriggers() const
{
	const UWorld* World = GetWorld();
	if (World == nullptr || World->GetNetMode() == NM_Client)
	{
		return false;
	}
	const URunProgressComponent* Run = URunProgressComponent::Get(this);
	return Run && Run->GetRunPhase() == ERunPhase::Combat && Run->GetStageLoadSerial() == GridStageSerial;
}

int64 UGridManager::S_RegisterGridTrigger(UGridTriggerDataAsset* Definition, const TArray<FIntPoint>& Coordinates,
	AActor* Receiver, AUnit* Source)
{
	if (CanRunTriggers() == false || IsGridReady() == false || IsValid(Receiver) == false
		|| Receiver->GetWorld() != GetWorld() || Receiver->Implements<UGridTriggerReceiver>() == false
		|| (Source && (IsValid(Source) == false || Source->GetWorld() != GetWorld())))
	{
		return 0;
	}
	UTurnManager* Turns = GetWorld()->GetSubsystem<UTurnManager>();
	if (Turns == nullptr)
	{
		return 0;
	}

	FGridTriggerInstance Instance;
	Instance.Definition = Definition;
	Instance.Coordinates = Coordinates;
	Instance.Source = Source;
	Instance.Receiver = Receiver;
	// 전투 단계 방송은 StartCombat의 라운드 초기화보다 먼저 온다.
	const int32 Round = Turns->GetCurrentUnit() ? Turns->GetCurrentRound() : 1;
	const int64 Handle = GridTriggers.Add(*GetTileGrid(), MoveTemp(Instance), GridStageSerial, Round);
	if (Handle != 0 && Definition->Events.Contains(EGridTriggerEvent::OccupancyChanged))
	{
		// 등록 중의 등록도 수신자 호출 스택을 재귀적으로 늘리지 않는다.
		PendingInitialChecks.Add(Handle);
		if (bWalking == false && bDispatching == false)
		{
			FlushOccupancyChanges();
		}
	}
	return GridTriggers.Contains(Handle) ? Handle : 0;
}

bool UGridManager::S_RemoveGridTrigger(int64 Handle)
{
	return GetWorld() && GetWorld()->GetNetMode() != NM_Client && GridTriggers.Remove(Handle);
}

void UGridManager::HandleGridRoundEnd(int32 Round)
{
	GridTriggers.Prune(Round);
}

void UGridManager::HandleGridCombatEnd(ECombatResult Result)
{
	GridStageSerial = INDEX_NONE;
	GridTriggers.Reset();
	PendingInitialChecks.Reset();
	OriginalOccupantByCoord.Reset();
}

void UGridManager::RecordOccupant(const FIntPoint& Coord)
{
	if (GridTriggers.IsEmpty() == false && OriginalOccupantByCoord.Contains(Coord) == false)
	{
		OriginalOccupantByCoord.Add(Coord, GetOccupantAt(Coord));
	}
}

void UGridManager::FlushOccupancyChanges()
{
	// 발판이 문을 열어 점유가 또 바뀔 수 있다. 한 번에 변경된 칸들을 합쳐 처리한다.
	constexpr int32 MaxPasses = 16;
	for (int32 Pass = 0; OriginalOccupantByCoord.IsEmpty() == false || PendingInitialChecks.IsEmpty() == false; ++Pass)
	{
		if (Pass >= MaxPasses)
		{
			UE_LOG(LogSP, Warning, TEXT("[GridTrigger] 점유 변경 연쇄 중단 | 횟수=%d"), Pass);
			OriginalOccupantByCoord.Reset();
			PendingInitialChecks.Reset();
			break;
		}

		TArray<FIntPoint> Changed;
		for (const auto& Pair : OriginalOccupantByCoord)
		{
			if (Pair.Value.Get() != GetOccupantAt(Pair.Key))
			{
				Changed.Add(Pair.Key);
			}
		}
		OriginalOccupantByCoord.Reset();
		TArray<int64> Handles = GridTriggers.Collect(Changed);
		for (int64 Handle : PendingInitialChecks)
		{
			Handles.AddUnique(Handle);
		}
		PendingInitialChecks.Reset();
		Handles.Sort();
		DispatchTriggers(Handles, EGridTriggerEvent::OccupancyChanged, nullptr,
			FIntPoint::NoneValue, FIntPoint::NoneValue, [] {});
	}
}

void UGridManager::DispatchTriggers(const TArray<int64>& Handles, EGridTriggerEvent Event, AUnit* Unit,
	FIntPoint From, FIntPoint To, TFunctionRef<void()> BeforeAction)
{
	TGuardValue<bool> Guard(bDispatching, true);
	auto CanContinue = [this, Unit, To, Event]()
	{
		return CanRunTriggers() && (Event == EGridTriggerEvent::OccupancyChanged
			|| (IsValid(Unit) && Unit->IsDead() == false && Unit->GetGridPosition() == To && GetUnitAt(To) == Unit));
	};
	GridTriggers.Dispatch(Handles, Event, Unit, From, To, bWalking ? &ActivatedThisMove : nullptr,
		CanContinue, [&BeforeAction](AActor* Receiver, const FGridTriggerContext& Context)
		{
			BeforeAction();
			return IGridTriggerReceiver::Execute_ReceiveGridTrigger(Receiver, Context);
		});
}

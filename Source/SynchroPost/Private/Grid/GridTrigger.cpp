#include "Grid/GridTrigger.h"
#include "Grid/Tile.h"
#include "Skill/SkillTargetRules.h"
#include "Unit/Unit.h"

int64 FGridTriggerRegistry::Add(const FTileGrid& Grid, FGridTriggerInstance Instance, int32 StageSerial, int32 Round)
{
	const UGridTriggerDataAsset* Data = Instance.Definition;
	if (IsValid(Data) == false || Data->Events.IsEmpty() || Data->ActivationLimit < 0 || Data->DurationRounds < 0
		|| Instance.Coordinates.IsEmpty() || Instance.Receiver.IsValid() == false || StageSerial < 0
		|| (Data->bExpireOnSourceDeath && (Instance.Source.IsValid() == false || Instance.Source->IsDead()))
		|| (Data->Target != EGridTriggerTarget::Any && Instance.Source.IsValid() == false))
	{
		return 0;
	}

	TArray<FIntPoint> Unique;
	for (const FIntPoint& Coord : Instance.Coordinates)
	{
		if (Grid.IsValidCoord(Coord) == false)
		{
			return 0;
		}
		Unique.AddUnique(Coord);
	}
	Instance.Coordinates = MoveTemp(Unique);
	if (Instance.Source.IsValid())
	{
		Instance.SourceFaction = Instance.Source->GetFaction();
	}
	Instance.Remaining = Data->ActivationLimit;
	if (Data->DurationRounds > 0)
	{
		Instance.LastRound = FMath::Max(Round, 1) - 1 + Data->DurationRounds;
	}

	const int64 Handle = (static_cast<int64>(StageSerial) << 32) | ++NextId;
	for (const FIntPoint& Coord : Instance.Coordinates)
	{
		HandlesByCoord.FindOrAdd(Coord).Add(Handle);
	}
	InstanceByHandle.Add(Handle, MoveTemp(Instance));
	return Handle;
}

bool FGridTriggerRegistry::Remove(int64 Handle)
{
	FGridTriggerInstance Instance;
	if (InstanceByHandle.RemoveAndCopyValue(Handle, Instance) == false)
	{
		return false;
	}
	for (const FIntPoint& Coord : Instance.Coordinates)
	{
		TArray<int64>& Handles = HandlesByCoord.FindChecked(Coord);
		Handles.Remove(Handle);
		if (Handles.IsEmpty())
		{
			HandlesByCoord.Remove(Coord);
		}
	}
	return true;
}

void FGridTriggerRegistry::Reset()
{
	InstanceByHandle.Reset();
	HandlesByCoord.Reset();
}

void FGridTriggerRegistry::Prune(int32 EndedRound, const ULevel* RemovedLevel)
{
	TArray<int64> Expired;
	for (const auto& Pair : InstanceByHandle)
	{
		const FGridTriggerInstance& Instance = Pair.Value;
		AActor* Receiver = Instance.Receiver.Get();
		if (Receiver == nullptr || (RemovedLevel && Receiver->GetLevel() == RemovedLevel)
			|| (Instance.LastRound > 0 && Instance.LastRound <= EndedRound)
			|| (Instance.Definition->bExpireOnSourceDeath
				&& (Instance.Source.IsValid() == false || Instance.Source->IsDead())))
		{
			Expired.Add(Pair.Key);
		}
	}
	for (int64 Handle : Expired)
	{
		Remove(Handle);
	}
}

TArray<int64> FGridTriggerRegistry::Collect(const TArray<FIntPoint>& Coordinates) const
{
	TArray<int64> Candidates;
	for (const FIntPoint& Coord : Coordinates)
	{
		if (const TArray<int64>* Handles = HandlesByCoord.Find(Coord))
		{
			for (int64 Handle : *Handles)
			{
				Candidates.AddUnique(Handle);
			}
		}
	}
	Candidates.Sort();
	return Candidates;
}

void FGridTriggerRegistry::Dispatch(const TArray<int64>& Candidates, EGridTriggerEvent Event, AUnit* Unit,
	FIntPoint From, FIntPoint To, TSet<int64>* Activated, TFunctionRef<bool()> CanContinue,
	TFunctionRef<bool(AActor*, const FGridTriggerContext&)> Execute)
{
	for (const int64 Handle : Candidates)
	{
		if (CanContinue() == false)
		{
			return;
		}
		FGridTriggerInstance* Instance = InstanceByHandle.Find(Handle);
		if (Instance == nullptr || Instance->bExecuting)
		{
			continue;
		}
		UGridTriggerDataAsset* Data = Instance->Definition;
		AUnit* Source = Instance->Source.Get();
		AActor* Receiver = Instance->Receiver.Get();
		if (Receiver == nullptr || (Data->bExpireOnSourceDeath && (Source == nullptr || Source->IsDead())))
		{
			Remove(Handle);
			continue;
		}
		if (Data->Events.Contains(Event) == false || (Data->bOncePerMovement && Activated && Activated->Contains(Handle)))
		{
			continue;
		}
		if (Data->bBoundaryOnly && ((Event == EGridTriggerEvent::UnitEnter && Instance->Coordinates.Contains(From))
			|| (Event == EGridTriggerEvent::UnitExit && Instance->Coordinates.Contains(To))))
		{
			continue;
		}
		if (Event != EGridTriggerEvent::OccupancyChanged && Data->Target != EGridTriggerTarget::Any)
		{
			const ETargetRelation Relation = SkillTargetRules::GetRelation(Unit, Source, Instance->SourceFaction);
			const bool bAlly = Relation == ETargetRelation::Ally || Relation == ETargetRelation::Self;
			if (Data->Target == EGridTriggerTarget::Ally ? bAlly == false : Relation != ETargetRelation::Enemy)
			{
				continue;
			}
		}

		FGridTriggerContext Context;
		Context.Handle = Handle;
		Context.Definition = Data;
		Context.Source = Source;
		Context.Unit = Unit;
		Context.Event = Event;
		Context.From = From;
		Context.To = To;
		Context.Coordinates = Instance->Coordinates;

		// 수신자가 등록부를 바꾸거나 자신을 해제할 수 있다.
		Instance->bExecuting = true;
		const bool bAccepted = Execute(Receiver, Context);
		Instance = InstanceByHandle.Find(Handle);
		if (Instance == nullptr)
		{
			continue;
		}
		Instance->bExecuting = false;
		if (bAccepted)
		{
			if (Activated)
			{
				Activated->Add(Handle);
			}
			if (Instance->Remaining > 0 && --Instance->Remaining == 0)
			{
				Remove(Handle);
			}
		}
	}
}

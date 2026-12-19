
#include "Framework/GridManager.h"
#include "Grid/TileMapDataAsset.h"
#include "Unit/GridMoveComponent.h"
#include "Unit/Unit.h"
#include "Framework/SPGameState.h"
#include "Framework/RunProgressComponent.h"
#include "Framework/TurnManager.h"
#include "Grid/GridStateComponent.h"
#include "SynchroPost.h"
#include "HAL/IConsoleManager.h"
#include "Engine/World.h"
#include "Engine/Level.h"

// 테스트용: 칸 효과 붙이기/떼기. 서버(리슨 서버) 창에서 실행해야 복제된다
static void TileEffectCommand(const TArray<FString>& Args, UWorld* World, bool bAdd)
{
    if (World == nullptr || World->GetNetMode() == NM_Client)
    {
        UE_LOG(LogSP, Warning, TEXT("[TileEffect] 서버 창에서 실행할 것"));
        return;
    }
    if (Args.Num() < 3)
    {
        UE_LOG(LogSP, Warning, TEXT("[TileEffect] 사용법: X Y Tag [Duration]"));
        return;
    }

    UGridManager* Grid = World->GetSubsystem<UGridManager>();
    const FGameplayTag Tag = FGameplayTag::RequestGameplayTag(FName(*Args[2]), /*ErrorIfNotFound*/ false);
    if (Grid == nullptr || Tag.IsValid() == false)
    {
        UE_LOG(LogSP, Warning, TEXT("[TileEffect] 그리드 없음 또는 등록되지 않은 태그: %s"), *Args[2]);
        return;
    }

    const FIntPoint Coord(FCString::Atoi(*Args[0]), FCString::Atoi(*Args[1]));
    if (bAdd)
    {
        const int32 Duration = (Args.Num() >= 4) ? FCString::Atoi(*Args[3]) : -1;
        Grid->AddTileEffect(Coord, Tag, Duration);
    }
    else
    {
        Grid->RemoveTileEffect(Coord, Tag);
    }
}

static FAutoConsoleCommandWithWorldAndArgs GTileEffectAdd(
    TEXT("sp.TileEffect.Add"),
    TEXT("칸에 효과를 붙인다. sp.TileEffect.Add X Y Tag [Duration]"),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
        {
            TileEffectCommand(Args, World, true);
        }));

static FAutoConsoleCommandWithWorldAndArgs GTileEffectRemove(
    TEXT("sp.TileEffect.Remove"),
    TEXT("칸에서 효과를 뗀다. sp.TileEffect.Remove X Y Tag"),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
        {
            TileEffectCommand(Args, World, false);
        }));


void UGridManager::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);

    // 레벨이 빠지기 시작할 때 불린다 (UWorld::RemoveFromWorld의 BeginRemoval). 액터 EndPlay보다 앞이다
    PreLevelRemovedHandle = FWorldDelegates::PreLevelRemovedFromWorld.AddUObject(this, &UGridManager::HandlePreLevelRemovedFromWorld);
}

void UGridManager::Deinitialize()
{
    FWorldDelegates::PreLevelRemovedFromWorld.Remove(PreLevelRemovedHandle);
    PreLevelRemovedHandle.Reset();
    TriggerListByCoord.Reset();
	GridTriggers.Reset();

    Super::Deinitialize();
}

bool UGridManager::IsGridReady() const
{
    const FTileGrid* Grid = GetTileGrid();
    return Grid && Grid->IsComplete();
}

void UGridManager::HandlePreLevelRemovedFromWorld(ULevel* Level, UWorld* World)
{
    if (World != GetWorld())
    {
        return;
    }

    // Level이 nullptr이면 월드의 모든 레벨이 빠진다 (UEngine 쪽 월드 정리)
    int32 RemovedCount = 0;
	if (Level == nullptr)
	{
		GridTriggers.Reset();
	}
	else
	{
		GridTriggers.Prune(0, Level);
	}
    for (auto It = TriggerListByCoord.CreateIterator(); It; ++It)
    {
        RemovedCount += It.Value().Triggers.RemoveAll([Level](const TScriptInterface<ITileTrigger>& Trigger)
            {
                const UObject* TriggerObject = Trigger.GetObject();
                return Level == nullptr || IsValid(TriggerObject) == false || TriggerObject->GetTypedOuter<ULevel>() == Level;
            });
        if (It.Value().Triggers.Num() == 0)
        {
            It.RemoveCurrent();
        }
    }

    if (RemovedCount > 0)
    {
        UE_LOG(LogSP, Log, TEXT("[Grid] 빠지는 레벨의 트리거 정리 | 레벨=%s 개수=%d"), *GetNameSafe(Level), RemovedCount);
    }
}

void UGridManager::LoadGrid(UTileMapDataAsset* StageData)
{
    if (StageData == nullptr)
    {
        return;
    }
    UGridStateComponent* GridState = GetGridStateComponent();
    if (GridState == nullptr)
    {
        return;
    }

	GridTriggers.Reset();
	OriginalOccupantByCoord.Reset();
	PendingInitialChecks.Reset();
	const URunProgressComponent* Run = URunProgressComponent::Get(this);
	GridStageSerial = Run ? Run->GetStageLoadSerial() : INDEX_NONE;
	if (UTurnManager* Turns = GetWorld()->GetSubsystem<UTurnManager>())
	{
		Turns->OnRoundEndEvent.AddUniqueDynamic(this, &UGridManager::HandleGridRoundEnd);
		Turns->OnCombatEndEvent.AddUniqueDynamic(this, &UGridManager::HandleGridCombatEnd);
	}

    // 치수 기록과 그리드 생성을 한 곳에서 한다
    GridState->S_InitializeGrid(StageData->GridWidth, StageData->GridHeight, StageData->TileSize, StageData->GridOrigin);

    FTileGrid& Grid = GridState->GetTileGridMutable();

    for (const FTileSpawnInfo& SpecialTile : StageData->SpecialTiles)
    {
        Grid.SetTileType(SpecialTile.Coordinate, SpecialTile.TileType);
    }

    for (const FIntPoint& WallCoord : StageData->WallTiles)
    {
        Grid.AddTileEffect(WallCoord, SPTags::Tile::Effect::Wall, -1);
    }

    // 서버(호스트)에서는 OnRep이 안 불리니까 직접 알려줌
    GridState->OnTileGridUpdatedEvent.Broadcast();
}

AUnit* UGridManager::GetUnitAt(const FIntPoint& Coord) const
{
	return Cast<AUnit>(GetOccupantAt(Coord));
}

bool UGridManager::IsWalkable(const FIntPoint& Coord) const
{
    FTileGrid* Grid = GetTileGrid();
	const FTile* Tile = Grid ? Grid->Find(Coord) : nullptr;
	return Tile && Tile->IsWalkable();
}

void UGridManager::SetUnitAt(const FIntPoint& Coord, AUnit* Unit)
{
    if (Unit)
    {
        Unit->SetGridPosition(Coord);

        if (Unit->OnUnitDiedEvent.IsAlreadyBound(this, &UGridManager::HandleUnitDied) == false)
        {
            Unit->OnUnitDiedEvent.AddDynamic(this, &UGridManager::HandleUnitDied);
		}
    }
	SetOccupantAt(Coord, Unit);
}

void UGridManager::ClearUnitAt(const FIntPoint& Coord)
{
	ClearOccupantAt(Coord);
}

AActor* UGridManager::GetOccupantAt(const FIntPoint& Coord) const
{
    FTileGrid* Grid = GetTileGrid();
    const FTile* Tile = Grid ? Grid->Find(Coord) : nullptr;
	return Tile ? Tile->OccupyingActor : nullptr;
}

void UGridManager::SetOccupantAt(const FIntPoint& Coord, AActor* Occupant)
{
    if (FTileGrid* Grid = GetTileGrid())
    {
		RecordOccupant(Coord);
        Grid->SetOccupantAt(Coord, Occupant);
		if (bWalking == false && bDispatching == false)
		{
			FlushOccupancyChanges();
		}
    }
}

void UGridManager::ClearOccupantAt(const FIntPoint& Coord)
{
	SetOccupantAt(Coord, nullptr);
}


void UGridManager::SetTileType(const FIntPoint& Coord, ETileType NewType)
{
    if (FTileGrid* Grid = GetTileGrid())
    {
        Grid->SetTileType(Coord, NewType);
    }
}

void UGridManager::AddTileEffect(const FIntPoint& Coord, FGameplayTag EffectTag, int32 Duration)
{
    if (FTileGrid* Grid = GetTileGrid())
    {
        Grid->AddTileEffect(Coord, EffectTag, Duration);
    }
}

void UGridManager::RemoveTileEffect(const FIntPoint& Coord, FGameplayTag EffectTag)
{
    if (FTileGrid* Grid = GetTileGrid())
    {
        Grid->RemoveTileEffect(Coord, EffectTag);
    }
}

TMap<FGameplayTag, TArray<FIntPoint>> UGridManager::GetTileEffectTiles() const
{
    TMap<FGameplayTag, TArray<FIntPoint>> Result;
    for (const FTile& Tile : GetAllTiles())
    {
        for (const FTileEffectEntry& Effect : Tile.TileEffects)
        {
            Result.FindOrAdd(Effect.EffectTag).Add(Tile.Coordinate);
        }
    }
    return Result;
}

void UGridManager::MoveUnitAt(const FIntPoint& ToCoord, AUnit* Unit)
{
	FTileGrid* Grid = GetTileGrid();
	if (IsValid(Unit) == false || Grid == nullptr || Grid->IsValidCoord(ToCoord) == false)
	{
		return;
	}
	const FIntPoint FromCoord = Unit->GetGridPosition();
	if (GetUnitAt(FromCoord) == Unit)
	{
		RecordOccupant(FromCoord);
		Grid->ClearOccupantAt(FromCoord);
	}
	RecordOccupant(ToCoord);
	Grid->SetOccupantAt(ToCoord, Unit);
	Unit->SetGridPosition(ToCoord);
	if (bWalking == false && bDispatching == false)
	{
		FlushOccupancyChanges();
	}
}

TArray<FMoveStep> UGridManager::MoveUnitAlongPath(AUnit* Unit, const TArray<FIntPoint>& Path)
{
	// 기존 BP 호출자는 반환된 구간을 직접 사용한다. 이동력은 기존처럼 호출자가 관리한다.
	TArray<FMoveStep> Steps;
	S_WalkPath(Unit, Path, [] {}, [&Steps](const FMoveStep& Step)
	{
		Steps.Add(Step);
	});
	return Steps;
}

int32 UGridManager::S_WalkPath(AUnit* Unit, const TArray<FIntPoint>& Path, TFunctionRef<void()> SpendPoint,
	TFunctionRef<void(const FMoveStep&)> Emit)
{
	if (bWalking || bDispatching || GetWorld()->GetNetMode() == NM_Client || IsValid(Unit) == false || Unit->HasAuthority() == false
		|| Unit->IsDead() || Path.IsEmpty() || GetUnitAt(Unit->GetGridPosition()) != Unit)
	{
		return 0;
	}

	TGuardValue<bool> Guard(bWalking, true);
	ActivatedThisMove.Reset();
	const bool bCombatMove = CanRunTriggers();
	const int32 Stage = GridStageSerial;
	const FIntPoint Start = Unit->GetGridPosition();
	FIntPoint Current = Start;
	TArray<FIntPoint> Waypoints = { Start };
	int32 Walked = 0;
	auto StillMoving = [&]()
	{
		return IsValid(Unit) && Unit->IsDead() == false && Unit->GetGridPosition() == Current
			&& GetUnitAt(Current) == Unit && Stage == GridStageSerial && (bCombatMove == false || CanRunTriggers());
	};
	auto FlushSegment = [&]()
	{
		if (Waypoints.Num() >= 2)
		{
			FMoveStep Segment;
			Segment.Waypoints = MoveTemp(Waypoints);
			Waypoints = { Current };
			Emit(Segment);
		}
	};

	for (const FIntPoint& Next : Path)
	{
		if (StillMoving() == false || IsWalkable(Next) == false)
		{
			break;
		}
		const UGridMoveComponent* Movement = Unit->GetGridMoveComponent();
		if (Movement && Movement->CanMove() == false)
		{
			break;
		}
		const FIntPoint From = Current;
		Current = Next;
		MoveUnitAt(Current, Unit);
		SpendPoint();
		++Walked;
		Waypoints.Add(Current);

		// 같은 걸음 중 추가된 등록은 다음 걸음부터 검사한다.
		const FTileTriggerList* OldList = TriggerListByCoord.Find(Current);
		const FTileTriggerList Legacy = OldList ? *OldList : FTileTriggerList{};
		if (GridTriggers.IsEmpty() == false)
		{
			const TArray<int64> Exits = GridTriggers.Collect({ From });
			const TArray<int64> Entries = GridTriggers.Collect({ Current });
			DispatchTriggers(Exits, EGridTriggerEvent::UnitExit, Unit, From, Current, FlushSegment);
			DispatchTriggers(Entries, EGridTriggerEvent::UnitEnter, Unit, From, Current, FlushSegment);
		}

		for (const TScriptInterface<ITileTrigger>& Trigger : Legacy.Triggers)
		{
			if (StillMoving() == false)
			{
				break;
			}
			if (IsValid(Trigger.GetObject()) == false)
			{
				continue;
			}
			FlushSegment();
			FCombatEventTarget Result = ITileTrigger::Execute_OnUnitEnter(Trigger.GetObject(), Unit);
			if (Result.Target.IsValid())
			{
				FMoveStep Step;
				Step.StepType = EMoveStepType::Trigger;
				Step.From = Current;
				Step.To = Current;
				Step.Trigger = Trigger;
				Step.Result = Result;
				Emit(Step);
			}
		}
	}

	FlushSegment();
	FlushOccupancyChanges();
	if (Walked > 0 && StillMoving())
	{
		DispatchTriggers(GridTriggers.Collect({ Current }), EGridTriggerEvent::MovementFinished,
			Unit, Start, Current, [] {});
		FlushOccupancyChanges();
	}
	ActivatedThisMove.Reset();
	return Walked;
}

void UGridManager::AddTileTrigger(const FIntPoint& Coord, TScriptInterface<ITileTrigger> Trigger)
{
    TriggerListByCoord.FindOrAdd(Coord).Triggers.AddUnique(Trigger);
}

void UGridManager::RemoveTileTrigger(const FIntPoint& Coord, TScriptInterface<ITileTrigger> Trigger)
{
    if (FTileTriggerList* Found = TriggerListByCoord.Find(Coord))
    {
        Found->Triggers.Remove(Trigger);
        if (Found->Triggers.Num() == 0)
        {
            TriggerListByCoord.Remove(Coord);
        }
    }
}

FIntPoint UGridManager::WorldLocationToCoord(const FVector& WorldLocation) const
{
    FTileGrid* Grid = GetTileGrid();
    if (Grid == nullptr || Grid->IsInitialized() == false)
    {
        UE_LOG(LogSP, Error, TEXT("[Grid] 초기화되지 않은 그리드에 좌표 변환 시도"));
		return FIntPoint::ZeroValue;
    }

	return Grid->WorldToCoord(WorldLocation);
}

void UGridManager::HandleUnitDied(AUnit* Unit)
{
    if (Unit == nullptr)
    {
        return;
    }

	GridTriggers.Prune();
	if (GetUnitAt(Unit->GetGridPosition()) == Unit)
	{
		ClearUnitAt(Unit->GetGridPosition());
	}
}

TArray<FIntPoint> UGridManager::GetTilesOfType(ETileType Type) const
{
    TArray<FIntPoint> Result;
    FTileGrid* Grid = GetTileGrid();
    if (Grid == nullptr)
    {
        return Result;
    }

    for (const FTile& Tile : Grid->Entries)
    {
        if (Tile.TileType == Type)
        {
            Result.Add(Tile.Coordinate);
        }
    }
    return Result;
}

FGridReachability UGridManager::GetReachableTiles(const FIntPoint& Start, int32 MaxRange) const
{
    FGridReachability Result;
    Result.DistanceFromStart.Add(Start, 0);

    TQueue<FIntPoint> Frontier;
    Frontier.Enqueue(Start);

    static const TArray<FIntPoint> Directions = {
        FIntPoint(1, 0), FIntPoint(-1, 0), FIntPoint(0, 1), FIntPoint(0, -1)
    };

    FIntPoint Current;
    while (Frontier.Dequeue(Current))
    {
        const int32 CurrentDist = Result.DistanceFromStart[Current];
        if (CurrentDist >= MaxRange)
        {
            continue;
        }

        for (const FIntPoint& Dir : Directions)
        {
            const FIntPoint Next = Current + Dir;

            if (Result.DistanceFromStart.Contains(Next))
            {
                continue;
            }

            if (IsWalkable(Next) == false || GetUnitAt(Next) != nullptr)
            {
                continue;
            }

            Result.DistanceFromStart.Add(Next, CurrentDist + 1);
            Frontier.Enqueue(Next);
        }
    }

    return Result;
}

TArray<FIntPoint> UGridManager::FindPath(const FIntPoint& Start, const FIntPoint& Destination, int32 MaxRange) const
{
    TArray<FIntPoint> Path;

    if (IsWalkable(Destination) == false || GetUnitAt(Destination) != nullptr)
    {
        return Path; // 목적지 자체가 막혀있음
    }

    TMap<FIntPoint, int32> GScore;
    TMap<FIntPoint, FIntPoint> CameFrom;
    TSet<FIntPoint> OpenSet;
    TSet<FIntPoint> ClosedSet;

    GScore.Add(Start, 0);
    OpenSet.Add(Start);

	// 방향 벡터: 상하좌우
    static const TArray<FIntPoint> Directions = {
        FIntPoint(1, 0), FIntPoint(-1, 0), FIntPoint(0, 1), FIntPoint(0, -1)
    };

    // 목적지 방향 휴리스틱 + 직선 이탈 페널티(대각선처럼 보이게 하는 핵심)
    auto Heuristic = [&](const FIntPoint& Coord) -> float
        {
            const int32 Manhattan = FMath::Abs(Coord.X - Destination.X) + FMath::Abs(Coord.Y - Destination.Y);

            const int32 Dx1 = Coord.X - Destination.X;
            const int32 Dy1 = Coord.Y - Destination.Y;
            const int32 Dx2 = Start.X - Destination.X;
            const int32 Dy2 = Start.Y - Destination.Y;
            const float Cross = FMath::Abs(Dx1 * Dy2 - Dx2 * Dy1);

            return Manhattan + Cross * 0.001f; // 0.001은 "동률일 때만 영향" 주기 위한 아주 작은 가중치
        };

    while (OpenSet.Num() > 0)
    {
        // OpenSet에서 FScore가 가장 낮은 노드를 선택
        FIntPoint Current;
        float BestFScore = TNumericLimits<float>::Max();
        for (const FIntPoint& Candidate : OpenSet)
        {
            const float F = GScore[Candidate] + Heuristic(Candidate);
            if (F < BestFScore)
            {
                BestFScore = F;
                Current = Candidate;
            }
        }

        // 목적지에 도착했으면 경로를 복원한다.
        if (Current == Destination)
        {
            FIntPoint Node = Current;
            Path.Add(Node);
			// 경로 복원: CameFrom를 따라가면서 경로를 역순으로 구성
            while (const FIntPoint* Parent = CameFrom.Find(Node))
            {
                Node = *Parent;
                Path.Add(Node);
            }
			// 경로를 뒤집어서 시작점에서 목적지로 가는 순서로 만든다.
            Algo::Reverse(Path);
            Path.RemoveAt(0); // Start 제외

			// 경로 길이가 MaxRange를 초과하면 빈 배열 반환
            return (Path.Num() <= MaxRange) ? Path : TArray<FIntPoint>();
        }

		// 방문할 후보에서 제거하고, 이미 방문한 것으로 표시
        OpenSet.Remove(Current);
        ClosedSet.Add(Current);

		// 현재 노드의 GScore가 MaxRange 이상이면 더 이상 진행하지 않는다.
        const int32 CurrentG = GScore[Current];
        if (CurrentG >= MaxRange)
        {
            continue;
        }

		// 현재 노드의 이웃 노드를 탐색
        for (const FIntPoint& Dir : Directions)
        {
            const FIntPoint Next = Current + Dir;

            // 이미 탐색했거나, 못가는 타일이면 건너뜀.
            if (ClosedSet.Contains(Next) || IsWalkable(Next) == false)
            {
                continue;
            }

            const int32 TentativeG = CurrentG + 1;

			// 만약 이웃 노드가 GScore에 없거나(안 가본 곳), 더 짧은 경로를 찾았으면 업데이트
            if (GScore.Contains(Next) == false || TentativeG < GScore[Next])
            {
                GScore.Add(Next, TentativeG);
                CameFrom.Add(Next, Current);
                OpenSet.Add(Next);
            }
        }
    }

    return Path; // 못 찾음 (빈 배열)
}

FVector UGridManager::GetTileWorldLocation(const FIntPoint& Coord) const
{
    FTileGrid* Grid = GetTileGrid();
	return Grid ? Grid->CoordToWorld(Coord) : FVector::ZeroVector;
}

FTileGrid* UGridManager::GetTileGrid() const
{
    if (GetWorld() == nullptr)
    {
        return nullptr;
    }
    ASPGameState* GS = GetWorld()->GetGameState<ASPGameState>();
    if (GS == nullptr || GS->GetGridStateComponent() == nullptr)
    {
        return nullptr;
    }
    return &GS->GetGridStateComponent()->GetTileGridMutable();
}

UGridStateComponent* UGridManager::GetGridStateComponent() const
{
    if (GetWorld() == nullptr)
    {
        return nullptr;
    }
    ASPGameState* GS = GetWorld()->GetGameState<ASPGameState>();
    return GS ? GS->GetGridStateComponent() : nullptr;
}

float UGridManager::GetTileSize() const
{
    const FTileGrid* Grid = GetTileGrid();

    if (Grid == nullptr || Grid->IsInitialized() == false)
    {
        UE_LOG(LogSP, Error, TEXT("[Grid] 초기화되지 않은 그리드에 타일 크기 조회 시도"));
        return 0.0f;
	}
    return Grid->GetGridTileSize();
}

TArray<FIntPoint> UGridManager::GetObstacleTiles() const
{
    TArray<FIntPoint> Result;

    for (const FTile& Tile : GetAllTiles())
    {
		const bool bWall = Tile.HasEffectTag(SPTags::Tile::Effect::Wall);
        const bool bObstacleActor = Tile.OccupyingActor && Tile.OccupyingActor->IsA<AUnit>() == false;
        if (bWall || bObstacleActor)
        {
            Result.Add(Tile.Coordinate);
        }
    }
	return Result;
}

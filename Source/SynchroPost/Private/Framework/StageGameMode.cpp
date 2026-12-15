#include "Framework/StageGameMode.h"
#include "Framework/RunProgressComponent.h"
#include "Framework/GridManager.h"
#include "GameFlow/StageDataAsset.h"
#include "Unit/Unit.h"
#include "Engine/StaticMeshActor.h"
#include "Components/StaticMeshComponent.h"
#include "Algo/RandomShuffle.h"
#include "Framework/SynchroPostSettings.h"
#include "Framework/SPPlayerState.h"
#include "Slot/UnitSlot.h"
#include "Slot/UnitSlotComponent.h"
#include "Framework/SPGameState.h"
#include "Framework/TurnManager.h"
#include "Framework/SPPlayerController.h"
#include "Types/SynchroPostTypes.h"
#include "Grid/GridObstacle.h"
#include "Grid/ObstacleDataAsset.h"
#include "Framework/CombatEventComponent.h"
#include "Types/SPCombatEventStructure.h"
#include "Framework/SPTestSettings.h"
#include "Framework/SPRunDebug.h"
#include "SynchroPost.h"
#include "HAL/IConsoleManager.h"
#include "Engine/Engine.h"

void AStageGameMode::AssembleCurrentStage()
{
	URunProgressComponent* RunProgress = URunProgressComponent::Get(this);
	if (RunProgress == nullptr || RunProgress->ResolvedNodeGraph.IsValidIndex(RunProgress->CurrentNodeIndex) == false)
	{
		return;
	}

	const FStageNode& Node = RunProgress->ResolvedNodeGraph[RunProgress->CurrentNodeIndex];
	UStageDataAsset* StageData = Node.StageData.LoadSynchronous();
	if (StageData == nullptr)
	{
		return;
	}

	ULevel* StageLevel = RunProgress->GetCurrentStageLevel();

	AssembleCommon(StageData, StageLevel);

	if (const UCombatStageDataAsset* CombatStageData = Cast<UCombatStageDataAsset>(StageData))
	{
		AssembleCombat(Node, CombatStageData, StageLevel);
	}
}

void AStageGameMode::PostLogin(APlayerController* NewPlayer)
{
	Super::PostLogin(NewPlayer);


	if (URunProgressComponent* RunProgress = URunProgressComponent::Get(this))
	{
		if (RunProgress->ResolvedNodeGraph.Num() == 0)
		{
			GetWorldTimerManager().SetTimerForNextTick(this, &AStageGameMode::StartTestRun);
		}
	}
}


void AStageGameMode::StartTestRun()
{
	SpawnPartyForRun();

	URunProgressComponent* RunProgress = URunProgressComponent::Get(this);
	if (RunProgress == nullptr)
	{
		return;
	}
	RunProgress->S_GenerateFloor(TestFloorDataAsset);

	const USPTestSettings* TestSettings = GetDefault<USPTestSettings>();

	int32 StartNodeIndex = 0;
	if (TestSettings->bOverrideStartStage)
	{
		const int32 FoundNodeIndex = SPRunDebug::FindFirstNodeOfType(RunProgress->ResolvedNodeGraph, TestSettings->StartStageType);
		if (FoundNodeIndex == INDEX_NONE)
		{
			UE_LOG(LogSP, Warning, TEXT("[TestStart] 이 층에 %s 노드가 없어 0번에서 시작한다"),
				*UEnum::GetValueAsString(TestSettings->StartStageType));
		}
		else
		{
			StartNodeIndex = FoundNodeIndex;
		}
	}

	// 자동 준비는 각 창의 컨트롤러가 이 CVar를 읽는다. PIE는 창들이 한 프로세스라 여기서 켜면 모든 창에 적용된다
	// (끄면 꺼진 값으로 되돌려, 지난 PIE에서 켠 값이 에디터를 끌 때까지 남지 않게 한다)
	if (IConsoleVariable* AutoReadyCVar = IConsoleManager::Get().FindConsoleVariable(TEXT("sp.Deploy.AutoReady")))
	{
		AutoReadyCVar->Set(TestSettings->bAutoReady ? 1 : 0, ECVF_SetByCode);
	}

	// 단계 알림을 받으려면 노드에 들어가기 전에 바인딩해야 한다
	if (TestSettings->bAutoWinFirstCombat)
	{
		RunProgress->OnRunPhaseChangedEvent.AddUniqueDynamic(this, &AStageGameMode::HandleRunPhaseChangedForTest);
	}

	UE_LOG(LogSP, Log, TEXT("[TestStart] 런 시작 | 시작 노드=%d 자동 준비=%d 첫 전투 승리=%d 시작 명령=%d개"),
		StartNodeIndex, TestSettings->bAutoReady, TestSettings->bAutoWinFirstCombat, TestSettings->StartCommands.Num());
	RunProgress->S_EnterNode(StartNodeIndex);

	// 파티·층·노드가 정해진 뒤에 실행한다 (sp.Item.Give, sp.Unit.SetHealth처럼 슬롯 유닛을 찾는 명령)
	for (const FString& Command : TestSettings->StartCommands)
	{
		if (Command.TrimStartAndEnd().IsEmpty())
		{
			continue;
		}
		UE_LOG(LogSP, Log, TEXT("[TestStart] 시작 명령: %s"), *Command);
		GEngine->Exec(GetWorld(), *Command);
	}
}

void AStageGameMode::HandleRunPhaseChangedForTest(ERunPhase NewPhase)
{
	if (NewPhase != ERunPhase::Combat)
	{
		return;
	}
	if (URunProgressComponent* RunProgress = URunProgressComponent::Get(this))
	{
		RunProgress->OnRunPhaseChangedEvent.RemoveDynamic(this, &AStageGameMode::HandleRunPhaseChangedForTest);
	}

	// Combat 알림은 S_TryStartCombat이 턴 매니저를 시작하기 전에 온다 → 전투가 시작된 다음 틱에 끝낸다
	GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		UE_LOG(LogSP, Log, TEXT("[TestStart] 첫 전투 바로 승리"));
		SPRunDebug::S_ForceCombatResult(GetWorld(), ECombatResult::Victory);
	}));
}

void AStageGameMode::SpawnPartyForRun()
{
	ASPGameState* SPGameState = GetGameState<ASPGameState>();
	if (SPGameState == nullptr || SPGameState->GetUnitSlotComponent() == nullptr)
	{
		UE_LOG(LogTemp, Warning, TEXT("SpawnPartyForRun: GameState 또는 UnitSlotComponent가 없음"));
		return;
	}

	SPGameState->GetUnitSlotComponent()->EnsureSlotsInitialized();

	const USynchroPostSettings* Settings = GetDefault<USynchroPostSettings>();
	UE_LOG(LogTemp, Log, TEXT("SpawnPartyForRun: TestParty 개수=%d, UnitSlots 개수=%d"),
		Settings->TestParty.Num(), SPGameState->GetUnitSlotComponent()->GetUnitSlots().Num());

	int32 SlotIndex = 0;
	for (const TSoftObjectPtr<UUnitDataAsset>& UnitDataPtr : Settings->TestParty)
	{
		UUnitDataAsset* UnitData = UnitDataPtr.LoadSynchronous();
		if (UnitData == nullptr)
		{
			UE_LOG(LogTemp, Warning, TEXT("SpawnPartyForRun: [%d] UnitData 로드 실패"), SlotIndex);
			continue;
		}

		UUnitSlot* Slot = SPGameState->GetUnitSlotComponent()->GetUnitSlotByIndex(SlotIndex);
		if (Slot == nullptr)
		{
			UE_LOG(LogTemp, Warning, TEXT("SpawnPartyForRun: [%d] 슬롯이 없음"), SlotIndex);
			continue;
		}

		AUnit* NewUnit = GetWorld()->SpawnActor<AUnit>(AUnit::StaticClass());
		UE_LOG(LogTemp, Log, TEXT("SpawnPartyForRun: [%d] SpawnActor 결과=%s"), SlotIndex, NewUnit ? *NewUnit->GetName() : TEXT("NULL"));

		if (NewUnit)
		{
			NewUnit->InitializeUnit(UnitData);
			NewUnit->SetFaction(EFaction::Player);
			Slot->SetUnit(NewUnit);
		}
		++SlotIndex;
	}

	// 슬롯은 유닛이 있는 것만 나눈다 → 유닛을 넣은 뒤 다시 나눈다 (호스트 접속 때는 아직 유닛이 없었다)
	S_RedistributeSlots();
}

void AStageGameMode::AssembleCommon(const UStageDataAsset* StageData, ULevel* StageLevel)
{
	SpawnProps(StageData, StageLevel);
	SpawnEntities(StageData, StageLevel);
	SpawnExits(StageData, StageLevel);
}

void AStageGameMode::AssembleCombat(const FStageNode& Node, const UCombatStageDataAsset* CombatStageData, ULevel* StageLevel)
{
	UGridManager* GridManager = GetWorld()->GetSubsystem<UGridManager>();
	if (GridManager == nullptr)
	{
		return;
	}

	UE_LOG(LogTemp, Log, TEXT("LoadGrid: TileMap"));
	GridManager->LoadGrid(CombatStageData->TileMap);

	SpawnObstacles(GridManager, CombatStageData->TileMap->Obstacles, StageLevel);

	TArray<AUnit*> Allies = PlaceAllyUnits(GridManager);
	TArray<AUnit*> Enemies = SpawnEnemies(GridManager, Node.ResolvedEnemyComposition, StageLevel);
	
	TArray<AUnit*> AllParticipants;
	AllParticipants.Append(Enemies);
	AllParticipants.Append(Allies);

	if (UTurnManager* TurnManager = GetWorld()->GetSubsystem<UTurnManager>())
	{
		TurnManager->OnCombatEndEvent.AddUniqueDynamic(this, &AStageGameMode::HandleCombatEnd);
	}
	if (URunProgressComponent* RunProgress = URunProgressComponent::Get(this))
	{
		RunProgress->S_SetStageParticipants(AllParticipants);
	}
}

void AStageGameMode::SpawnProps(const UStageDataAsset* StageData, ULevel* StageLevel)
{
	FActorSpawnParameters SpawnParams;
	SpawnParams.OverrideLevel = StageLevel;

	for (const FPropSlotInfo& Slot : StageData->PropSlots)
	{
		UStaticMesh* Mesh = Slot.Mesh.LoadSynchronous();
		if (Mesh == nullptr)
		{
			continue;
		}

		AStaticMeshActor* PropActor = GetWorld()->SpawnActor<AStaticMeshActor>(AStaticMeshActor::StaticClass(), Slot.Transform, SpawnParams);
		if (PropActor)
		{
			UStaticMeshComponent* MeshComp = PropActor->GetStaticMeshComponent();
			MeshComp->SetMobility(EComponentMobility::Movable);
			MeshComp->SetStaticMesh(Mesh);
		}
	}
}

void AStageGameMode::SpawnEntities(const UStageDataAsset* StageData, ULevel* StageLevel)
{
	FActorSpawnParameters SpawnParams;
	SpawnParams.OverrideLevel = StageLevel;

	for (const FEntitySlotInfo& Slot : StageData->EntitySlots)
	{
		UClass* EntityClass = Slot.ActorClass.LoadSynchronous();
		if (EntityClass == nullptr)
		{
			continue;
		}

		GetWorld()->SpawnActor<AActor>(EntityClass, Slot.Transform, SpawnParams);
	}
}

void AStageGameMode::SpawnExits(const UStageDataAsset* StageData, ULevel* StageLevel)
{
	FActorSpawnParameters SpawnParams;
	SpawnParams.OverrideLevel = StageLevel;

	for (const FExitSlotInfo& Slot : StageData->ExitSlots)
	{
		UStaticMesh* Mesh = Slot.Mesh.LoadSynchronous();
		if (Mesh == nullptr)
		{
			continue;
		}

		AStaticMeshActor* ExitActor = GetWorld()->SpawnActor<AStaticMeshActor>(AStaticMeshActor::StaticClass(), Slot.Transform, SpawnParams);
		if (ExitActor)
		{
			UStaticMeshComponent* MeshComp = ExitActor->GetStaticMeshComponent();
			MeshComp->SetMobility(EComponentMobility::Movable);
			MeshComp->SetStaticMesh(Mesh);
		}
	}
}

TArray<AUnit*> AStageGameMode::SpawnEnemies(UGridManager* GridManager, const TArray<FEnemySpawnInfo>& Composition, ULevel* StageLevel)
{
	TArray<AUnit*> SpawnedEnemies;
	TArray<FIntPoint> SpawnCoords = GridManager->GetTilesOfType(ETileType::EnemySpawnPoint);
	Algo::RandomShuffle(SpawnCoords);

	if (SpawnCoords.Num() < Composition.Num())
	{
		UE_LOG(LogTemp, Warning, TEXT("적 스폰 포인트(%d)가 스폰할 적 수(%d)보다 적음"), SpawnCoords.Num(), Composition.Num());
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.OverrideLevel = StageLevel;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	int32 SpawnIndex = 0;
	for (const FEnemySpawnInfo& Enemy : Composition)
	{
		if (Enemy.UnitData == nullptr || SpawnCoords.IsValidIndex(SpawnIndex) == false)
		{
			UE_LOG(LogTemp, Warning, TEXT("SpawnEnemies: 인덱스 %d 스킵 (UnitData=%s, CoordValid=%s)"),
				SpawnIndex, Enemy.UnitData ? TEXT("있음") : TEXT("NULL"),
				SpawnCoords.IsValidIndex(SpawnIndex) ? TEXT("true") : TEXT("false"));

			continue;
		}
		const FIntPoint& Coord = SpawnCoords[SpawnIndex];
		AUnit* EnemyUnit = GetWorld()->SpawnActor<AUnit>(AUnit::StaticClass(), FTransform(GridManager->GetTileWorldLocation(Coord)), SpawnParams);

		UE_LOG(LogTemp, Log, TEXT("SpawnEnemies: [%d] SpawnActor 결과=%s, Coord=(%d,%d)"),
			SpawnIndex, EnemyUnit ? *EnemyUnit->GetName() : TEXT("NULL"), Coord.X, Coord.Y);


		if (EnemyUnit)
		{
			EnemyUnit->InitializeUnit(Enemy.UnitData);
			EnemyUnit->SetFaction(EFaction::Enemy);
			EnemyUnit->SnapToTile(Coord);
			GridManager->SetUnitAt(Coord, EnemyUnit);
			SpawnedEnemies.Add(EnemyUnit);
		}
		++SpawnIndex;
	}
	
	UE_LOG(LogTemp, Log, TEXT("SpawnEnemies: 최종 스폰된 적 수=%d"), SpawnedEnemies.Num());


	return SpawnedEnemies;
}

void AStageGameMode::SpawnObstacles(UGridManager* GridManager, const TArray<FObstacleSpawnInfo>& ObstacleInfos, ULevel* StageLevel)
{
	FActorSpawnParameters SpawnParams;
	SpawnParams.OverrideLevel = StageLevel;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	for (const FObstacleSpawnInfo& Info : ObstacleInfos)
	{
		if (Info.ObstacleData == nullptr)
		{
			continue;
		}

		TSubclassOf<AGridObstacle> ClassToSpawn = Info.ObstacleData->ObstacleClass;
		if (ClassToSpawn == nullptr)
		{
			ClassToSpawn = AGridObstacle::StaticClass();
		}

		const FTransform SpawnTransform(GridManager->GetTileWorldLocation(Info.Coordinate));
		AGridObstacle* NewObstacle = GetWorld()->SpawnActor<AGridObstacle>(ClassToSpawn, SpawnTransform, SpawnParams);
		if (NewObstacle)
		{
			NewObstacle->InitializeObstacle(Info);
			GridManager->SetOccupantAt(Info.Coordinate, NewObstacle);
		}
	}
}


TArray<AUnit*> AStageGameMode::PlaceAllyUnits(UGridManager* GridManager)
{
	TArray<FIntPoint> SpawnCoords = GridManager->GetTilesOfType(ETileType::SpawnPoint);
	Algo::RandomShuffle(SpawnCoords);

	ASPGameState* SPGameState = GetGameState<ASPGameState>();
	if (SPGameState == nullptr)
	{
		return {};
	}

	// 모든 플레이어의 슬롯에서 유닛을 가져와서 아군 유닛 리스트를 생성
	TArray<AUnit*> AllyUnits;
	for (UUnitSlot* Slot : SPGameState->GetUnitSlotComponent()->GetUnitSlots())
	{
		if (Slot && Slot->GetCurrentUnit())
		{
			AllyUnits.Add(Slot->GetCurrentUnit());
		}
	}


	if (SpawnCoords.Num() < AllyUnits.Num())
	{
		UE_LOG(LogTemp, Warning, TEXT("아군 스폰 포인트(%d)가 아군 수(%d)보다 적음"), SpawnCoords.Num(), AllyUnits.Num());
	}

	const URunProgressComponent* RunProgress = URunProgressComponent::Get(this);
	const int32 StageSerial = RunProgress ? RunProgress->GetStageLoadSerial() : 0;

	int32 Index = 0;
	for (AUnit* Ally : AllyUnits)
	{
		if (SpawnCoords.IsValidIndex(Index) == false)
		{
			break;
		}
		Ally->S_PlaceForStage(StageSerial, SpawnCoords[Index]);
		GridManager->SetUnitAt(SpawnCoords[Index], Ally);
		++Index;
	}
	return AllyUnits;
}

void AStageGameMode::HandleCombatEnd(ECombatResult Result)
{
	URunProgressComponent* RunProgress = URunProgressComponent::Get(this);

	// 전투 타임라인의 마지막 장면. 행동 끝에서 판정하므로 그 행동의 이벤트는 이미 다 나갔다
	ASPGameState* SPGameState = GetGameState<ASPGameState>();
	if (SPGameState && SPGameState->GetCombatEventComponent() && RunProgress)
	{
		FCombatEndPayload Payload;
		Payload.Result = Result;
		Payload.StageSerial = RunProgress->GetStageLoadSerial();

		FCombatEvent Event;
		Event.Payload = FInstancedStruct::Make(Payload);
		SPGameState->GetCombatEventComponent()->PushEvent(Event);
	}

	if (RunProgress)
	{
		// 보스처럼 다음 노드가 없는 노드에서 이기면 런 클리어. (보스 여부가 아니라 "갈 곳이 있나"로 판단)
		if (Result == ECombatResult::Victory && RunProgress->GetReachableNodeIndices().IsEmpty() == false)
		{
			RunProgress->S_SetRunPhase(ERunPhase::NodeSelect);
		}
		else
		{
			RunProgress->S_EndRun(Result);
		}
	}
}
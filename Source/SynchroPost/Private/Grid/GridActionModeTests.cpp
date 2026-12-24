#include "Grid/GridActionMode.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Framework/CombatEventComponent.h"
#include "Framework/GridManager.h"
#include "Framework/RunProgressComponent.h"
#include "Framework/SPGameState.h"
#include "Framework/SPPlayerController.h"
#include "Framework/SPPlayerState.h"
#include "Grid/GridStateComponent.h"
#include "Grid/TileMapDataAsset.h"
#include "GridVisual/GridVisualizer.h"
#include "Misc/AutomationTest.h"
#include "Slot/UnitSlot.h"
#include "Slot/UnitSlotComponent.h"
#include "Tests/AutomationCommon.h"
#include "Types/SPGameplayTags.h"
#include "Unit/Unit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFreeDeployTest, "SynchroPost.Deploy.FreePlacement",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFreeDeployTest::RunTest(const FString& Parameters)
{
	FTestWorldWrapper Fixture;
	if (Fixture.CreateTestWorld(EWorldType::Game) == false)
	{
		Fixture.ForwardErrorMessages(this);
		return false;
	}
	UWorld* World = Fixture.GetTestWorld();
	World->InitializeActorsForPlay(FURL());
	ASPGameState* State = World->SpawnActor<ASPGameState>();
	World->SetGameState(State);
	URunProgressComponent* Run = State->GetRunProgressComponent();
	Run->StageLoadSerial = 2;
	Run->LocallyShownSerial = 2;
	Run->S_SetRunPhase(ERunPhase::Deploy);

	UGridManager* Grid = World->GetSubsystem<UGridManager>();
	Grid->LoadGrid(NewObject<UTileMapDataAsset>());
	const FIntPoint Start(0, 0), OtherStart(1, 0), Target(2, 0), Wall(3, 0), Normal(4, 0);
	for (const FIntPoint& Coord : { Start, OtherStart, Target, Wall })
	{
		Grid->SetTileType(Coord, ETileType::SpawnPoint);
	}
	Grid->AddTileEffect(Wall, SPTags::Tile::Effect::Wall);

	auto AddPlayer = [&](const FIntPoint& Coord)
	{
		ASPPlayerController* PC = World->SpawnActor<ASPPlayerController>();
		ASPPlayerState* PS = World->SpawnActor<ASPPlayerState>();
		PC->SetPlayerState(PS);
		AUnit* Unit = World->SpawnActor<AUnit>(Grid->GetTileWorldLocation(Coord), FRotator::ZeroRotator);
		UUnitSlotComponent* Slots = State->GetUnitSlotComponent();
		UUnitSlot* Slot = NewObject<UUnitSlot>(Slots);
		Slots->GetUnitSlots().Add(Slot);
		Slot->SetUnit(Unit);
		Slot->SetOwnerPlayerState(PS);
		Grid->SetUnitAt(Coord, Unit);
		return PC;
	};
	ASPPlayerController* First = AddPlayer(Start);
	ASPPlayerController* Second = AddPlayer(OtherStart);
	AUnit* Unit = Grid->GetUnitAt(Start);
	AUnit* Other = Grid->GetUnitAt(OtherStart);
	ASPPlayerState* Owner = First->GetPlayerState<ASPPlayerState>();
	ASPPlayerState* Peer = Second->GetPlayerState<ASPPlayerState>();
	TestEqual(TEXT("Two connected players"), State->PlayerArray.Num(), 2);
	State->GetCombatEventComponent()->SetDebugSkipPresentation(true);
	Run->S_SetStageParticipants({ Unit, Other });
	Run->S_RequestSetReady(First, 2, true);
	TestTrue(TEXT("Waiting for second player"), Run->IsPlayerReady(Owner) && Run->GetRunPhase() == ERunPhase::Deploy);

	// 실제 점유 알림으로 고스트와 호버가 바뀌는지 본다. 테스트 월드에는 마우스와 BP가 없다.
	State->GetGridStateComponent()->OnTileGridUpdatedEvent.AddUniqueDynamic(Second, &ASPPlayerController::HandleTileGridUpdated);
	AGridVisualizer* Visualizer = World->SpawnActor<AGridVisualizer>();
	UStaticMesh* Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
	if (TestNotNull(TEXT("Grid plane"), Plane) == false || TestNotNull(TEXT("Visualizer"), Visualizer) == false)
	{
		return false;
	}
	Visualizer->GridMesh->SetStaticMesh(Plane);
	Second->GridVisualizer = Visualizer;
	Second->LastHoveredCoord = Target;
	UDeployActionMode* Mode = NewObject<UDeployActionMode>(Second);
	Mode->InitializeDeployment(Other, Second, 2);
	Second->EnterActionMode(Mode);
	const FGridPreview& Before = Visualizer->CurrentPreview;
	TestTrue(TEXT("Only free spawn selectable"), Before.RangeTiles.Num() == 1 && Mode->IsValidTarget(Target));
	TestTrue(TEXT("Ghost without path"), Before.Ghost.IsSet() && Before.PathTiles.IsEmpty());

	Run->S_RequestPlaceUnit(First, 1, Unit, Target);
	Run->S_RequestPlaceUnit(First, 2, Other, Target);
	for (const FIntPoint& Coord : { Start, OtherStart, Wall, Normal, FIntPoint::NoneValue })
	{
		Run->S_RequestPlaceUnit(First, 2, Unit, Coord);
	}
	TestTrue(TEXT("Rejected requests preserve position and ready"), Run->IsPlayerReady(Owner)
		&& Grid->GetUnitAt(Start) == Unit && Grid->GetUnitAt(OtherStart) == Other && Grid->IsWalkable(Target));

	// 배치가 먼저 도착하면 첫 플레이어의 준비가 풀려 두 번째 준비만으로 시작되지 않는다.
	Run->S_RequestPlaceUnit(First, 2, Unit, Target);
	TestTrue(TEXT("Stationary cursor picks up arriving unit"), Second->GetHoveredUnit() == Unit && Unit->IsHovered());
	TestTrue(TEXT("Grid notification replaces ghost with free start"), Visualizer->CurrentPreview.RangeTiles.Contains(Start)
		&& Visualizer->CurrentPreview.Ghost.IsSet() == false && Visualizer->CurrentPreview.TargetTile.IsSet() == false);
	Run->S_RequestSetReady(Second, 2, true);
	TestTrue(TEXT("Placement before final ready keeps deployment open"), Run->GetRunPhase() == ERunPhase::Deploy);
	Run->S_RequestPlaceUnit(Second, 2, Other, Target);
	TestTrue(TEXT("First wins"), Grid->IsWalkable(Start) && Grid->GetUnitAt(Target) == Unit
		&& Grid->GetUnitAt(OtherStart) == Other && Unit->GetGridPosition() == Target);
	TestTrue(TEXT("Placement applied"), Unit->GetActorLocation().Equals(Unit->GetStandLocation(Target)));
	TestFalse(TEXT("Mover unready"), Run->IsPlayerReady(Owner));
	TestTrue(TEXT("Peer still ready"), Run->IsPlayerReady(Peer));
	Run->S_RequestPlaceUnit(First, 2, Unit, Start);
	TestTrue(TEXT("Vacated tile loses hover and regains ghost"), Second->GetHoveredTarget() == nullptr
		&& Unit->IsHovered() == false && Visualizer->CurrentPreview.Ghost.IsSet() && Visualizer->CurrentPreview.Ghost->Coord == Target);
	State->GetUnitSlotComponent()->S_SetSlotOwner(1, Owner);
	TestFalse(TEXT("Lost slot cancels mode"), Mode->CanContinue());
	Second->ExitActionMode();
	State->GetUnitSlotComponent()->S_SetSlotOwner(1, Peer);
	Run->S_RequestPlaceUnit(First, 2, Unit, Target);
	TestTrue(TEXT("Passive hover follows placement"), Second->GetHoveredUnit() == Unit && Unit->IsHovered());
	TestTrue(TEXT("Moving another player does not unset peer ready"), Run->IsPlayerReady(Peer));

	// 반대로 마지막 준비가 먼저 도착하면 실제 전투 전환 뒤 늦은 배치를 거부한다.
	Run->S_RequestSetReady(First, 2, true);
	TestTrue(TEXT("Last ready starts combat"), Run->GetRunPhase() == ERunPhase::Combat);
	Run->S_RequestPlaceUnit(First, 2, Unit, Start);
	TestTrue(TEXT("Late placement preserves combat position and readiness"), Grid->GetUnitAt(Target) == Unit
		&& Grid->IsWalkable(Start) && Run->IsPlayerReady(Owner) && Run->IsPlayerReady(Peer));
	return true;
}
#endif

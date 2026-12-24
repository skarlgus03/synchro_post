#include "Grid/GridActionMode.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Framework/GridManager.h"
#include "Framework/RunProgressComponent.h"
#include "Framework/SPGameState.h"
#include "Framework/SPPlayerController.h"
#include "Framework/SPPlayerState.h"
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
	Run->S_SetStageParticipants({ Unit, Other });
	Owner->S_SetReadyStageSerial(2);
	Peer->S_SetReadyStageSerial(2);

	UDeployActionMode* Mode = NewObject<UDeployActionMode>(Second);
	Mode->InitializeDeployment(Other, Second, 2);
	FGridPreview Before;
	Mode->BuildPreview(Target, Before);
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

	Run->S_RequestPlaceUnit(First, 2, Unit, Target);
	Run->S_RequestPlaceUnit(Second, 2, Other, Target);
	TestTrue(TEXT("First wins"), Grid->IsWalkable(Start) && Grid->GetUnitAt(Target) == Unit
		&& Grid->GetUnitAt(OtherStart) == Other && Unit->GetGridPosition() == Target);
	TestTrue(TEXT("Placement applied"), Unit->GetActorLocation().Equals(Unit->GetStandLocation(Target)));
	TestFalse(TEXT("Mover unready"), Run->IsPlayerReady(Owner));
	TestTrue(TEXT("Peer still ready"), Run->IsPlayerReady(Peer));
	FGridPreview After;
	Mode->BuildPreview(Target, After);
	TestTrue(TEXT("Peer now sees vacated tile"), After.RangeTiles.Contains(Start) && After.Ghost.IsSet() == false);
	State->GetUnitSlotComponent()->S_SetSlotOwner(1, Owner);
	TestFalse(TEXT("Lost slot cancels mode"), Mode->CanContinue());
	Run->S_SetRunPhase(ERunPhase::Combat);
	Run->S_RequestPlaceUnit(First, 2, Unit, Start);
	TestTrue(TEXT("Combat rejects placement"), Grid->GetUnitAt(Target) == Unit);
	return true;
}
#endif

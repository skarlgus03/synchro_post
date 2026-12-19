#include "Grid/GridTrigger.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Grid/Tile.h"
#include "Misc/AutomationTest.h"
#include "Tests/AutomationCommon.h"
#include "Framework/GridManager.h"
#include "Framework/SPGameState.h"
#include "Framework/CombatEventComponent.h"
#include "Grid/TileMapDataAsset.h"
#include "Unit/Unit.h"
#include "Unit/UnitStatDataAsset.h"
#include "Unit/GridMoveComponent.h"
#include "Unit/StatComponent.h"
#include "Types/SPGameplayTags.h"

namespace GridTriggerTests
{
	const FIntPoint A(0, 0);
	const FIntPoint B(1, 0);
	const FIntPoint C(2, 0);

	struct FFixture
	{
		FTileGrid Grid;
		FGridTriggerRegistry Registry;
		FGridTriggerInstance Instance;
		TSet<int64> Activated;

		FFixture()
		{
			Grid.SetDimensions(5, 4, 100.f, FVector::ZeroVector);
			Instance.Definition = NewObject<UGridTriggerDataAsset>();
			Instance.Definition->Events.Add(EGridTriggerEvent::UnitEnter);
			Instance.Receiver = GetMutableDefault<AActor>();
			Instance.Coordinates = { B, C };
		}

		int64 Add(int32 Stage = 1)
		{
			return Registry.Add(Grid, Instance, Stage, 3);
		}

		void Enter(FIntPoint From, FIntPoint To, TFunctionRef<bool(AActor*, const FGridTriggerContext&)> Execute)
		{
			Registry.Dispatch(Registry.Collect({ To }), EGridTriggerEvent::UnitEnter, nullptr,
				From, To, &Activated, [] { return true; }, Execute);
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGridTriggerAreaTest, "SynchroPost.GridTrigger.Area",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGridTriggerAreaTest::RunTest(const FString& Parameters)
{
	using namespace GridTriggerTests;
	FFixture Test;
	Test.Instance.Coordinates.Reset();
	for (int32 X = 0; X < 5; ++X)
	{
		for (int32 Y = 0; Y < 3; ++Y)
		{
			Test.Instance.Coordinates.Emplace(X, Y);
		}
	}
	Test.Instance.Coordinates.Add(B);
	Test.Instance.Coordinates.Emplace(5, 0);
	TestEqual(TEXT("Bad coordinate rejects entire area"), Test.Add(), int64(0));
	TestTrue(TEXT("No partial registration"), Test.Registry.Collect({ B }).IsEmpty());
	Test.Instance.Coordinates.Pop();
	Test.Instance.Definition->ActivationLimit = 1;
	const int64 Handle = Test.Add();
	TestTrue(TEXT("Valid handle"), Handle != 0);
	TestEqual(TEXT("One handle across tiles"), Test.Registry.Collect({ B, C }).Num(), 1);
	int32 Attempts = 0;
	auto Fire = [&](AActor*, const FGridTriggerContext& Context)
	{
		TestEqual(TEXT("Unique tiles"), Context.Coordinates.Num(), 15);
		return ++Attempts == 2;
	};
	Test.Enter(A, B, Fire);
	TestTrue(TEXT("Rejected attempt retains charge"), Test.Registry.Contains(Handle));
	Test.Enter(B, C, Fire);
	Test.Enter(C, B, Fire);
	TestEqual(TEXT("One acceptance consumes the entire area"), Attempts, 2);
	TestTrue(TEXT("Index cleared"), Test.Registry.Collect(Test.Instance.Coordinates).IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGridTriggerPolicyTest, "SynchroPost.GridTrigger.Policies",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGridTriggerPolicyTest::RunTest(const FString& Parameters)
{
	using namespace GridTriggerTests;
	FFixture Test;
	Test.Instance.Definition->Events.Add(EGridTriggerEvent::UnitExit);
	Test.Instance.Definition->Events.Add(EGridTriggerEvent::MovementFinished);
	Test.Instance.Definition->bBoundaryOnly = true;
	Test.Instance.Definition->bOncePerMovement = true;
	Test.Add();
	int32 Count = 0;
	auto Accept = [&](AActor*, const FGridTriggerContext&) { ++Count; return true; };
	Test.Enter(B, C, Accept);
	TestEqual(TEXT("Inside to inside skipped"), Count, 0);
	Test.Enter(A, B, Accept);
	Test.Enter(A, B, Accept);
	TestEqual(TEXT("Reentry in one move"), Count, 1);
	Test.Activated.Reset();
	Test.Registry.Dispatch(Test.Registry.Collect({ B }), EGridTriggerEvent::UnitExit, nullptr, B, C,
		&Test.Activated, [] { return true; }, Accept);
	TestEqual(TEXT("Internal exit skipped"), Count, 1);
	Test.Registry.Dispatch(Test.Registry.Collect({ B }), EGridTriggerEvent::UnitExit, nullptr, B, A,
		&Test.Activated, [] { return true; }, Accept);
	TestEqual(TEXT("Exit on next move"), Count, 2);
	Test.Activated.Reset();
	Test.Registry.Dispatch(Test.Registry.Collect({ C }), EGridTriggerEvent::MovementFinished, nullptr, B, C,
		&Test.Activated, [] { return true; }, Accept);
	TestEqual(TEXT("Finish inside"), Count, 3);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGridTriggerMutationTest, "SynchroPost.GridTrigger.Mutation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGridTriggerMutationTest::RunTest(const FString& Parameters)
{
	using namespace GridTriggerTests;
	FFixture Test;
	const int64 First = Test.Add();
	const int64 Second = Test.Add();
	int32 Calls = 0;
	int64 NewHandle = 0;
	Test.Enter(A, B, [&](AActor*, const FGridTriggerContext& Context)
	{
		++Calls;
		TestEqual(TEXT("Registration order"), Context.Handle, First);
		Test.Registry.Remove(Second);
		Test.Enter(A, B, [&](AActor*, const FGridTriggerContext&) { ++Calls; return true; });
		Test.Registry.Remove(First);
		NewHandle = Test.Add();
		return true;
	});
	TestEqual(TEXT("No reentry, removed and newly added skipped"), Calls, 1);
	TestFalse(TEXT("Double remove"), Test.Registry.Remove(First));
	TestTrue(TEXT("New registration preserved"), Test.Registry.Contains(NewHandle));
	Test.Registry.Reset();
	const int64 NextStage = Test.Add(2);
	TestFalse(TEXT("Stale handle ignored"), Test.Registry.Remove(NewHandle));
	TestTrue(TEXT("Next stage unaffected"), Test.Registry.Contains(NextStage));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGridTriggerPlateTest, "SynchroPost.GridTrigger.Plates",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGridTriggerPlateTest::RunTest(const FString& Parameters)
{
	using namespace GridTriggerTests;
	FFixture Test;
	Test.Instance.Definition->Events = { EGridTriggerEvent::OccupancyChanged };
	Test.Instance.Definition->DurationRounds = 2;
	Test.Add();
	int32 Calls = 0;
	auto Accept = [&](AActor*, const FGridTriggerContext&) { ++Calls; return true; };
	Test.Enter(A, B, Accept);
	TestEqual(TEXT("Entry is not occupancy"), Calls, 0);
	Test.Registry.Dispatch(Test.Registry.Collect({ B, C }), EGridTriggerEvent::OccupancyChanged, nullptr,
		A, A, nullptr, [] { return true; }, Accept);
	TestEqual(TEXT("One check per pair"), Calls, 1);
	Test.Registry.Prune(3);
	TestFalse(TEXT("Second round still active"), Test.Registry.IsEmpty());
	Test.Registry.Prune(4);
	TestTrue(TEXT("Expires after second round"), Test.Registry.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGridTriggerMovementTest, "SynchroPost.GridTrigger.Movement",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGridTriggerMovementTest::RunTest(const FString& Parameters)
{
	using namespace GridTriggerTests;
	FTestWorldWrapper Fixture;
	if (Fixture.CreateTestWorld(EWorldType::Game) == false)
	{
		Fixture.ForwardErrorMessages(this);
		return false;
	}
	UWorld* World = Fixture.GetTestWorld();
	World->InitializeActorsForPlay(FURL());
	ASPGameState* State = World->SpawnActor<ASPGameState>();
	UGridManager* Grid = World->GetSubsystem<UGridManager>();
	if (TestNotNull(TEXT("Game state"), State) == false || TestNotNull(TEXT("Grid"), Grid) == false)
	{
		return false;
	}
	World->SetGameState(State);
	State->GetCombatEventComponent()->SetDebugSkipPresentation(true);
	Grid->LoadGrid(NewObject<UTileMapDataAsset>());
	AUnit* Unit = World->SpawnActor<AUnit>();
	if (TestNotNull(TEXT("Moving unit"), Unit) == false)
	{
		return false;
	}
	Unit->DispatchBeginPlay();
	UUnitStatDataAsset* Stats = NewObject<UUnitStatDataAsset>();
	Stats->BaseStats.Add(SPTags::Stat::Combat::Primary::Speed, 100);
	Stats->ResistanceData = NewObject<UUnitResistanceDataAsset>();
	Unit->GetStatComponent()->InitializeStats(Stats, 1);
	Grid->SetUnitAt(A, Unit);
	UGridMoveComponent* Movement = Unit->GetGridMoveComponent();
	Movement->RefillMovePoint();
	const int32 Initial = Movement->GetCurrentMovePoint();
	TestTrue(TEXT("Two steps available"), Initial >= 2);
	TestFalse(TEXT("Reject occupied destination"), Movement->RequestMove(A));
	TestEqual(TEXT("No cost on rejection"), Movement->GetCurrentMovePoint(), Initial);
	TestTrue(TEXT("Move two tiles"), Movement->RequestMove(C));
	TestEqual(TEXT("Two steps charged"), Movement->GetCurrentMovePoint(), Initial - 2);
	TestTrue(TEXT("Only destination occupied"), Grid->GetUnitAt(C) == Unit && Grid->IsWalkable(A) && Grid->IsWalkable(B));

	int32 Spent = 0;
	TArray<FIntPoint> Segment;
	const int32 Walked = Grid->S_WalkPath(Unit, { B, A }, [&]()
	{
		++Spent;
		Grid->SetOccupantAt(A, State);
	}, [&](const FMoveStep& Step) { Segment = Step.Waypoints; });
	TestEqual(TEXT("New obstacle stops remaining path"), Walked, 1);
	TestEqual(TEXT("No charge for blocked step"), Spent, 1);
	TestTrue(TEXT("Segment matches actual stop"), Segment == TArray<FIntPoint>{ C, B });
	TestTrue(TEXT("Blocked tile preserved"), Grid->GetOccupantAt(A) == State && Grid->GetUnitAt(B) == Unit);
	return true;
}
#endif

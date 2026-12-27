#include "Skill/AutoTrigger.h"
#include "Skill/AutoTriggerTestReceiver.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Framework/CombatEventComponent.h"
#include "Framework/GridManager.h"
#include "Framework/RunProgressComponent.h"
#include "Framework/SPGameState.h"
#include "Framework/TurnManager.h"
#include "GameFramework/PlayerState.h"
#include "Grid/TileMapDataAsset.h"
#include "Misc/AutomationTest.h"
#include "Misc/DataValidation.h"
#include "Skill/CombatCondition.h"
#include "Skill/CombatHitArea.h"
#include "Skill/CombatIncident.h"
#include "Skill/CombatValue.h"
#include "Skill/Effect_HealthChange.h"
#include "Skill/Effect_State.h"
#include "Skill/SkillActivation.h"
#include "Skill/SkillAimRule.h"
#include "Skill/SkillDataAsset.h"
#include "Skill/SkillInstance.h"
#include "Skill/Step_Wait.h"
#include "Slot/UnitSlot.h"
#include "Slot/UnitSlotComponent.h"
#include "StatusEffect/StatusEffectDataAsset.h"
#include "StatusEffect/StatusEffect_Buff.h"
#include "Tests/AutomationCommon.h"
#include "Types/SPGameplayTags.h"
#include "Unit/GridMoveComponent.h"
#include "Unit/SkillComponent.h"
#include "Unit/StatComponent.h"
#include "Unit/StateComponent.h"
#include "Unit/Unit.h"
#include "Unit/UnitDataAsset.h"
#include "Unit/UnitResistanceDataAsset.h"
#include "Unit/UnitStatDataAsset.h"

namespace AutoTriggerTests
{
	const FGameplayTag Passive() { return SPTags::Skill::Slot::Unit::Passive; }
	const FGameplayTag Skill1() { return SPTags::Skill::Slot::Unit::Skill1; }
	const FGameplayTag Skill2() { return SPTags::Skill::Slot::Unit::Skill2; }
	const FGameplayTag AP() { return SPTags::Skill::Resource::AP; }

	// 그리드 위의 유닛들과 진행 중인 전투. 스킬을 다 넣은 뒤 Start를 부른다
	struct FFixture
	{
		FTestWorldWrapper WorldWrapper;
		UGridManager* Grid = nullptr;
		UTurnManager* Turns = nullptr;
		UCombatEventComponent* Events = nullptr;
		ASPGameState* State = nullptr;
		TArray<AUnit*> Units;
		TMap<AUnit*, UUnitDataAsset*> DataByUnit;

		bool Setup(FAutomationTestBase& Test)
		{
			if (WorldWrapper.CreateTestWorld(EWorldType::Game) == false)
			{
				WorldWrapper.ForwardErrorMessages(&Test);
				return false;
			}
			UWorld* World = WorldWrapper.GetTestWorld();
			World->InitializeActorsForPlay(FURL());
			State = World->SpawnActor<ASPGameState>();
			World->SetGameState(State);
			Events = State->GetCombatEventComponent();
			Events->SetDebugSkipPresentation(true);
			Turns = World->GetSubsystem<UTurnManager>();
			Grid = World->GetSubsystem<UGridManager>();
			Grid->LoadGrid(NewObject<UTileMapDataAsset>());
			return true;
		}

		// 먼저 만든 유닛이 먼저 움직인다
		AUnit* SpawnUnit(EFaction Faction, const FIntPoint& Coord, int32 MaxHealth = 100)
		{
			// 전부 원점에 생기므로 겹쳐도 만든다
			FActorSpawnParameters SpawnParameters;
			SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			AUnit* Unit = WorldWrapper.GetTestWorld()->SpawnActor<AUnit>(SpawnParameters);
			if (Unit->HasActorBegunPlay() == false)
			{
				Unit->DispatchBeginPlay();
			}
			Unit->SetFaction(Faction);
			UUnitStatDataAsset* Stats = NewObject<UUnitStatDataAsset>();
			Stats->BaseStats.Add(SPTags::Stat::Combat::Primary::MaxHealth, MaxHealth);
			Stats->BaseStats.Add(SPTags::Stat::Combat::Primary::Speed, 100 - Units.Num());
			Stats->ResistanceData = NewObject<UUnitResistanceDataAsset>();
			FSkillResource& Resource = Stats->SkillResources.AddDefaulted_GetRef();
			Resource.ResourceTag = AP();
			Resource.Value = 3;
			Unit->GetStatComponent()->InitializeStats(Stats, 1);
			SetHealth(Unit, MaxHealth);
			Grid->SetUnitAt(Coord, Unit);
			Unit->SetGridPosition(Coord);
			UUnitDataAsset* Data = NewObject<UUnitDataAsset>();
			Data->UnitStatData = Stats;
			DataByUnit.Add(Unit, Data);
			Units.Add(Unit);
			return Unit;
		}

		USkillDataAsset* AddSkill(AUnit* Unit, const FGameplayTag& Slot, FName Name)
		{
			USkillDataAsset* Asset = NewObject<USkillDataAsset>(GetTransientPackage(), MakeUniqueObjectName(GetTransientPackage(), USkillDataAsset::StaticClass(), Name));
			Asset->HitArea = NewObject<UCombatHitArea_Pattern>(Asset);
			DataByUnit[Unit]->SkillDataAssetMap.Add(Slot, Asset);
			return Asset;
		}

		void Start()
		{
			for (AUnit* Unit : Units)
			{
				Unit->GetSkillComponent()->InitializeSkillComponent(DataByUnit[Unit]);
			}
			Turns->StartCombat(Units);
		}

		static bool Use(AUnit* Unit, const FGameplayTag& Slot, const FIntPoint& Coord)
		{
			FSkillTargetData Target;
			Target.SelectedTiles = { Coord };
			return Unit->GetSkillComponent()->ExecuteSkill(Slot, Target);
		}

		static int32 Health(const AUnit* Unit) { return Unit->GetStatComponent()->GetCurrentHealth(); }
		static void SetHealth(AUnit* Unit, int32 Value) { Unit->GetStatComponent()->S_SetCurrentHealthForDebug(Value); }

		// 첫 연출을 붙잡아 두고 그 뒤의 이벤트를 대기열에 쌓는다
		void HoldEvents()
		{
			Events->SetDebugSkipPresentation(false);
			USkillDataAsset* Blocker = NewObject<USkillDataAsset>();
			UStep_Wait* Wait = NewObject<UStep_Wait>(Blocker);
			Wait->Seconds = 1000.f;
			Blocker->EffectSet.PresentationSteps.Add(Wait);
			FEffectEventPayload Payload;
			Payload.SourceAsset = Blocker;
			Payload.Subject = Units[0];
			Events->S_PushEffectEvent(Payload);
		}

		// 그리드 트리거는 전투 단계에서만 돈다. Start 뒤에 부른다
		AAutoTriggerTestReceiver* AddGridTrigger(EGridTriggerEvent Event, const FIntPoint& Coord, TFunction<bool()> OnTriggered)
		{
			URunProgressComponent::Get(State)->S_SetRunPhase(ERunPhase::Combat);
			AAutoTriggerTestReceiver* Receiver = WorldWrapper.GetTestWorld()->SpawnActor<AAutoTriggerTestReceiver>();
			UGridTriggerDataAsset* Definition = NewObject<UGridTriggerDataAsset>();
			Definition->Events.Add(Event);
			// 점유 변경은 등록하는 순간에도 한 번 검사하므로 등록한 뒤에 할 일을 넣는다
			if (Grid->S_RegisterGridTrigger(Definition, { Coord }, Receiver, nullptr) == 0)
			{
				return nullptr;
			}
			Receiver->OnTriggered = MoveTemp(OnTriggered);
			return Receiver;
		}

		// 쌓인 이벤트의 순서. 스킬 = DA 이름(번호 제외), 사망 = "Death"를 죽은 수만큼, 이동 구간 = "Move"
		TArray<FString> HeldEvents() const
		{
			const FArrayProperty* Property = FindFProperty<FArrayProperty>(UCombatEventComponent::StaticClass(), TEXT("LocalPresentationQueue"));
			TArray<FString> Names;
			for (const FCombatEvent& Event : *Property->ContainerPtrToValuePtr<TArray<FCombatEvent>>(Events))
			{
				if (const FEffectEventPayload* Effect = Event.Payload.GetPtr<FEffectEventPayload>())
				{
					Names.Add(Effect->SourceAsset != nullptr ? Effect->SourceAsset->GetFName().GetPlainNameString() : TEXT("None"));
				}
				else if (const FUnitsDiedPayload* Died = Event.Payload.GetPtr<FUnitsDiedPayload>())
				{
					for (int32 Index = 0; Index < Died->Deaths.Num(); ++Index)
					{
						Names.Add(TEXT("Death"));
					}
				}
				else if (Event.Payload.GetPtr<FMoveEventPayload>() != nullptr)
				{
					Names.Add(TEXT("Move"));
				}
			}
			return Names;
		}
	};

	USkillActivation_Manual* AddManual(USkillDataAsset* Asset)
	{
		USkillActivation_Manual* Manual = NewObject<USkillActivation_Manual>(Asset);
		USkillAimRule_SelectTiles* AimRule = NewObject<USkillAimRule_SelectTiles>(Manual);
		AimRule->CastRange = 20;
		AimRule->SelectionMask = static_cast<int32>(ESkillTargetFlags::Enemy | ESkillTargetFlags::Self);
		Manual->AimRule = AimRule;
		Asset->Activations.Add(Manual);
		return Manual;
	}

	USkillActivation_Auto* AddAuto(USkillDataAsset* Asset, ECombatIncidentType Type, ECombatIncidentRole MyRole, EAutoTriggerCenter Center)
	{
		USkillActivation_Auto* Auto = NewObject<USkillActivation_Auto>(Asset);
		Auto->Trigger.IncidentType = Type;
		Auto->Trigger.MyRole = MyRole;
		Auto->Trigger.Center = Center;
		Asset->Activations.Add(Auto);
		return Auto;
	}

	UCombatValue_Fixed* Fixed(UObject* Outer, int32 Number)
	{
		UCombatValue_Fixed* Value = NewObject<UCombatValue_Fixed>(Outer);
		Value->Number = Number;
		return Value;
	}

	UEffect_Damage* AddDamage(USkillDataAsset* Asset, int32 Amount)
	{
		UEffect_Damage* Effect = NewObject<UEffect_Damage>(Asset);
		FDamagePartSpec& Part = Effect->Parts.AddDefaulted_GetRef();
		Part.DamageType = SPTags::Action::Damage::True;
		Part.Amount = Fixed(Effect, Amount);
		Asset->EffectSet.Effects.Add(Effect);
		return Effect;
	}

	UEffect_Heal* AddHeal(USkillDataAsset* Asset, int32 Amount)
	{
		UEffect_Heal* Effect = NewObject<UEffect_Heal>(Asset);
		Effect->Amount = Fixed(Effect, Amount);
		Asset->EffectSet.Effects.Add(Effect);
		return Effect;
	}

	UCombatCondition_Compare* AtLeast(UObject* Outer, UCombatValue* Value, int32 Minimum)
	{
		UCombatCondition_Compare* Compare = NewObject<UCombatCondition_Compare>(Outer);
		Compare->A = Value;
		Compare->B = Fixed(Compare, Minimum);
		return Compare;
	}

	void SetHitArea(USkillDataAsset* Asset, const TArray<FIntPoint>& Offsets, ESkillTargetFlags Mask)
	{
		UCombatHitArea_Pattern* Pattern = CastChecked<UCombatHitArea_Pattern>(Asset->HitArea);
		Pattern->Offsets = Offsets;
		Pattern->TargetMask = static_cast<int32>(Mask);
	}

	// 맞으면 때린 쪽에게 피해
	USkillActivation_Auto* AddCounter(FFixture& Test, AUnit* Unit, int32 Amount)
	{
		USkillDataAsset* Asset = Test.AddSkill(Unit, Passive(), TEXT("Counter"));
		AddDamage(Asset, Amount);
		return AddAuto(Asset, ECombatIncidentType::Damage, ECombatIncidentRole::Victim, EAutoTriggerCenter::Instigator);
	}

	USkillDataAsset* AddAttack(FFixture& Test, AUnit* Unit, int32 Amount)
	{
		USkillDataAsset* Asset = Test.AddSkill(Unit, Skill1(), TEXT("Attack"));
		AddManual(Asset);
		AddDamage(Asset, Amount);
		return Asset;
	}

	UStatusEffectDataAsset* MakeState(const FGameplayTag& Tag, int32 MaxStacks = 1)
	{
		UStatusEffectDataAsset* StateData = NewObject<UStatusEffectDataAsset>();
		StateData->StatusEffectTag = Tag;
		StateData->Logic = NewObject<UStatusEffect_Buff>(StateData);
		StateData->StackingPolicy = EStackingPolicy::StackCounter;
		StateData->MaxStackCount = MaxStacks;
		return StateData;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAutoTriggerCounterTest, "SynchroPost.AutoTrigger.Counter",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAutoTriggerCounterTest::RunTest(const FString& Parameters)
{
	using namespace AutoTriggerTests;
	FFixture Test;
	if (Test.Setup(*this) == false)
	{
		return false;
	}
	AUnit* A = Test.SpawnUnit(EFaction::Player, FIntPoint(2, 2));
	AUnit* B = Test.SpawnUnit(EFaction::Enemy, FIntPoint(3, 2), 1000);
	AddDamage(AddAttack(Test, A, 10), 1);
	AddCounter(Test, A, 3);
	USkillActivation_Auto* CounterB = AddCounter(Test, B, 5);
	Test.Start();

	// 피해 줄이 둘이어도 반격은 한 번. A 공격(11) → B 반격(5) → A 반격(3) → 끝
	TestTrue(TEXT("Attack"), FFixture::Use(A, Skill1(), FIntPoint(3, 2)));
	TestEqual(TEXT("B: attack and one counter"), FFixture::Health(B), 986);
	TestEqual(TEXT("A: one counter"), FFixture::Health(A), 95);

	TestTrue(TEXT("Next action"), FFixture::Use(A, Skill1(), FIntPoint(3, 2)));
	TestEqual(TEXT("Counters again in a new action"), FFixture::Health(A), 90);
	FFixture::SetHealth(A, 100);

	// 막히면 비용과 쿨다운을 쓰지 않는다
	FSkillCost& Cost = CounterB->Cost.AddDefaulted_GetRef();
	Cost.ResourceTag = AP();
	Cost.Amount = 2;
	CounterB->Cooldown = 2;
	CounterB->Trigger.Condition = AtLeast(CounterB, NewObject<UCombatValue_IncidentAmount>(CounterB), 12);
	FFixture::Use(A, Skill1(), FIntPoint(3, 2));
	TestEqual(TEXT("Condition reads the incident: 11 is too small"), FFixture::Health(A), 100);
	Test.Turns->EndCurrentUnitTurn();
	TestEqual(TEXT("Blocked by the condition: nothing spent"), B->GetSkillComponent()->FindResource(AP())->Value, 3);

	CounterB->Trigger.Condition = nullptr;
	FFixture::Use(A, Skill1(), FIntPoint(3, 2));
	TestEqual(TEXT("Counter paid"), FFixture::Health(A), 95);
	TestEqual(TEXT("Cost"), B->GetSkillComponent()->FindResource(AP())->Value, 1);
	FFixture::Use(A, Skill1(), FIntPoint(3, 2));
	TestEqual(TEXT("On cooldown"), FFixture::Health(A), 95);
	CounterB->Cooldown = 0;
	CounterB->Cost.Reset();
	B->GetSkillComponent()->ReduceCooldownsByOneTurn();
	B->GetSkillComponent()->ReduceCooldownsByOneTurn();

	CounterB->TriggerRange = 1;
	Test.Grid->MoveUnitAt(FIntPoint(5, 2), B);
	FFixture::Use(A, Skill1(), FIntPoint(5, 2));
	TestEqual(TEXT("Out of the trigger range"), FFixture::Health(A), 95);
	CounterB->TriggerRange = 3;
	FFixture::Use(A, Skill1(), FIntPoint(5, 2));
	TestEqual(TEXT("Inside the trigger range"), FFixture::Health(A), 90);

	B->GetStateComponent()->ApplyStatusEffect(MakeState(SPTags::StatusEffect::CC::Silence), 5, A);
	FFixture::Use(A, Skill1(), FIntPoint(5, 2));
	TestEqual(TEXT("Silence does not block"), FFixture::Health(A), 85);
	B->GetStateComponent()->ApplyStatusEffect(MakeState(SPTags::StatusEffect::CC::Stun), 5, A);
	FFixture::Use(A, Skill1(), FIntPoint(5, 2));
	TestEqual(TEXT("Stun blocks"), FFixture::Health(A), 85);
	B->GetStateComponent()->RemoveFirstEffectByTag(SPTags::StatusEffect::CC::Stun);

	FFixture::SetHealth(B, 5);
	FFixture::Use(A, Skill1(), FIntPoint(5, 2));
	TestTrue(TEXT("B is dead"), B->IsDead());
	TestEqual(TEXT("The dead do not counter"), FFixture::Health(A), 85);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAutoTriggerCountTest, "SynchroPost.AutoTrigger.UseCount",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAutoTriggerCountTest::RunTest(const FString& Parameters)
{
	using namespace AutoTriggerTests;
	FFixture Test;
	if (Test.Setup(*this) == false)
	{
		return false;
	}
	AUnit* A = Test.SpawnUnit(EFaction::Player, FIntPoint(2, 2));
	Test.SpawnUnit(EFaction::Enemy, FIntPoint(3, 2));
	Test.SpawnUnit(EFaction::Enemy, FIntPoint(4, 2));
	USkillDataAsset* Attack = AddAttack(Test, A, 10);
	SetHitArea(Attack, { FIntPoint(0, 0), FIntPoint(1, 0) }, ESkillTargetFlags::Enemy);

	// 때릴 때마다 회복: 기준은 나지만 맞은 적마다 센다
	USkillDataAsset* Leech = Test.AddSkill(A, Passive(), TEXT("Leech"));
	SetHitArea(Leech, {}, ESkillTargetFlags::Self);
	AddHeal(Leech, 3);
	USkillActivation_Auto* Auto = AddAuto(Leech, ECombatIncidentType::Damage, ECombatIncidentRole::Instigator, EAutoTriggerCenter::Self);
	Test.Start();
	FFixture::SetHealth(A, 50);

	FFixture::Use(A, Skill1(), FIntPoint(3, 2));
	TestEqual(TEXT("Once per enemy hit"), FFixture::Health(A), 56);
	Auto->MaxUsesPerAction = 1;
	FFixture::Use(A, Skill1(), FIntPoint(3, 2));
	TestEqual(TEXT("Limited per action"), FFixture::Health(A), 59);
	FFixture::Use(A, Skill1(), FIntPoint(3, 2));
	TestEqual(TEXT("Counted again in the next action"), FFixture::Health(A), 62);

	// 맞는 대상 수: 기본은 아무도 안 맞아도 발동, 조건을 달면 막는다
	SetHitArea(Leech, { FIntPoint(0, 1) }, ESkillTargetFlags::Self);
	Auto->Cooldown = 3;
	Auto->Trigger.Condition = AtLeast(Auto, NewObject<UCombatValue_TargetCount>(Auto), 1);
	FFixture::Use(A, Skill1(), FIntPoint(3, 2));
	const USkillInstance* Skill = A->GetSkillComponent()->FindSkillByTag(Passive());
	TestTrue(TEXT("No target: blocked by the condition"), Skill->GetRemainingTurnsByLabel().IsEmpty());
	Auto->Trigger.Condition = nullptr;
	FFixture::Use(A, Skill1(), FIntPoint(3, 2));
	TestFalse(TEXT("No target: fires by default"), Skill->GetRemainingTurnsByLabel().IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAutoTriggerDeathChainTest, "SynchroPost.AutoTrigger.DeathChain",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAutoTriggerDeathChainTest::RunTest(const FString& Parameters)
{
	using namespace AutoTriggerTests;
	FFixture Test;
	if (Test.Setup(*this) == false)
	{
		return false;
	}
	AUnit* A = Test.SpawnUnit(EFaction::Player, FIntPoint(2, 2));
	AddAttack(Test, A, 100);

	// 죽으면 옆 칸을 터뜨리는 적 셋이 한 줄로 서 있다
	for (int32 Index = 0; Index < 3; ++Index)
	{
		AUnit* Enemy = Test.SpawnUnit(EFaction::Enemy, FIntPoint(4 + Index, 2));
		USkillDataAsset* Explosion = Test.AddSkill(Enemy, Passive(), TEXT("Explosion"));
		SetHitArea(Explosion, { FIntPoint(1, 0) }, ESkillTargetFlags::Ally);
		AddDamage(Explosion, 100);
		AddAuto(Explosion, ECombatIncidentType::Death, ECombatIncidentRole::Victim, EAutoTriggerCenter::Self);
	}
	Test.Start();
	Test.HoldEvents();

	FFixture::Use(A, Skill1(), FIntPoint(4, 2));
	for (int32 Index = 1; Index < 4; ++Index)
	{
		TestTrue(TEXT("Chain killed"), Test.Units[Index]->IsDead());
	}
	const TArray<FString> Expected = { TEXT("Attack"), TEXT("Death"), TEXT("Explosion"), TEXT("Death"), TEXT("Explosion"), TEXT("Death"), TEXT("Explosion") };
	TestEqual(TEXT("Each death is shown before the next reaction, and the last one still explodes"),
		FString::Join(Test.HeldEvents(), TEXT(" ")), FString::Join(Expected, TEXT(" ")));
	TestTrue(TEXT("Combat ended after the chain"), Test.Turns->GetParticipants().IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAutoTriggerOrderTest, "SynchroPost.AutoTrigger.Order",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAutoTriggerOrderTest::RunTest(const FString& Parameters)
{
	using namespace AutoTriggerTests;
	FFixture Test;
	if (Test.Setup(*this) == false)
	{
		return false;
	}
	AUnit* Bystander = Test.SpawnUnit(EFaction::Player, FIntPoint(1, 1));
	AUnit* A = Test.SpawnUnit(EFaction::Player, FIntPoint(2, 2));
	AUnit* B = Test.SpawnUnit(EFaction::Enemy, FIntPoint(3, 2));
	AddAttack(Test, A, 10);
	auto AddWatcher = [&Test](AUnit* Unit, const FGameplayTag& Slot, FName Name)
	{
		USkillDataAsset* Asset = Test.AddSkill(Unit, Slot, Name);
		AddAuto(Asset, ECombatIncidentType::Damage, ECombatIncidentRole::Any, EAutoTriggerCenter::Self);
	};
	AddWatcher(Bystander, Passive(), TEXT("Bystander"));
	AddWatcher(A, Passive(), TEXT("Attacker"));
	// DA의 맵에는 거꾸로 적어도 슬롯 순서로 나간다
	AddWatcher(B, Skill2(), TEXT("VictimSkill2"));
	AddWatcher(B, Passive(), TEXT("VictimPassive"));
	Test.Start();
	Test.HoldEvents();

	FFixture::Use(A, Skill1(), FIntPoint(3, 2));
	TestEqual(TEXT("Victim, instigator, others; slots in order"), FString::Join(Test.HeldEvents(), TEXT(" ")),
		FString(TEXT("Attack VictimPassive VictimSkill2 Attacker Bystander")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAutoTriggerTurnTest, "SynchroPost.AutoTrigger.Turn",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAutoTriggerTurnTest::RunTest(const FString& Parameters)
{
	using namespace AutoTriggerTests;
	FFixture Test;
	if (Test.Setup(*this) == false)
	{
		return false;
	}
	AUnit* A = Test.SpawnUnit(EFaction::Player, FIntPoint(2, 2));
	AUnit* B = Test.SpawnUnit(EFaction::Enemy, FIntPoint(3, 2));
	const FGameplayTag Burn = SPTags::StatusEffect::DoT::Burn;

	// 화상이 있을 때만 나가는 턴 끝 발동과, 화상이 풀리면 나가는 발동
	USkillDataAsset* AtTurnEnd = Test.AddSkill(A, Passive(), TEXT("AtTurnEnd"));
	SetHitArea(AtTurnEnd, {}, ESkillTargetFlags::Self);
	AddDamage(AtTurnEnd, 10);
	USkillActivation_Auto* TurnEnd = AddAuto(AtTurnEnd, ECombatIncidentType::TurnEnd, ECombatIncidentRole::Victim, EAutoTriggerCenter::Self);
	UCombatValue_StateStack* BurnStacks = NewObject<UCombatValue_StateStack>(TurnEnd);
	BurnStacks->StateTag = Burn;
	TurnEnd->Trigger.Condition = AtLeast(TurnEnd, BurnStacks, 1);

	USkillDataAsset* AtExpire = Test.AddSkill(A, Skill2(), TEXT("AtExpire"));
	AddAuto(AtExpire, ECombatIncidentType::StateRemoved, ECombatIncidentRole::Victim, EAutoTriggerCenter::Self);

	USkillDataAsset* AtTurnStart = Test.AddSkill(B, Passive(), TEXT("AtTurnStart"));
	AddAuto(AtTurnStart, ECombatIncidentType::TurnStart, ECombatIncidentRole::Victim, EAutoTriggerCenter::Self);
	Test.Start();
	UStatusEffectDataAsset* BurnState = MakeState(Burn);
	BurnState->Rename(TEXT("BurnState"));
	A->GetStateComponent()->ApplyStatusEffect(BurnState, 1, B);
	Test.HoldEvents();

	Test.Turns->EndCurrentUnitTurn();
	TestEqual(TEXT("Burn still counts at the turn end"), FFixture::Health(A), 90);
	TestEqual(TEXT("Turn end, expiration, reaction, next turn"), FString::Join(Test.HeldEvents(), TEXT(" ")),
		FString(TEXT("AtTurnEnd BurnState AtExpire AtTurnStart")));
	TestTrue(TEXT("B's turn"), Test.Turns->GetCurrentUnit() == B);

	Test.Turns->EndCurrentUnitTurn();
	Test.Turns->EndCurrentUnitTurn();
	TestEqual(TEXT("No burn, no reaction"), FFixture::Health(A), 90);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAutoTriggerDeadTurnTest, "SynchroPost.AutoTrigger.DeadUnitTurn",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAutoTriggerDeadTurnTest::RunTest(const FString& Parameters)
{
	using namespace AutoTriggerTests;
	FFixture Test;
	if (Test.Setup(*this) == false)
	{
		return false;
	}
	AUnit* A = Test.SpawnUnit(EFaction::Player, FIntPoint(2, 2));
	AUnit* Ally = Test.SpawnUnit(EFaction::Player, FIntPoint(5, 5));
	AUnit* B = Test.SpawnUnit(EFaction::Enemy, FIntPoint(3, 2));
	AUnit* Other = Test.SpawnUnit(EFaction::Enemy, FIntPoint(7, 7));
	AddAttack(Test, A, 10);
	AddAttack(Test, B, 10);
	AddCounter(Test, B, 100);
	AddCounter(Test, Ally, 100);

	USkillDataAsset* Watcher = Test.AddSkill(Other, Passive(), TEXT("Watcher"));
	SetHitArea(Watcher, {}, ESkillTargetFlags::Self);
	AddDamage(Watcher, 1);
	AddAuto(Watcher, ECombatIncidentType::TurnEnd, ECombatIncidentRole::Any, EAutoTriggerCenter::Self);

	UUnitSlotComponent* Slots = Test.State->GetUnitSlotComponent();
	Slots->EnsureSlotsInitialized();
	APlayerState* Player = Test.WorldWrapper.GetTestWorld()->SpawnActor<APlayerState>();
	Slots->GetUnitSlotByIndex(0)->SetUnit(A);
	Slots->S_SetSlotOwner(0, Player);
	Test.Start();
	FFixture::SetHealth(A, 100);
	TestTrue(TEXT("A's turn"), Test.Turns->GetCurrentUnit() == A);

	FFixture::Use(A, Skill1(), FIntPoint(3, 2));
	TestTrue(TEXT("Killed by the counter"), A->IsDead());
	TestTrue(TEXT("A dead player unit does not hold the turn"), Test.Turns->GetCurrentUnit() == Ally);
	TestEqual(TEXT("No turn end for the dead"), FFixture::Health(Other), 100);
	Test.Turns->EndCurrentUnitTurn();
	TestEqual(TEXT("Turn end of the living"), FFixture::Health(Other), 99);

	// AI는 자기 실행 루프가 턴을 끝낸다
	FFixture::Use(B, Skill1(), FIntPoint(5, 5));
	TestTrue(TEXT("AI unit is dead"), B->IsDead());
	TestTrue(TEXT("Its turn waits for the brain"), Test.Turns->GetCurrentUnit() == B);
	Test.Turns->EndCurrentUnitTurn();
	TestTrue(TEXT("Next unit"), Test.Turns->GetCurrentUnit() == Other);
	TestEqual(TEXT("No turn end for the dead AI unit"), FFixture::Health(Other), 99);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAutoTriggerSettleTest, "SynchroPost.AutoTrigger.Settle",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAutoTriggerSettleTest::RunTest(const FString& Parameters)
{
	using namespace AutoTriggerTests;
	FFixture Test;
	if (Test.Setup(*this) == false)
	{
		return false;
	}
	AUnit* A = Test.SpawnUnit(EFaction::Player, FIntPoint(2, 2));
	AUnit* B = Test.SpawnUnit(EFaction::Enemy, FIntPoint(3, 2));
	AUnit* C = Test.SpawnUnit(EFaction::Enemy, FIntPoint(4, 2));
	Test.SpawnUnit(EFaction::Enemy, FIntPoint(5, 2));
	Test.Start();
	Test.HoldEvents();
	{
		FCombatActionScope Outer(Test.Events);
		{
			const FCombatSettleLock Lock(Test.Events);
			{
				FCombatActionScope Inner(Test.Events);
				FFixture::SetHealth(B, 0);
			}
			TestEqual(TEXT("A body in progress holds the death back"), Test.HeldEvents().Num(), 0);
		}
		{
			FCombatActionScope Inner(Test.Events);
			FFixture::SetHealth(C, 0);
		}
		TestEqual(TEXT("An inner scope settles before the outer one ends"), Test.HeldEvents().Num(), 2);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAutoTriggerGridTriggerTest, "SynchroPost.AutoTrigger.GridTrigger",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAutoTriggerGridTriggerTest::RunTest(const FString& Parameters)
{
	using namespace AutoTriggerTests;
	FFixture Test;
	if (Test.Setup(*this) == false)
	{
		return false;
	}
	AUnit* A = Test.SpawnUnit(EFaction::Player, FIntPoint(2, 2));
	AUnit* B = Test.SpawnUnit(EFaction::Enemy, FIntPoint(5, 2), 10);
	AUnit* Trapper = Test.SpawnUnit(EFaction::Enemy, FIntPoint(8, 8));
	AddAttack(Test, A, 10);
	USkillDataAsset* Trap = Test.AddSkill(Trapper, Skill1(), TEXT("Trap"));
	AddManual(Trap);
	AddDamage(Trap, 10);
	USkillDataAsset* Recover = Test.AddSkill(A, Passive(), TEXT("Recover"));
	SetHitArea(Recover, {}, ESkillTargetFlags::Self);
	AddHeal(Recover, 3);
	AddAuto(Recover, ECombatIncidentType::Damage, ECombatIncidentRole::Victim, EAutoTriggerCenter::Self);
	Test.Start();
	auto FireTrap = [A, Trapper]() { return FFixture::Use(Trapper, Skill1(), A->GetGridPosition()); };

	// 이동 도중의 함정: 반응까지 끝난 뒤에 다음 칸으로 간다
	if (TestNotNull(TEXT("Trap registered"), Test.AddGridTrigger(EGridTriggerEvent::UnitEnter, FIntPoint(2, 3), FireTrap)) == false)
	{
		return false;
	}
	Test.HoldEvents();
	TestTrue(TEXT("Moved"), A->GetGridMoveComponent()->RequestMove(FIntPoint(2, 4)));
	TestTrue(TEXT("Reached the goal"), A->GetGridPosition() == FIntPoint(2, 4));
	TestEqual(TEXT("Trap and reaction"), FFixture::Health(A), 93);
	TestEqual(TEXT("The reaction finishes before the next step"), FString::Join(Test.HeldEvents(), TEXT(" ")),
		FString(TEXT("Move Trap Recover Move")));

	// 본체 도중 유닛이 죽어 발판이 작동한다: 안쪽 스킬이 끝나도 사망은 죽인 공격 뒤에 나간다
	if (TestNotNull(TEXT("Plate registered"), Test.AddGridTrigger(EGridTriggerEvent::OccupancyChanged, FIntPoint(5, 2), FireTrap)) == false)
	{
		return false;
	}
	const int32 EventsBefore = Test.HeldEvents().Num();
	TestTrue(TEXT("Attack"), FFixture::Use(A, Skill1(), FIntPoint(5, 2)));
	TestTrue(TEXT("B is dead"), B->IsDead());
	TArray<FString> Events = Test.HeldEvents();
	Events.RemoveAt(0, EventsBefore);
	TestEqual(TEXT("The death waits for the attack that caused it"), FString::Join(Events, TEXT(" ")),
		FString(TEXT("Trap Attack Death Recover")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAutoTriggerExpirationTest, "SynchroPost.AutoTrigger.Expiration",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAutoTriggerExpirationTest::RunTest(const FString& Parameters)
{
	using namespace AutoTriggerTests;
	FFixture Test;
	if (Test.Setup(*this) == false)
	{
		return false;
	}
	AUnit* A = Test.SpawnUnit(EFaction::Player, FIntPoint(2, 2));
	AUnit* Doomed = Test.SpawnUnit(EFaction::Player, FIntPoint(4, 4), 10);
	AUnit* Watcher = Test.SpawnUnit(EFaction::Enemy, FIntPoint(8, 8));
	auto AddSelfDamage = [&Test](AUnit* Unit, ECombatIncidentType Type, ECombatIncidentRole MyRole, int32 Amount)
	{
		USkillDataAsset* Asset = Test.AddSkill(Unit, Passive(), TEXT("SelfDamage"));
		SetHitArea(Asset, {}, ESkillTargetFlags::Self);
		AddDamage(Asset, Amount);
		AddAuto(Asset, Type, MyRole, EAutoTriggerCenter::Self);
	};
	AddSelfDamage(A, ECombatIncidentType::StateRemoved, ECombatIncidentRole::Victim, 1);
	AddSelfDamage(Doomed, ECombatIncidentType::TurnEnd, ECombatIncidentRole::Victim, 10);
	AddSelfDamage(Watcher, ECombatIncidentType::StateRemoved, ECombatIncidentRole::Any, 1);
	Test.Start();

	// 일으킨 쪽이 없는 사건 둘은 서로 다른 일이다
	A->GetStateComponent()->ApplyStatusEffect(MakeState(SPTags::StatusEffect::DoT::Burn), 1, Watcher);
	A->GetStateComponent()->ApplyStatusEffect(MakeState(SPTags::StatusEffect::DoT::Poison), 1, Watcher);
	Test.Turns->EndCurrentUnitTurn();
	TestEqual(TEXT("Once per expired state"), FFixture::Health(A), 98);

	const int32 WatcherHealth = FFixture::Health(Watcher);
	Doomed->GetStateComponent()->ApplyStatusEffect(MakeState(SPTags::StatusEffect::DoT::Burn), 1, Watcher);
	Test.Turns->EndCurrentUnitTurn();
	TestTrue(TEXT("Died at its turn end"), Doomed->IsDead());
	TestEqual(TEXT("States of the dead do not expire"), FFixture::Health(Watcher), WatcherHealth);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAutoTriggerWipeTest, "SynchroPost.AutoTrigger.BothSidesDie",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAutoTriggerWipeTest::RunTest(const FString& Parameters)
{
	using namespace AutoTriggerTests;
	FFixture Test;
	if (Test.Setup(*this) == false)
	{
		return false;
	}
	AUnit* A = Test.SpawnUnit(EFaction::Player, FIntPoint(2, 2));
	AUnit* B = Test.SpawnUnit(EFaction::Enemy, FIntPoint(3, 2));
	AddAttack(Test, A, 100);
	USkillDataAsset* Explosion = Test.AddSkill(B, Passive(), TEXT("Explosion"));
	SetHitArea(Explosion, { FIntPoint(-1, 0) }, ESkillTargetFlags::Enemy);
	AddDamage(Explosion, 100);
	AddAuto(Explosion, ECombatIncidentType::Death, ECombatIncidentRole::Victim, EAutoTriggerCenter::Self);

	UUnitSlotComponent* Slots = Test.State->GetUnitSlotComponent();
	Slots->EnsureSlotsInitialized();
	Slots->GetUnitSlotByIndex(0)->SetUnit(A);
	Slots->S_SetSlotOwner(0, Test.WorldWrapper.GetTestWorld()->SpawnActor<APlayerState>());
	Test.Start();
	FFixture::SetHealth(A, 100);
	AAutoTriggerTestReceiver* Listener = Test.WorldWrapper.GetTestWorld()->SpawnActor<AAutoTriggerTestReceiver>();
	Test.Turns->OnCombatEndEvent.AddDynamic(Listener, &AAutoTriggerTestReceiver::HandleCombatEnd);

	FFixture::Use(A, Skill1(), FIntPoint(3, 2));
	TestTrue(TEXT("Both are dead"), A->IsDead() && B->IsDead());
	TestTrue(TEXT("Everyone dead is a defeat"), Listener->CombatResult.IsSet() && Listener->CombatResult.GetValue() == ECombatResult::Defeat);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAutoTriggerCapTest, "SynchroPost.AutoTrigger.Cap",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAutoTriggerCapTest::RunTest(const FString& Parameters)
{
	using namespace AutoTriggerTests;
	// 서로의 피해마다 반응하는 유닛이 많으면 같은 상대 규칙만으로는 오래 이어진다. 상한에서 끊긴다
	FFixture Many;
	if (Many.Setup(*this) == false)
	{
		return false;
	}
	for (int32 Index = 0; Index < 10; ++Index)
	{
		AUnit* Unit = Many.SpawnUnit(Index == 0 ? EFaction::Player : EFaction::Enemy, FIntPoint(Index % 5, Index / 5), 100000);
		USkillDataAsset* Storm = Many.AddSkill(Unit, Passive(), TEXT("Storm"));
		SetHitArea(Storm, { FIntPoint(0, 0), FIntPoint(1, 0), FIntPoint(-1, 0), FIntPoint(0, 1), FIntPoint(0, -1) },
			ESkillTargetFlags::Self | ESkillTargetFlags::Ally | ESkillTargetFlags::Enemy);
		AddDamage(Storm, 1);
		AddAuto(Storm, ECombatIncidentType::Damage, ECombatIncidentRole::Any, EAutoTriggerCenter::Victim);
	}
	AddAttack(Many, Many.Units[0], 1);
	Many.Start();
	AddExpectedMessage(TEXT("한 행동의 자동 발동이 너무 많음"), ELogVerbosity::Error, EAutomationExpectedErrorFlags::Contains, 1);
	TestTrue(TEXT("The storm ends"), FFixture::Use(Many.Units[0], Skill1(), FIntPoint(1, 0)));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAutoTriggerPartsTest, "SynchroPost.AutoTrigger.Parts",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAutoTriggerPartsTest::RunTest(const FString& Parameters)
{
	using namespace AutoTriggerTests;
	FFixture Test;
	if (Test.Setup(*this) == false)
	{
		return false;
	}
	AUnit* A = Test.SpawnUnit(EFaction::Player, FIntPoint(2, 2));
	AUnit* B = Test.SpawnUnit(EFaction::Enemy, FIntPoint(3, 2), 1000);
	const FGameplayTag Burn = SPTags::StatusEffect::DoT::Burn;

	TArray<FEffectRecord> Records;
	auto AddHealth = [&Records, B](int32 Before, int32 After)
	{
		FHealthRecord Health;
		Health.HealthBefore = Before;
		Health.HealthAfter = After;
		FEffectRecord& Record = Records.AddDefaulted_GetRef();
		Record.Target = B;
		Record.Data = FInstancedStruct::Make(Health);
	};
	auto AddStacks = [&Records, B, Burn](int32 Before, int32 After)
	{
		FStateRecord StateRecord;
		StateRecord.StateTag = Burn;
		StateRecord.StacksBefore = Before;
		StateRecord.StacksAfter = After;
		FEffectRecord& Record = Records.AddDefaulted_GetRef();
		Record.Target = B;
		Record.Data = FInstancedStruct::Make(StateRecord);
	};

	AddHealth(500, 500);
	AddHealth(500, 350);
	AddStacks(3, 5);
	AddHealth(350, 300);
	AddHealth(300, 0);
	TArray<FCombatIncident> Incidents = FCombatIncident::CollectFromRecords(Records, A);
	if (TestEqual(TEXT("Damage, state, death"), Incidents.Num(), 3) == false)
	{
		return false;
	}
	TestTrue(TEXT("Order"), Incidents[0].Type == ECombatIncidentType::Damage && Incidents[1].Type == ECombatIncidentType::StateApplied
		&& Incidents[2].Type == ECombatIncidentType::Death);
	TestEqual(TEXT("Damage lines are one incident without the zero"), Incidents[0].Records.Num(), 3);

	FEffectExecution Execution;
	UCombatValue_IncidentAmount* Amount = NewObject<UCombatValue_IncidentAmount>();
	UCombatCondition_StackCrossed* Stacks = NewObject<UCombatCondition_StackCrossed>();
	Stacks->StateTag = Burn;
	Stacks->Threshold = 5;
	UCombatCondition_HealthCrossed* LowHealth = NewObject<UCombatCondition_HealthCrossed>();
	TestEqual(TEXT("Manual use has no incident"), Amount->Resolve(Execution, B), 0);
	TestFalse(TEXT("Manual use crosses nothing"), Stacks->Check(Execution, B) || LowHealth->Check(Execution, B));

	Amount->Percent = 500;
	Execution.Incident = &Incidents[0];
	TestEqual(TEXT("Half of the damage"), Amount->Resolve(Execution, B), 250);
	TestTrue(TEXT("Fell through 30%"), LowHealth->Check(Execution, B));
	TestFalse(TEXT("Not a state incident"), Stacks->Check(Execution, B));
	Amount->Percent = 1000;
	Execution.Incident = &Incidents[1];
	TestEqual(TEXT("Added stacks"), Amount->Resolve(Execution, B), 2);
	TestTrue(TEXT("Reached 5"), Stacks->Check(Execution, B));
	Amount->StateTag = SPTags::StatusEffect::DoT::Poison;
	TestEqual(TEXT("Other states are not counted"), Amount->Resolve(Execution, B), 0);

	auto Collect = [&Records, &Incidents, &Execution, A]()
	{
		Incidents = FCombatIncident::CollectFromRecords(Records, A);
		Execution.Incident = &Incidents[0];
		Records.Reset();
	};
	Records.Reset();
	AddStacks(5, 6);
	Collect();
	TestFalse(TEXT("Already above 5"), Stacks->Check(Execution, B));
	AddHealth(301, 300);
	Collect();
	TestTrue(TEXT("Exactly 30%"), LowHealth->Check(Execution, B));
	AddHealth(300, 200);
	Collect();
	TestFalse(TEXT("Already below 30%"), LowHealth->Check(Execution, B));
	AddHealth(200, 400);
	Collect();
	TestTrue(TEXT("Heal incident"), Incidents[0].Type == ECombatIncidentType::Heal);
	LowHealth->Direction = ECombatCrossDirection::Rise;
	TestTrue(TEXT("Rose through 30%"), LowHealth->Check(Execution, B));
	return true;
}

#if WITH_EDITOR
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAutoTriggerValidationTest, "SynchroPost.AutoTrigger.Validation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAutoTriggerValidationTest::RunTest(const FString& Parameters)
{
	using namespace AutoTriggerTests;
	USkillDataAsset* Asset = NewObject<USkillDataAsset>();
	UCombatHitArea_Pattern* Pattern = NewObject<UCombatHitArea_Pattern>(Asset);
	Asset->HitArea = Pattern;
	AddDamage(Asset, 1);
	USkillActivation_Auto* Auto = AddAuto(Asset, ECombatIncidentType::Damage, ECombatIncidentRole::Victim, EAutoTriggerCenter::Instigator);
	auto CountErrors = [Asset]()
	{
		FDataValidationContext Context;
		Asset->IsDataValid(Context);
		return static_cast<int32>(Context.GetNumErrors());
	};
	TestEqual(TEXT("Good counter"), CountErrors(), 0);

	Pattern->bRotateToCasterDirection = true;
	TestEqual(TEXT("Rotates toward the attacker"), CountErrors(), 0);
	Auto->Trigger.Center = EAutoTriggerCenter::Self;
	TestEqual(TEXT("No direction around myself"), CountErrors(), 1);
	Auto->Trigger.Center = EAutoTriggerCenter::Victim;
	TestEqual(TEXT("The victim is myself"), CountErrors(), 1);
	Auto->Trigger.MyRole = ECombatIncidentRole::Any;
	TestEqual(TEXT("The victim may be another unit"), CountErrors(), 0);
	Pattern->bRotateToCasterDirection = false;

	Auto->Trigger.IncidentType = ECombatIncidentType::TurnEnd;
	TestEqual(TEXT("Turn owner"), CountErrors(), 0);
	Auto->Trigger.Center = EAutoTriggerCenter::Instigator;
	TestEqual(TEXT("Turns have no instigator"), CountErrors(), 1);
	Auto->Trigger.Center = EAutoTriggerCenter::Self;

	UCombatCondition_Not* Not = NewObject<UCombatCondition_Not>(Auto);
	Auto->Trigger.Condition = Not;
	TestEqual(TEXT("Empty part"), CountErrors(), 1);
	UCombatCondition_StackCrossed* Stacks = NewObject<UCombatCondition_StackCrossed>(Not);
	Not->Condition = Stacks;
	TestEqual(TEXT("Empty state tag, nested"), CountErrors(), 1);
	Stacks->StateTag = SPTags::StatusEffect::DoT::Burn;
	TestEqual(TEXT("Filled"), CountErrors(), 0);
	return true;
}
#endif
#endif

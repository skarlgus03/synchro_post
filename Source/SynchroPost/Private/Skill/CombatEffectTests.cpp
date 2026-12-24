#include "Skill/CombatEffect.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Skill/CombatCondition.h"
#include "Skill/CombatValue.h"
#include "Skill/Effect_HealthChange.h"
#include "Skill/Effect_State.h"
#include "StatusEffect/StatusEffectDataAsset.h"
#include "StatusEffect/StatusEffect_Buff.h"
#include "Tests/AutomationCommon.h"
#include "Types/SPGameplayTags.h"
#include "Unit/StatComponent.h"
#include "Unit/StateComponent.h"
#include "Unit/Unit.h"
#include "Unit/UnitResistanceDataAsset.h"
#include "Unit/UnitStatDataAsset.h"

namespace CombatEffectTests
{
	namespace Primary = SPTags::Stat::Combat::Primary;

	struct FFixture
	{
		FTestWorldWrapper WorldWrapper;
		AUnit* Caster = nullptr;
		AUnit* Enemy = nullptr;
		FEffectExecution Execution;

		bool Setup(FAutomationTestBase& Test)
		{
			if (WorldWrapper.CreateTestWorld(EWorldType::Game) == false)
			{
				WorldWrapper.ForwardErrorMessages(&Test);
				return false;
			}
			WorldWrapper.GetTestWorld()->InitializeActorsForPlay(FURL());
			Caster = SpawnUnit(EFaction::Player);
			Enemy = SpawnUnit(EFaction::Enemy);
			if (Test.TestNotNull(TEXT("Caster"), Caster) == false || Test.TestNotNull(TEXT("Enemy"), Enemy) == false)
			{
				return false;
			}
			Execution.Instigator = Caster;
			FAffectedTarget& Target = Execution.Targets.AddDefaulted_GetRef();
			Target.Actor = Enemy;
			Target.Coordinate = FIntPoint(1, 0);
			return true;
		}

		// 공격 50, 최대 체력 100, 방어 0
		AUnit* SpawnUnit(EFaction Faction)
		{
			AUnit* Unit = WorldWrapper.GetTestWorld()->SpawnActor<AUnit>();
			if (Unit == nullptr)
			{
				return nullptr;
			}
			if (Unit->HasActorBegunPlay() == false)
			{
				Unit->DispatchBeginPlay();
			}
			Unit->SetFaction(Faction);
			SetStats(Unit, 0);
			return Unit;
		}

		static void SetStats(AUnit* Unit, int32 Defense)
		{
			UUnitStatDataAsset* Stats = NewObject<UUnitStatDataAsset>();
			Stats->BaseStats.Add(Primary::MaxHealth, 100);
			Stats->BaseStats.Add(Primary::AtkPhysical, 50);
			Stats->BaseStats.Add(Primary::DefPhysical, Defense);
			Stats->ResistanceData = NewObject<UUnitResistanceDataAsset>();
			Unit->GetStatComponent()->InitializeStats(Stats, 1);
			Unit->GetStatComponent()->S_SetCurrentHealthForDebug(100);
		}
	};

	UCombatValue_Fixed* Fixed(int32 Number)
	{
		UCombatValue_Fixed* Value = NewObject<UCombatValue_Fixed>();
		Value->Number = Number;
		return Value;
	}

	UCombatValue_Stat* Attack(int32 Percent)
	{
		UCombatValue_Stat* Value = NewObject<UCombatValue_Stat>();
		Value->StatTag = Primary::AtkPhysical;
		Value->Percent = Percent;
		return Value;
	}

	UEffect_Damage* Damage(UCombatValue* Amount)
	{
		UEffect_Damage* Effect = NewObject<UEffect_Damage>();
		FDamagePartSpec& Part = Effect->Parts.AddDefaulted_GetRef();
		Part.DamageType = SPTags::Action::Damage::True;
		Part.Amount = Amount;
		return Effect;
	}

	UStatusEffectDataAsset* StackingState(const FGameplayTag& StateTag)
	{
		UStatusEffectDataAsset* State = NewObject<UStatusEffectDataAsset>();
		State->StatusEffectTag = StateTag;
		State->StackingPolicy = EStackingPolicy::StackCounter;
		State->MaxStackCount = 5;
		State->Logic = NewObject<UStatusEffect_Buff>(State);
		return State;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStatMathPercentTest, "SynchroPost.CombatEffect.Percent",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FStatMathPercentTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("0.5% of 1000"), StatMath::ApplyPercent(1000, 5), 5.0);
	TestEqual(TEXT("Whole percent"), StatMath::PercentToString(100, true), FString(TEXT("+10")));
	TestEqual(TEXT("Tenth of a percent"), StatMath::PercentToString(-5), FString(TEXT("-0.5")));
	TestEqual(TEXT("Percent penetration before flat"), StatMath::EffectiveDefense(100, 500, 10), 40);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPenetrationTest, "SynchroPost.CombatEffect.Penetration",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPenetrationTest::RunTest(const FString& Parameters)
{
	using namespace CombatEffectTests;
	FFixture Test;
	if (Test.Setup(*this) == false)
	{
		return false;
	}

	FFixture::SetStats(Test.Enemy, 100);
	FSPHealthActionData Hit;
	Hit.Amount = 60;
	Hit.ActionTypeTags.AddTag(SPTags::Action::Damage::Physical);
	Hit.PenetrationData.PhysicalPercent = 500;	// 방어 100 → 50. 고정으로 읽으면 방어 0이 된다
	TestEqual(TEXT("50% penetration"), Test.Enemy->GetStatComponent()->ApplyHealthChange(Hit).Amount, 40);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatValueTest, "SynchroPost.CombatEffect.Values",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatValueTest::RunTest(const FString& Parameters)
{
	using namespace CombatEffectTests;
	FFixture Test;
	if (Test.Setup(*this) == false)
	{
		return false;
	}
	FEffectExecution& Execution = Test.Execution;

	// 0.5 + 0.5. 단계마다 반올림하면 2가 된다
	UCombatValue_Sum* Sum = NewObject<UCombatValue_Sum>();
	Sum->Values = { Attack(10), Attack(10) };
	TestEqual(TEXT("Rounded once at the root"), Sum->Resolve(Execution, Test.Enemy), 1);

	UCombatValue_Multiply* Multiply = NewObject<UCombatValue_Multiply>();
	TestEqual(TEXT("Empty product is zero"), Multiply->Resolve(Execution, Test.Enemy), 0);
	Multiply->Values = { Fixed(3), Attack(1000) };
	TestEqual(TEXT("Product"), Multiply->Resolve(Execution, Test.Enemy), 150);

	Execution.Params.Add(TEXT("Ratio"), 2000);
	UCombatValue_Stat* FromParam = Attack(1000);
	FromParam->Percent.ParamName = TEXT("Ratio");
	TestEqual(TEXT("Param overrides the number"), FromParam->Resolve(Execution, Test.Enemy), 100);

	Test.Enemy->GetStatComponent()->S_SetCurrentHealthForDebug(30);
	UCombatValue_Health* Health = NewObject<UCombatValue_Health>();
	Health->HealthType = ECombatHealthType::Missing;
	Health->Percent = 500;
	TestEqual(TEXT("Half of missing health"), Health->Resolve(Execution, Test.Enemy), 35);

	const FGameplayTag Burn = SPTags::StatusEffect::DoT::Burn;
	UStatusEffectDataAsset* BurnState = StackingState(Burn);
	Test.Enemy->GetStateComponent()->ApplyStatusEffect(BurnState, 2, Test.Caster);
	Test.Enemy->GetStateComponent()->ApplyStatusEffect(BurnState, 2, Test.Caster);
	UCombatValue_StateTable* Table = NewObject<UCombatValue_StateTable>();
	Table->Base = Attack(1000);
	FCombatStatePercent& BurnRow = Table->States.AddDefaulted_GetRef();
	BurnRow.StateTag = Burn;
	BurnRow.Percent = 200;
	FCombatStatePercent& BleedRow = Table->States.AddDefaulted_GetRef();
	BleedRow.StateTag = SPTags::StatusEffect::DoT::Bleed;
	BleedRow.Percent = 1000;
	TestEqual(TEXT("Only present states count"), Table->Resolve(Execution, Test.Enemy), 10);
	Table->States[0].bPerStack = true;
	TestEqual(TEXT("Per stack"), Table->Resolve(Execution, Test.Enemy), 20);

	Execution.Instigator = nullptr;
	TestEqual(TEXT("No instigator reads zero"), Attack(1000)->Resolve(Execution, Test.Enemy), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatConditionTest, "SynchroPost.CombatEffect.Conditions",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatConditionTest::RunTest(const FString& Parameters)
{
	using namespace CombatEffectTests;
	FFixture Test;
	if (Test.Setup(*this) == false)
	{
		return false;
	}
	FEffectExecution& Execution = Test.Execution;

	UCombatCondition_Compare* LowHealth = NewObject<UCombatCondition_Compare>();
	LowHealth->A = NewObject<UCombatValue_Health>();
	LowHealth->Compare = ECombatCompare::LessOrEqual;
	UCombatValue_Stat* Threshold = Attack(300);
	Threshold->Owner = ECombatValueOwner::Target;
	Threshold->StatTag = Primary::MaxHealth;
	LowHealth->B = Threshold;
	TestFalse(TEXT("Full health"), LowHealth->Check(Execution, Test.Enemy));
	Test.Enemy->GetStatComponent()->S_SetCurrentHealthForDebug(30);
	TestTrue(TEXT("Exactly 30%"), LowHealth->Check(Execution, Test.Enemy));

	UCombatCondition_Relation* IsEnemy = NewObject<UCombatCondition_Relation>();
	TestTrue(TEXT("Enemy"), IsEnemy->Check(Execution, Test.Enemy));
	TestFalse(TEXT("Self is not enemy"), IsEnemy->Check(Execution, Test.Caster));
	Test.Enemy->GetStatComponent()->S_SetCurrentHealthForDebug(0);
	TestTrue(TEXT("Unit died"), Test.Enemy->IsDead());
	TestTrue(TEXT("Dead enemy is still an enemy"), IsEnemy->Check(Execution, Test.Enemy));

	UCombatCondition_Not* NotEnemy = NewObject<UCombatCondition_Not>();
	NotEnemy->Condition = IsEnemy;
	UCombatCondition_All* All = NewObject<UCombatCondition_All>();
	UCombatCondition_Any* Any = NewObject<UCombatCondition_Any>();
	TestTrue(TEXT("Empty All passes"), All->Check(Execution, Test.Enemy));
	TestFalse(TEXT("Empty Any fails"), Any->Check(Execution, Test.Enemy));
	All->Conditions = { IsEnemy, NotEnemy };
	Any->Conditions = { NotEnemy, IsEnemy };
	TestFalse(TEXT("All"), All->Check(Execution, Test.Enemy));
	TestTrue(TEXT("Any"), Any->Check(Execution, Test.Enemy));

	const FGameplayTag Stun = SPTags::StatusEffect::CC::Stun;
	UCombatCondition_Tag* Stunned = NewObject<UCombatCondition_Tag>();
	Stunned->Owner = ECombatValueOwner::Instigator;
	Stunned->Query = FGameplayTagQuery::MakeQuery_MatchAnyTags(FGameplayTagContainer(Stun));
	TestFalse(TEXT("Not stunned"), Stunned->Check(Execution, Test.Enemy));
	Test.Caster->GetStateComponent()->ApplyStatusEffect(StackingState(Stun), 1, Test.Enemy);
	TestTrue(TEXT("Stunned"), Stunned->Check(Execution, Test.Enemy));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatEffectHealthTest, "SynchroPost.CombatEffect.Health",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatEffectHealthTest::RunTest(const FString& Parameters)
{
	using namespace CombatEffectTests;
	FFixture Test;
	if (Test.Setup(*this) == false)
	{
		return false;
	}
	FEffectExecution& Execution = Test.Execution;
	Test.Caster->GetStatComponent()->S_SetCurrentHealthForDebug(10);
	Test.Enemy->GetStatComponent()->S_SetCurrentHealthForDebug(60);

	UEffect_Damage* Slash = Damage(Attack(1000));
	Slash->EffectName = TEXT("Slash");
	Slash->RecordName = TEXT("Dealt");
	Slash->Execute(Execution);
	Slash->Execute(Execution);
	TestTrue(TEXT("Enemy killed"), Test.Enemy->IsDead());
	TestEqual(TEXT("Overkill excluded: 50 + 10"), Execution.RecordedValues.FindRef(TEXT("Dealt")), 60);

	UEffect_Heal* LifeSteal = NewObject<UEffect_Heal>();
	LifeSteal->TargetType = ECombatEffectTarget::Instigator;
	UCombatValue_Recorded* Dealt = NewObject<UCombatValue_Recorded>();
	Dealt->RecordName = TEXT("Dealt");
	Dealt->Percent = 500;
	LifeSteal->Amount = Dealt;
	LifeSteal->Execute(Execution);
	TestEqual(TEXT("Heal half of damage dealt"), Test.Caster->GetStatComponent()->GetCurrentHealth(), 40);

	Slash->Execute(Execution);
	TestEqual(TEXT("Dead target leaves no record"), Execution.Records.Num(), 3);
	TestEqual(TEXT("Count by name"), EffectRecords::CountResults(Execution.Records, TEXT("Slash"), EEffectResultCount::All), 2);
	TestEqual(TEXT("One kill"), EffectRecords::CountResults(Execution.Records, TEXT("Slash"), EEffectResultCount::Kill), 1);
	if (const FHealthRecord* Last = Execution.Records[1].Data.GetPtr<FHealthRecord>())
	{
		TestEqual(TEXT("Overkill can be derived"), Last->ActionData.Amount - (Last->HealthBefore - Last->HealthAfter), 40);
	}
	else
	{
		AddError(TEXT("Second record is not a health record"));
	}

	const TArray<FCombatEventTarget> EventTargets = EffectRecords::BuildEventTargets(Execution.Targets, Execution.Records);
	if (TestEqual(TEXT("Enemy and caster"), EventTargets.Num(), 2))
	{
		TestEqual(TEXT("Both hits kept"), EventTargets[0].Hits.Num(), 2);
		TestEqual(TEXT("Health before first hit"), EventTargets[0].HealthBeforeChange, 60);
		TestEqual(TEXT("Health after last hit"), EventTargets[0].HealthAfterChange, 0);
		TestEqual(TEXT("Amounts merged"), EventTargets[0].ActionData.Amount, 100);
		TestEqual(TEXT("Caster healed"), EventTargets[1].HealthAfterChange, 40);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatEffectStateTest, "SynchroPost.CombatEffect.States",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatEffectStateTest::RunTest(const FString& Parameters)
{
	using namespace CombatEffectTests;
	FFixture Test;
	if (Test.Setup(*this) == false)
	{
		return false;
	}
	FEffectExecution& Execution = Test.Execution;
	const FGameplayTag Burn = SPTags::StatusEffect::DoT::Burn;
	UStateComponent* States = Test.Enemy->GetStateComponent();

	UEffect_ApplyState* Apply = NewObject<UEffect_ApplyState>();
	Apply->StateData = StackingState(Burn);
	Apply->Stacks = 3;
	Apply->Chance = 0;
	Apply->Execute(Execution);
	TestEqual(TEXT("0% never applies"), States->GetStatusEffectCount(Burn), 0);

	TArray<FCombatEventTarget> EventTargets = EffectRecords::BuildEventTargets(Execution.Targets, Execution.Records);
	TestTrue(TEXT("Missed target is still presented"), EventTargets.Num() == 1 && EventTargets[0].Target.Get() == Test.Enemy);

	Apply->Chance = StatMath::PercentScale;
	Apply->Execute(Execution);
	TestEqual(TEXT("Three stacks"), States->GetStatusEffectCount(Burn), 3);
	EventTargets = EffectRecords::BuildEventTargets(Execution.Targets, Execution.Records);
	TestTrue(TEXT("Applied tag reaches the event"), EventTargets.Num() == 1 && EventTargets[0].AppliedStateTags.HasTagExact(Burn));

	UEffect_RemoveState* Remove = NewObject<UEffect_RemoveState>();
	Remove->StateTags.AddTag(Burn);
	Remove->RecordName = TEXT("Removed");
	Remove->Execute(Execution);
	TestEqual(TEXT("All stacks removed"), States->GetStatusEffectCount(Burn), 0);
	TestEqual(TEXT("Removed stacks recorded"), Execution.RecordedValues.FindRef(TEXT("Removed")), 3);

	Apply->Execute(Execution);
	Apply->bRemoveIfPresent = true;
	Apply->Execute(Execution);
	TestEqual(TEXT("Toggle removes"), States->GetStatusEffectCount(Burn), 0);
	return true;
}
#endif

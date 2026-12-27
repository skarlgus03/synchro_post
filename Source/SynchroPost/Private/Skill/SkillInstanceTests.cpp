#include "Skill/SkillInstance.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Framework/CombatEventComponent.h"
#include "Framework/GridManager.h"
#include "Framework/SPGameState.h"
#include "Grid/TileMapDataAsset.h"
#include "Misc/AutomationTest.h"
#include "Misc/DataValidation.h"
#include "Skill/CombatCondition.h"
#include "Skill/CombatHitArea.h"
#include "Skill/CombatPresentation.h"
#include "Skill/CombatTargetingContext.h"
#include "Skill/CombatValue.h"
#include "Skill/Effect_HealthChange.h"
#include "Skill/SkillActivation.h"
#include "Skill/SkillAimRule.h"
#include "Skill/SkillDataAsset.h"
#include "Skill/Step_Branch.h"
#include "Skill/Step_Wait.h"
#include "StatusEffect/StatusEffectDataAsset.h"
#include "StatusEffect/StatusEffect_Buff.h"
#include "Tests/AutomationCommon.h"
#include "Types/SPGameplayTags.h"
#include "Unit/SkillComponent.h"
#include "Unit/StatComponent.h"
#include "Unit/StateComponent.h"
#include "Unit/Unit.h"
#include "Unit/UnitDataAsset.h"
#include "Unit/UnitResistanceDataAsset.h"
#include "Unit/UnitStatDataAsset.h"

namespace SkillInstanceTests
{
	const FIntPoint CasterCoord(2, 2);
	const FIntPoint EnemyCoord(3, 2);

	// 그리드 위의 시전자와 적, 스킬 하나 (자원 AP 3, 피해 10)
	struct FFixture
	{
		FTestWorldWrapper WorldWrapper;
		UGridManager* Grid = nullptr;
		AUnit* Caster = nullptr;
		AUnit* Enemy = nullptr;
		USkillComponent* Skills = nullptr;
		USkillDataAsset* Asset = nullptr;
		USkillActivation_Manual* Manual = nullptr;
		USkillAimRule_SelectTiles* AimRule = nullptr;
		UCombatHitArea_Pattern* HitArea = nullptr;
		FGameplayTag Slot = SPTags::Skill::Slot::Unit::Skill1;
		FGameplayTag AP = SPTags::Skill::Resource::AP;

		bool Setup(FAutomationTestBase& Test)
		{
			if (WorldWrapper.CreateTestWorld(EWorldType::Game) == false)
			{
				WorldWrapper.ForwardErrorMessages(&Test);
				return false;
			}
			UWorld* World = WorldWrapper.GetTestWorld();
			World->InitializeActorsForPlay(FURL());
			ASPGameState* State = World->SpawnActor<ASPGameState>();
			World->SetGameState(State);
			State->GetCombatEventComponent()->SetDebugSkipPresentation(true);
			Grid = World->GetSubsystem<UGridManager>();
			Grid->LoadGrid(NewObject<UTileMapDataAsset>());

			Asset = NewObject<USkillDataAsset>();
			Manual = NewObject<USkillActivation_Manual>(Asset);
			AimRule = NewObject<USkillAimRule_SelectTiles>(Manual);
			AimRule->CastRange = 2;
			Manual->AimRule = AimRule;
			Asset->Activations.Add(Manual);
			HitArea = NewObject<UCombatHitArea_Pattern>(Asset);
			Asset->HitArea = HitArea;
			AddDamage(10);

			Caster = SpawnUnit(EFaction::Player, CasterCoord);
			Enemy = SpawnUnit(EFaction::Enemy, EnemyCoord);
			if (Test.TestNotNull(TEXT("Caster"), Caster) == false || Test.TestNotNull(TEXT("Enemy"), Enemy) == false)
			{
				return false;
			}
			Skills = Caster->GetSkillComponent();
			return true;
		}

		AUnit* SpawnUnit(EFaction Faction, const FIntPoint& Coord)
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
			UUnitStatDataAsset* Stats = NewObject<UUnitStatDataAsset>();
			Stats->BaseStats.Add(SPTags::Stat::Combat::Primary::MaxHealth, 100);
			Stats->ResistanceData = NewObject<UUnitResistanceDataAsset>();
			Unit->GetStatComponent()->InitializeStats(Stats, 1);
			Unit->GetStatComponent()->S_SetCurrentHealthForDebug(100);
			Grid->SetUnitAt(Coord, Unit);
			Unit->SetGridPosition(Coord);
			return Unit;
		}

		UEffect_Damage* AddDamage(int32 Amount)
		{
			UEffect_Damage* Effect = NewObject<UEffect_Damage>(Asset);
			FDamagePartSpec& Part = Effect->Parts.AddDefaulted_GetRef();
			Part.DamageType = SPTags::Action::Damage::True;
			UCombatValue_Fixed* Value = NewObject<UCombatValue_Fixed>(Effect);
			Value->Number = Amount;
			Part.Amount = Value;
			Asset->EffectSet.Effects.Add(Effect);
			return Effect;
		}

		// 스킬 DA를 다 고친 뒤에 부른다 (파라미터는 이때 읽는다)
		void Equip()
		{
			UUnitDataAsset* UnitData = NewObject<UUnitDataAsset>();
			UnitData->SkillDataAssetMap.Add(Slot, Asset);
			UnitData->UnitStatData = NewObject<UUnitStatDataAsset>();
			FSkillResource& Resource = UnitData->UnitStatData->SkillResources.AddDefaulted_GetRef();
			Resource.ResourceTag = AP;
			Resource.Value = 3;
			Skills->InitializeSkillComponent(UnitData);
		}

		bool Use(const TArray<FIntPoint>& Tiles)
		{
			FSkillTargetData Target;
			Target.SelectedTiles = Tiles;
			return Skills->ExecuteSkill(Slot, Target);
		}

		static int32 Health(const AUnit* Unit) { return Unit->GetStatComponent()->GetCurrentHealth(); }
	};

	FCombatTargetingContext ContextAt(const UGridManager* Grid)
	{
		FCombatTargetingContext Context;
		Context.Grid = Grid;
		Context.CasterCoordinate = CasterCoord;
		Context.CasterFaction = EFaction::Player;
		return Context;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkillActivationTest, "SynchroPost.Skill.Activation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkillActivationTest::RunTest(const FString& Parameters)
{
	using namespace SkillInstanceTests;
	FFixture Test;
	if (Test.Setup(*this) == false)
	{
		return false;
	}
	FSkillCost& Cost = Test.Manual->Cost.AddDefaulted_GetRef();
	Cost.ResourceTag = Test.AP;
	Cost.Amount.ParamName = TEXT("Price");
	Test.Asset->Params.Add(TEXT("Price")).Value = 2;
	Test.Manual->Cooldown = 2;
	Test.Equip();

	AddExpectedMessage(TEXT("실행 거부"), ELogVerbosity::Warning, EAutomationExpectedErrorFlags::Contains, 4);
	TestFalse(TEXT("Out of range is rejected"), Test.Use({ FIntPoint(9, 9) }));
	TestEqual(TEXT("Rejection spends nothing"), Test.Skills->FindResource(Test.AP)->Value, 3);

	TestTrue(TEXT("Used"), Test.Use({ EnemyCoord }));
	TestEqual(TEXT("Damage applied"), FFixture::Health(Test.Enemy), 90);
	TestEqual(TEXT("Cost read from the param"), Test.Skills->FindResource(Test.AP)->Value, 1);
	TestEqual(TEXT("Cooldown shown for the slot"), Test.Skills->GetRemainingCooldownTurns(Test.Slot), 2);
	TestFalse(TEXT("On cooldown"), Test.Use({ EnemyCoord }));

	// 다른 이름의 발동 방식은 같은 스킬이라도 쿨다운과 비용을 나누지 않는다
	USkillActivation_Manual* Other = NewObject<USkillActivation_Manual>(Test.Asset);
	Other->Label = TEXT("Other");
	const USkillInstance* Skill = Test.Skills->FindSkillByTag(Test.Slot);
	TestTrue(TEXT("Cooldown is per activation"), Skill->S_CanActivate(*Other));

	Test.Skills->ReduceCooldownsByOneTurn();
	TestEqual(TEXT("One turn left"), Test.Skills->GetRemainingCooldownTurns(Test.Slot), 1);
	Test.Skills->ReduceCooldownsByOneTurn();
	TestEqual(TEXT("Cooldown over"), Test.Skills->GetRemainingCooldownTurns(Test.Slot), 0);
	TestFalse(TEXT("Not enough resource"), Test.Skills->CanExecuteSkill(Test.Slot));
	Test.Skills->HandleUnitTurnStart(Test.Caster);
	TestTrue(TEXT("Refilled on turn start"), Test.Skills->CanExecuteSkill(Test.Slot));

	UStatusEffectDataAsset* Stun = NewObject<UStatusEffectDataAsset>();
	Stun->StatusEffectTag = SPTags::StatusEffect::CC::Stun;
	Stun->Logic = NewObject<UStatusEffect_Buff>(Stun);
	Test.Caster->GetStateComponent()->ApplyStatusEffect(Stun, 1, Test.Enemy);
	TestFalse(TEXT("Stunned"), Test.Use({ EnemyCoord }));
	Test.Manual->BlockingTags.Reset();
	TestTrue(TEXT("Not blocked without the tag"), Test.Skills->CanExecuteSkill(Test.Slot));

	Test.Caster->GetStatComponent()->S_SetCurrentHealthForDebug(0);
	TestTrue(TEXT("Caster is dead"), Test.Caster->IsDead());
	TestFalse(TEXT("Dead units cannot use skills"), Test.Use({ EnemyCoord }));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkillAimRuleTest, "SynchroPost.Skill.AimRule",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkillAimRuleTest::RunTest(const FString& Parameters)
{
	using namespace SkillInstanceTests;
	FFixture Test;
	if (Test.Setup(*this) == false)
	{
		return false;
	}
	FCombatTargetingContext Context = ContextAt(Test.Grid);
	Context.Caster = Test.Caster;
	const FIntPoint Empty(2, 3);

	TestTrue(TEXT("Enemy"), Test.AimRule->CanSelectAll(Context, { EnemyCoord }));
	TestFalse(TEXT("Empty tile not in the mask"), Test.AimRule->CanSelectAll(Context, { Empty }));
	TestFalse(TEXT("Nothing selected"), Test.AimRule->CanSelectAll(Context, {}));
	TestEqual(TEXT("Diamond of range 2"), Test.AimRule->GetRangeTiles(Context).Num(), 13);

	Test.AimRule->SelectionMask |= static_cast<int32>(ESkillTargetFlags::EmptyTile);
	Test.AimRule->SelectionCount = 2;
	TestTrue(TEXT("Two different tiles"), Test.AimRule->CanSelectAll(Context, { EnemyCoord, Empty }));
	TestFalse(TEXT("Same tile twice"), Test.AimRule->CanSelectAll(Context, { Empty, Empty }));
	TestFalse(TEXT("Too few"), Test.AimRule->CanSelectAll(Context, { Empty }));

	// 그리드 밖은 점유자가 없어 빈 칸처럼 보인다
	Test.AimRule->SelectionCount = 1;
	Test.AimRule->CastRange = 5;
	TestFalse(TEXT("Outside the grid"), Test.AimRule->CanSelectAll(Context, { FIntPoint(-1, 2) }));

	const TMap<FName, int32> Params = { { TEXT("Range"), 1 } };
	Test.AimRule->CastRange.ParamName = TEXT("Range");
	Context.Params = &Params;
	TestFalse(TEXT("Range from the param"), Test.AimRule->IsInRange(Context, FIntPoint(4, 2)));
	Test.AimRule->CastRange = -3;
	TestEqual(TEXT("Negative range is the own tile"), Test.AimRule->GetRangeTiles(Context).Num(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatHitAreaTest, "SynchroPost.Skill.HitArea",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatHitAreaTest::RunTest(const FString& Parameters)
{
	using namespace SkillInstanceTests;
	FFixture Test;
	if (Test.Setup(*this) == false)
	{
		return false;
	}
	FCombatTargetingContext Context = ContextAt(Test.Grid);
	Context.Caster = Test.Caster;

	TestTrue(TEXT("Empty pattern is the center"), Test.HitArea->GetTiles(Context, EnemyCoord) == TArray<FIntPoint>{ EnemyCoord });

	// 앞으로 한 칸 더. 동쪽을 찍으면 동쪽으로 돈다
	Test.HitArea->Offsets = { FIntPoint(0, 0), FIntPoint(0, 1) };
	Test.HitArea->bRotateToCasterDirection = true;
	TestTrue(TEXT("Rotated east"), Test.HitArea->GetTiles(Context, EnemyCoord).Contains(FIntPoint(4, 2)));

	AUnit* Second = Test.SpawnUnit(EFaction::Enemy, FIntPoint(4, 2));
	const TArray<FAffectedTarget> Targets = Test.HitArea->GatherTargets(Context, { EnemyCoord, FIntPoint(4, 2) });
	TestTrue(TEXT("Overlapping areas hit once"), Targets.Num() == 2 && Targets[0].Actor == Test.Enemy && Targets[1].Actor == Second);

	Test.HitArea->bRotateToCasterDirection = false;
	Test.HitArea->Offsets = { FIntPoint(0, 0), FIntPoint(-1, 0) };
	TestEqual(TEXT("Caster is not in the mask"), Test.HitArea->GatherTargets(Context, { EnemyCoord }).Num(), 1);
	Test.HitArea->TargetMask |= static_cast<int32>(ESkillTargetFlags::Self);
	TestEqual(TEXT("Caster in the mask"), Test.HitArea->GatherTargets(Context, { EnemyCoord }).Num(), 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkillCastConditionTest, "SynchroPost.Skill.CastConditions",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkillCastConditionTest::RunTest(const FString& Parameters)
{
	using namespace SkillInstanceTests;
	FFixture Test;
	if (Test.Setup(*this) == false)
	{
		return false;
	}

	// "체력이 가득한 적": 첫 줄의 피해 뒤에는 거짓이지만 결과는 시전하는 순간에 정해졌다
	UCombatCondition_Compare* FullHealth = NewObject<UCombatCondition_Compare>();
	FullHealth->A = NewObject<UCombatValue_Health>();
	UCombatValue_Fixed* Hundred = NewObject<UCombatValue_Fixed>();
	Hundred->Number = 100;
	FullHealth->B = Hundred;
	FCombatCastCondition& CastCondition = Test.Asset->EffectSet.CastConditions.AddDefaulted_GetRef();
	CastCondition.Name = TEXT("FullHealth");
	CastCondition.Condition = FullHealth;

	UCombatCondition_CastConditionMet* WasMet = NewObject<UCombatCondition_CastConditionMet>();
	WasMet->CastConditionName = TEXT("FullHealth");
	Test.AddDamage(5)->Condition = WasMet;
	UCombatCondition_CastConditionMet* IsManual = NewObject<UCombatCondition_CastConditionMet>();
	IsManual->CastConditionName = TEXT("Manual");
	Test.AddDamage(1)->Condition = IsManual;

	Test.AimRule->SelectionMask |= static_cast<int32>(ESkillTargetFlags::EmptyTile);
	Test.HitArea->Offsets = { FIntPoint(0, 0), FIntPoint(1, 0) };
	Test.Equip();

	TestTrue(TEXT("First use"), Test.Use({ EnemyCoord }));
	TestEqual(TEXT("Checked before the first effect"), FFixture::Health(Test.Enemy), 84);
	TestTrue(TEXT("Second use"), Test.Use({ EnemyCoord }));
	TestEqual(TEXT("No longer full health"), FFixture::Health(Test.Enemy), 73);

	// 빈 칸을 찍으면 기준 유닛이 없다. 옆의 적이 맞아도 조건은 거짓이다
	Test.Enemy->GetStatComponent()->S_SetCurrentHealthForDebug(100);
	Test.Grid->MoveUnitAt(FIntPoint(3, 3), Test.Enemy);
	TestTrue(TEXT("Aim at an empty tile"), Test.Use({ FIntPoint(2, 3) }));
	TestEqual(TEXT("Hit without the condition"), FFixture::Health(Test.Enemy), 89);

	FCombatEffectSet EmptyCondition;
	EmptyCondition.CastConditions.AddDefaulted_GetRef().Name = TEXT("Forgotten");
	FEffectExecution Forgotten;
	EmptyCondition.S_Execute(Forgotten, Test.Enemy);
	TestTrue(TEXT("A condition without a body is not met"), Forgotten.MetCastConditions.IsEmpty());

	FEffectExecution Execution;
	Execution.MetCastConditions = { TEXT("Manual") };
	TestTrue(TEXT("Met conditions reach the event"), Execution.MakeEventPayload().MetCastConditions.Contains(TEXT("Manual")));
	return true;
}

#if WITH_EDITOR
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkillDataValidationTest, "SynchroPost.Skill.Validation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkillDataValidationTest::RunTest(const FString& Parameters)
{
	using namespace SkillInstanceTests;
	FFixture Test;
	if (Test.Setup(*this) == false)
	{
		return false;
	}
	auto CountErrors = [&Test]()
	{
		FDataValidationContext Context;
		Test.Asset->IsDataValid(Context);
		return static_cast<int32>(Context.GetNumErrors());
	};
	TestEqual(TEXT("Good skill"), CountErrors(), 0);
	FDataValidationContext GoodContext;
	TestTrue(TEXT("Good skill is reported as valid"), Test.Asset->IsDataValid(GoodContext) == EDataValidationResult::Valid);

	Test.Manual->Cost.AddDefaulted_GetRef().ResourceTag = Test.AP;
	TestEqual(TEXT("One cost per resource"), CountErrors(), 0);
	Test.Manual->Cost.AddDefaulted_GetRef().ResourceTag = Test.AP;
	TestEqual(TEXT("Same resource twice"), CountErrors(), 1);
	Test.Manual->Cost[1].ResourceTag = FGameplayTag();
	TestEqual(TEXT("Empty resource"), CountErrors(), 1);
	Test.Manual->Cost.Reset();

	// 조각 배열 안에 끼운 값 부품까지 따라가야 찾는다
	UEffect_Damage* Damage = Cast<UEffect_Damage>(Test.Asset->EffectSet.Effects[0]);
	UCombatValue_Stat* Ratio = NewObject<UCombatValue_Stat>(Damage);
	Ratio->Percent.ParamName = TEXT("Ratio");
	Damage->Parts[0].Amount = Ratio;
	TestEqual(TEXT("Unknown param"), CountErrors(), 1);
	Test.Asset->Params.Add(TEXT("Ratio")).Value = 1200;
	TestEqual(TEXT("Flat param in a percent field"), CountErrors(), 1);
	Test.Asset->Params[TEXT("Ratio")].Unit = ESkillParamUnit::Percent;
	TestEqual(TEXT("Percent param"), CountErrors(), 0);
	Test.Manual->Cooldown.ParamName = TEXT("Ratio");
	TestEqual(TEXT("Percent param in a flat field"), CountErrors(), 1);
	Test.Manual->Cooldown.ParamName = NAME_None;

	UCombatCondition_CastConditionMet* WasMet = NewObject<UCombatCondition_CastConditionMet>(Damage);
	WasMet->CastConditionName = TEXT("Burning");
	Damage->Condition = WasMet;
	TestEqual(TEXT("Unknown cast condition"), CountErrors(), 1);
	Test.Asset->EffectSet.CastConditions.AddDefaulted_GetRef().Name = TEXT("Burning");
	TestEqual(TEXT("Cast condition without a body"), CountErrors(), 1);
	Test.Asset->EffectSet.CastConditions[0].Condition = NewObject<UCombatCondition_Tag>(Test.Asset);
	TestEqual(TEXT("Known cast condition"), CountErrors(), 0);
	FCombatCastCondition& Colliding = Test.Asset->EffectSet.CastConditions.AddDefaulted_GetRef();
	Colliding.Name = TEXT("Manual");
	Colliding.Condition = NewObject<UCombatCondition_Tag>(Test.Asset);
	TestEqual(TEXT("Cast condition collides with the label"), CountErrors(), 1);
	Test.Asset->EffectSet.CastConditions.Pop();

	// 저장되지 않는 연출 Step: 빈 칸, 에셋 밖의 객체
	TArray<TObjectPtr<UPresentationStep>>& Steps = Test.Asset->EffectSet.PresentationSteps;
	Steps.Add(NewObject<UStep_Wait>(Test.Asset));
	TestEqual(TEXT("Step inside the asset"), CountErrors(), 0);
	Steps.Add(nullptr);
	TestEqual(TEXT("Empty step"), CountErrors(), 1);
	Steps[1] = NewObject<UStep_Wait>();
	TestEqual(TEXT("Step outside the asset"), CountErrors(), 1);
	Steps.Pop();

	// 분기 안의 Step은 분기에 속해야 재생할 때 같이 복제된다
	UStep_Branch* Branch = NewObject<UStep_Branch>(Test.Asset);
	Steps.Add(Branch);
	Branch->ElseSteps.Add(NewObject<UStep_Wait>(Branch));
	TestEqual(TEXT("Step inside its branch"), CountErrors(), 0);
	Branch->ElseSteps[0] = NewObject<UStep_Wait>(Test.Asset);
	TestEqual(TEXT("Branch step that belongs to the asset"), CountErrors(), 1);
	Steps.Pop();

	Test.Asset->HitArea = nullptr;
	Test.Manual->AimRule = nullptr;
	TestEqual(TEXT("Missing hit area and aim rule"), CountErrors(), 2);

	UUnitDataAsset* Unit = NewObject<UUnitDataAsset>();
	Unit->SkillDataAssetMap.Add(Test.Slot, Test.Asset);
	FDataValidationContext Silenced;
	Unit->IsDataValid(Silenced);
	TestEqual(TEXT("Skill1 blocked by silence"), static_cast<int32>(Silenced.GetNumWarnings()), 1);
	Test.Manual->BlockingTags = FGameplayTagContainer(SPTags::StatusEffect::CC::Silence.GetTag().RequestDirectParent());
	FDataValidationContext ParentTag;
	Unit->IsDataValid(ParentTag);
	TestEqual(TEXT("Skill1 blocked by a parent of silence"), static_cast<int32>(ParentTag.GetNumWarnings()), 1);
	return true;
}
#endif
#endif

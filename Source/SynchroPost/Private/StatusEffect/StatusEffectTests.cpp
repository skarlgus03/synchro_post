#include "Skill/AutoTriggerTestFixture.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace StatusEffectTests
{
	using namespace AutoTriggerTests;

	const FGameplayTag Burn() { return SPTags::StatusEffect::DoT::Burn; }
	const FGameplayTag Weakness() { return SPTags::StatusEffect::Debuff::Weakness; }
	const FGameplayTag Attack() { return SPTags::Stat::Combat::Primary::AtkPhysical; }

	void SetAttack(FFixture& Test, AUnit* Unit, int32 Value)
	{
		UUnitStatDataAsset* Stats = NewObject<UUnitStatDataAsset>();
		Stats->BaseStats = Test.DataByUnit[Unit]->UnitStatData->BaseStats;
		Stats->BaseStats.Add(Attack(), Value);
		Stats->ResistanceData = NewObject<UUnitResistanceDataAsset>();
		Unit->GetStatComponent()->InitializeStats(Stats, 1);
		FFixture::SetHealth(Unit, 100);
	}

	FStatusEffectTrigger& AddTrigger(UStatusEffectDataAsset* StateData, ECombatIncidentType Type, ECombatIncidentRole MyRole, EAutoTriggerCenter Center)
	{
		FStatusEffectTrigger& StateTrigger = StateData->Triggers.AddDefaulted_GetRef();
		StateTrigger.Trigger.IncidentType = Type;
		StateTrigger.Trigger.MyRole = MyRole;
		StateTrigger.Trigger.Center = Center;
		return StateTrigger;
	}

	UEffect_Damage* AddStateDamage(UStatusEffectDataAsset* StateData, FStatusEffectTrigger& StateTrigger, UCombatValue* Amount)
	{
		UEffect_Damage* Effect = NewObject<UEffect_Damage>(StateData);
		FDamagePartSpec& Part = Effect->Parts.AddDefaulted_GetRef();
		Part.DamageType = SPTags::Action::Damage::True;
		// 끼운 부품은 끼운 객체에 속해야 한다 (저장 검사)
		Amount->Rename(nullptr, Effect);
		Part.Amount = Amount;
		StateTrigger.EffectSet.Effects.Add(Effect);
		return Effect;
	}

	// 건 사람의 공격력 × 자기 스택
	UCombatValue* AttackPerStack(UObject* Outer)
	{
		UCombatValue_Multiply* Product = NewObject<UCombatValue_Multiply>(Outer);
		UCombatValue_Stat* Stat = NewObject<UCombatValue_Stat>(Product);
		Stat->StatTag = Attack();
		Product->Values = { Stat, NewObject<UCombatValue_SourceStateStack>(Product) };
		return Product;
	}

	UStatusEffectDataAsset* MakeBurn(int32 MaxStacks)
	{
		UStatusEffectDataAsset* StateData = MakeState(Burn(), MaxStacks);
		StateData->StackGrouping = EStateStackGrouping::PerInstigator;
		FStatusEffectTrigger& AtTurnEnd = AddTrigger(StateData, ECombatIncidentType::TurnEnd, ECombatIncidentRole::Victim, EAutoTriggerCenter::Self);
		AddStateDamage(StateData, AtTurnEnd, AttackPerStack(StateData));
		return StateData;
	}

	UEffect_ApplyState* AddApply(UObject* Outer, FCombatEffectSet& EffectSet, UStatusEffectDataAsset* StateData, int32 Stacks, int32 Duration)
	{
		UEffect_ApplyState* Effect = NewObject<UEffect_ApplyState>(Outer);
		Effect->StateData = StateData;
		Effect->Stacks = Stacks;
		Effect->Duration = Duration;
		EffectSet.Effects.Add(Effect);
		return Effect;
	}

	UEffect_RemoveState* AddRemoveSelf(UStatusEffectDataAsset* StateData, FStatusEffectTrigger& StateTrigger, int32 Stacks)
	{
		UEffect_RemoveState* Effect = NewObject<UEffect_RemoveState>(StateData);
		Effect->TargetType = ECombatEffectTarget::StateBearer;
		Effect->bOnlyThisState = true;
		Effect->Stacks = Stacks;
		StateTrigger.EffectSet.Effects.Add(Effect);
		return Effect;
	}

	int32 Stacks(const AUnit* Unit, const FGameplayTag& Tag) { return Unit->GetStateComponent()->GetStatusEffectCount(Tag); }
}

#define STATUS_EFFECT_TEST(ClassName, TestName) IMPLEMENT_SIMPLE_AUTOMATION_TEST(ClassName, "SynchroPost.StatusEffect." TestName, \
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

STATUS_EFFECT_TEST(FStatusEffectBurnTest, "Burn")
bool FStatusEffectBurnTest::RunTest(const FString& Parameters)
{
	using namespace StatusEffectTests;
	FFixture Test;
	if (Test.Setup(*this) == false)
	{
		return false;
	}
	AUnit* A = Test.SpawnUnit(EFaction::Player, FIntPoint(2, 2));
	AUnit* Ally = Test.SpawnUnit(EFaction::Player, FIntPoint(2, 4));
	AUnit* B = Test.SpawnUnit(EFaction::Enemy, FIntPoint(5, 2));
	SetAttack(Test, A, 10);
	SetAttack(Test, Ally, 3);
	Test.Start();

	UStatusEffectDataAsset* BurnState = MakeBurn(5);
	B->GetStateComponent()->S_ApplyState({ BurnState, 2, 2, A });
	B->GetStateComponent()->S_ApplyState({ BurnState, 1, 2, Ally });
	SetAttack(Test, A, 50);
	FFixture::SetHealth(A, 0);
	TestTrue(TEXT("A is dead"), A->IsDead());

	// 죽은 A의 턴은 건너뛴다. Ally → B
	while (Test.Turns->GetCurrentUnit() != B)
	{
		Test.Turns->EndCurrentUnitTurn();
	}
	Test.Turns->EndCurrentUnitTurn();
	TestEqual(TEXT("Each burn uses its own stacks and the attack at apply time"), FFixture::Health(B), 100 - 10 * 2 - 3);
	TestEqual(TEXT("One turn left"), Stacks(B, Burn()), 3);

	const TArray<FStateTagEntry>& States = B->GetStateComponent()->GetStates();
	TestTrue(TEXT("Applied order"), States.Num() == 2 && States[0].Instigator == A && States[1].Instigator == Ally);

	// 지금 값을 쓰는 상태는 산 사람의 강화를 따라간다
	BurnState->InstigatorStatBasis = EInstigatorStatBasis::Live;
	SetAttack(Test, Ally, 5);
	const int32 Before = FFixture::Health(B);
	while (Test.Turns->GetCurrentUnit() != B)
	{
		Test.Turns->EndCurrentUnitTurn();
	}
	Test.Turns->EndCurrentUnitTurn();
	TestEqual(TEXT("Live basis falls back to the snapshot for the dead"), FFixture::Health(B), Before - 10 * 2 - 5);
	TestEqual(TEXT("Expired"), Stacks(B, Burn()), 0);
	return true;
}

STATUS_EFFECT_TEST(FStatusEffectStackingTest, "Stacking")
bool FStatusEffectStackingTest::RunTest(const FString& Parameters)
{
	using namespace StatusEffectTests;
	FFixture Test;
	if (Test.Setup(*this) == false)
	{
		return false;
	}
	AUnit* A = Test.SpawnUnit(EFaction::Player, FIntPoint(2, 2));
	AUnit* Ally = Test.SpawnUnit(EFaction::Player, FIntPoint(2, 4));
	AUnit* B = Test.SpawnUnit(EFaction::Enemy, FIntPoint(5, 2));
	UStateComponent* States = B->GetStateComponent();
	const TArray<FStateTagEntry>& Entries = States->GetStates();

	UStatusEffectDataAsset* StateData = MakeState(Weakness(), 3);
	StateData->Params.Add(TEXT("Power")).Value = 10;
	auto Spec = [StateData](AActor* Instigator, int32 StackCount, int32 Duration, int32 Power)
	{
		FStateApplySpec Result{ StateData, StackCount, Duration, Instigator };
		Result.ParamOverrides.Add({ TEXT("Power"), Power });
		return Result;
	};

	// 대상당 하나 + 마지막 것
	States->S_ApplyState(Spec(A, 2, 5, 20));
	States->S_ApplyState(Spec(Ally, 2, 3, 15));
	TestTrue(TEXT("Latest: one group, capped, longer duration, new numbers"), Entries.Num() == 1 && Entries[0].StackCount == 3
		&& Entries[0].RemainingDuration == 5 && Entries[0].Instigator == Ally && Entries[0].GetFinalParams().FindRef(TEXT("Power")) == 15);
	States->S_ApplyState(Spec(A, 1, StatusEffectConst::Infinite, 15));
	TestEqual(TEXT("Infinite is the longest"), Entries[0].RemainingDuration, StatusEffectConst::Infinite);
	States->S_ClearAllStates();
	TestTrue(TEXT("Cleared"), Entries.IsEmpty());

	// 센 것
	StateData->MaxStackCount = 1;
	StateData->ReapplyRule = EStateReapplyRule::Strongest;
	UCombatValue_Fixed* Strength = NewObject<UCombatValue_Fixed>(StateData);
	Strength->Number.ParamName = TEXT("Power");
	StateData->Strength = Strength;
	States->S_ApplyState(Spec(A, 1, 2, 20));
	TestTrue(TEXT("Weaker is ignored"), States->S_ApplyState(Spec(Ally, 1, 9, 10)).IsEmpty() && Entries[0].RemainingDuration == 2);
	States->S_ApplyState(Spec(Ally, 1, 4, 20));
	TestTrue(TEXT("Equal only extends"), Entries[0].RemainingDuration == 4 && Entries[0].Instigator == A);
	States->S_ApplyState(Spec(Ally, 1, 1, 30));
	TestTrue(TEXT("Stronger replaces everything"), Entries[0].RemainingDuration == 1 && Entries[0].Instigator == Ally);
	States->S_ClearAllStates();

	// 건 사람마다, 매번 새로
	StateData->ReapplyRule = EStateReapplyRule::Latest;
	StateData->StackGrouping = EStateStackGrouping::PerInstigator;
	States->S_ApplyState(Spec(A, 1, 2, 20));
	States->S_ApplyState(Spec(Ally, 1, 2, 20));
	States->S_ApplyState(Spec(A, 1, 2, 20));
	TestEqual(TEXT("One group per instigator"), Entries.Num(), 2);
	States->S_ClearAllStates();
	StateData->StackGrouping = EStateStackGrouping::Separate;
	TestEqual(TEXT("Every stack is separate"), States->S_ApplyState(Spec(A, 3, 2, 20)).Num(), 3);
	TestEqual(TEXT("Oldest first"), States->S_RemoveStacks(Weakness(), 2).Num(), 2);
	TestEqual(TEXT("One left"), Stacks(B, Weakness()), 1);

	AddExpectedMessage(TEXT("지속 시간이 0이거나"), ELogVerbosity::Error);
	TestTrue(TEXT("Zero duration is rejected"), States->S_ApplyState(Spec(A, 1, 0, 20)).IsEmpty());
	return true;
}

STATUS_EFFECT_TEST(FStatusEffectModifierTest, "StatModifiers")
bool FStatusEffectModifierTest::RunTest(const FString& Parameters)
{
	using namespace StatusEffectTests;
	FFixture Test;
	if (Test.Setup(*this) == false)
	{
		return false;
	}
	AUnit* A = Test.SpawnUnit(EFaction::Player, FIntPoint(2, 2));
	AUnit* B = Test.SpawnUnit(EFaction::Enemy, FIntPoint(5, 2), 10);
	SetAttack(Test, A, 100);
	UStatusEffectDataAsset* StateData = MakeState(SPTags::StatusEffect::Buff::Strengthen, 5);
	StateData->Params.Add(TEXT("Percent")).Value = 100;
	FStateStatModifier& Modifier = StateData->StatModifiers.AddDefaulted_GetRef();
	Modifier.StatTag = Attack();
	Modifier.FlatValue = 10;
	Modifier.PercentValue.ParamName = TEXT("Percent");

	// 스킬의 파라미터가 상태의 수치를 바꾼다
	USkillDataAsset* Buff = Test.AddSkill(A, Skill2(), TEXT("Buff"));
	AddManual(Buff);
	SetHitArea(Buff, {}, ESkillTargetFlags::Self);
	Buff->Params.Add(TEXT("BuffPower")).Value = 200;
	UEffect_ApplyState* Apply = AddApply(Buff, Buff->EffectSet, StateData, 2, StatusEffectConst::Infinite);
	Apply->ParamOverrides.Add(TEXT("Percent")).ParamName = TEXT("BuffPower");
	AddAttack(Test, A, 100);
	Test.Start();

	UStatComponent* StatComponent = A->GetStatComponent();
	A->GetStateComponent()->S_ApplyState({ StateData, 1, 3, A });
	TestEqual(TEXT("(100 + 10) x 110%"), StatComponent->GetStat(Attack()), 121);
	TestTrue(TEXT("Buff used"), FFixture::Use(A, Skill2(), FIntPoint(2, 2)));
	TestEqual(TEXT("Three stacks at the overridden 20%"), StatComponent->GetStat(Attack()), 208);
	A->GetStateComponent()->S_RemoveStacks(SPTags::StatusEffect::Buff::Strengthen, 2);
	TestEqual(TEXT("One stack left"), StatComponent->GetStat(Attack()), 132);

	TestTrue(TEXT("Last enemy falls"), FFixture::Use(A, Skill1(), FIntPoint(5, 2)) && B->IsDead());
	TestEqual(TEXT("Combat end clears infinite states too"), Stacks(A, SPTags::StatusEffect::Buff::Strengthen), 0);
	TestEqual(TEXT("And their modifiers"), StatComponent->GetStat(Attack()), 100);
	return true;
}

STATUS_EFFECT_TEST(FStatusEffectThornsTest, "ThornsAndIncidentSource")
bool FStatusEffectThornsTest::RunTest(const FString& Parameters)
{
	using namespace StatusEffectTests;
	FFixture Test;
	if (Test.Setup(*this) == false)
	{
		return false;
	}
	AUnit* A = Test.SpawnUnit(EFaction::Player, FIntPoint(2, 2));
	AUnit* B = Test.SpawnUnit(EFaction::Enemy, FIntPoint(5, 2));
	AddAttack(Test, A, 10);
	// B는 스킬로 맞았을 때만 반격한다
	USkillActivation_Auto* Counter = AddCounter(Test, B, 5);
	Counter->Trigger.Condition = NewObject<UCombatCondition_IncidentSource>(Counter);
	// A는 무엇에 맞든 자기 회복
	USkillDataAsset* Recover = Test.AddSkill(A, Passive(), TEXT("Recover"));
	SetHitArea(Recover, {}, ESkillTargetFlags::Self);
	AddHeal(Recover, 1);
	AddAuto(Recover, ECombatIncidentType::Damage, ECombatIncidentRole::Victim, EAutoTriggerCenter::Self);
	Test.Start();

	UStatusEffectDataAsset* Thorns = MakeState(SPTags::StatusEffect::Buff::Shield);
	FStatusEffectTrigger& OnHit = AddTrigger(Thorns, ECombatIncidentType::Damage, ECombatIncidentRole::Victim, EAutoTriggerCenter::Instigator);
	AddStateDamage(Thorns, OnHit, Fixed(Thorns, 7));
	Thorns->Rename(TEXT("Thorns"));
	B->GetStateComponent()->S_ApplyState({ Thorns, 1, 5, B });
	Test.HoldEvents();
	const int32 EventsBefore = Test.HeldEvents().Num();
	TestTrue(TEXT("Attack"), FFixture::Use(A, Skill1(), FIntPoint(5, 2)));
	TArray<FString> Events = Test.HeldEvents();
	Events.RemoveAt(0, EventsBefore);
	TestEqual(TEXT("States before skills; one reaction per attacker"), FString::Join(Events, TEXT(" ")), FString(TEXT("Attack Thorns Counter Recover")));
	TestEqual(TEXT("Thorns, counter, one recovery"), FFixture::Health(A), 100 - 7 - 5 + 1);

	// 화상은 피해 사건이지만 출처가 상태라 반격은 막히고, 조건 없는 A의 회복은 나간다
	SetAttack(Test, A, 10);
	B->GetStateComponent()->S_ClearAllStates();
	B->GetStateComponent()->S_ApplyState({ MakeBurn(1), 1, 1, A });
	A->GetStateComponent()->S_ApplyState({ MakeBurn(1), 1, 1, A });
	const int32 Before = FFixture::Health(A);
	Test.Turns->EndCurrentUnitTurn();
	TestEqual(TEXT("Reacts to burn damage"), FFixture::Health(A), Before - 10 + 1);
	const int32 BeforeB = FFixture::Health(A);
	Test.Turns->EndCurrentUnitTurn();
	TestEqual(TEXT("B burned"), FFixture::Health(B), 80);
	TestEqual(TEXT("No counter against burn"), FFixture::Health(A), BeforeB);
	return true;
}

STATUS_EFFECT_TEST(FStatusEffectOwnStateTest, "OwnAppliedAndRemoved")
bool FStatusEffectOwnStateTest::RunTest(const FString& Parameters)
{
	using namespace StatusEffectTests;
	FFixture Test;
	if (Test.Setup(*this) == false)
	{
		return false;
	}
	AUnit* A = Test.SpawnUnit(EFaction::Player, FIntPoint(2, 2));
	AUnit* B = Test.SpawnUnit(EFaction::Enemy, FIntPoint(5, 2));
	SetAttack(Test, A, 10);

	// 걸릴 때 1, 풀릴 때 공격력 × 풀린 순간의 스택
	UStatusEffectDataAsset* Mark = MakeState(Weakness(), 5);
	AddStateDamage(Mark, AddTrigger(Mark, ECombatIncidentType::StateApplied, ECombatIncidentRole::Victim, EAutoTriggerCenter::Self), Fixed(Mark, 1));
	AddStateDamage(Mark, AddTrigger(Mark, ECombatIncidentType::StateRemoved, ECombatIncidentRole::Victim, EAutoTriggerCenter::Self), AttackPerStack(Mark));
	UStatusEffectDataAsset* Other = MakeState(Burn());

	USkillDataAsset* ApplyMark = Test.AddSkill(A, Skill1(), TEXT("ApplyMark"));
	AddManual(ApplyMark);
	AddApply(ApplyMark, ApplyMark->EffectSet, Mark, 3, 5);
	USkillDataAsset* ApplyOther = Test.AddSkill(A, Skill2(), TEXT("ApplyOther"));
	AddManual(ApplyOther);
	AddApply(ApplyOther, ApplyOther->EffectSet, Other, 1, 1);
	USkillDataAsset* Consume = Test.AddSkill(A, SPTags::Skill::Slot::Unit::Skill3, TEXT("Consume"));
	AddManual(Consume);
	UEffect_RemoveState* Remove = NewObject<UEffect_RemoveState>(Consume);
	Remove->StateTags.AddTag(Weakness());
	Remove->Stacks = 1;
	Consume->EffectSet.Effects.Add(Remove);
	Test.Start();

	FFixture::Use(A, Skill1(), FIntPoint(5, 2));
	TestEqual(TEXT("Applied"), FFixture::Health(B), 99);
	FFixture::Use(A, Skill2(), FIntPoint(5, 2));
	TestEqual(TEXT("Another state does not count"), FFixture::Health(B), 99);
	FFixture::Use(A, SPTags::Skill::Slot::Unit::Skill3, FIntPoint(5, 2));
	TestTrue(TEXT("Losing a stack is not a removal"), FFixture::Health(B) == 99 && Stacks(B, Weakness()) == 2);
	Remove->Stacks = 0;
	FFixture::Use(A, SPTags::Skill::Slot::Unit::Skill3, FIntPoint(5, 2));
	TestEqual(TEXT("Removal runs with the removed stacks"), FFixture::Health(B), 99 - 20);
	TestEqual(TEXT("Gone"), Stacks(B, Weakness()), 0);
	return true;
}

STATUS_EFFECT_TEST(FStatusEffectSpreadTest, "SpreadingExplosion")
bool FStatusEffectSpreadTest::RunTest(const FString& Parameters)
{
	using namespace StatusEffectTests;
	FFixture Test;
	if (Test.Setup(*this) == false)
	{
		return false;
	}
	AUnit* A = Test.SpawnUnit(EFaction::Player, FIntPoint(4, 5));
	AUnit* B = Test.SpawnUnit(EFaction::Enemy, FIntPoint(5, 5));
	AUnit* C = Test.SpawnUnit(EFaction::Enemy, FIntPoint(6, 5));

	// 2스택이 되면 자기를 지우고 옆 칸의 적(건 사람 기준)에게 피해와 2스택
	UStatusEffectDataAsset* Bomb = MakeState(Burn(), 5);
	FStatusEffectTrigger& Explode = AddTrigger(Bomb, ECombatIncidentType::StateApplied, ECombatIncidentRole::Victim, EAutoTriggerCenter::Self);
	UCombatCondition_StackCrossed* Crossed = NewObject<UCombatCondition_StackCrossed>(Bomb);
	Crossed->StateTag = Burn();
	Crossed->Threshold = 2;
	Explode.Trigger.Condition = Crossed;
	UCombatHitArea_Pattern* Neighbors = NewObject<UCombatHitArea_Pattern>(Bomb);
	Neighbors->Offsets = { FIntPoint(1, 0), FIntPoint(-1, 0) };
	Neighbors->TargetMask = static_cast<int32>(ESkillTargetFlags::Enemy);
	Explode.HitArea = Neighbors;
	AddRemoveSelf(Bomb, Explode, 0);
	AddStateDamage(Bomb, Explode, Fixed(Bomb, 10));
	AddApply(Bomb, Explode.EffectSet, Bomb, 2, 5);

	USkillDataAsset* Ignite = Test.AddSkill(A, Skill1(), TEXT("Ignite"));
	AddManual(Ignite);
	AddApply(Ignite, Ignite->EffectSet, Bomb, 2, 5);
	Test.Start();

	FFixture::Use(A, Skill1(), FIntPoint(5, 5));
	TestEqual(TEXT("The one who applied it is not hit"), FFixture::Health(A), 100);
	TestEqual(TEXT("C is hit once by B's explosion"), FFixture::Health(C), 90);
	TestEqual(TEXT("B is hit once by C's explosion, then it stops"), FFixture::Health(B), 90);
	TestTrue(TEXT("Only the last one stays"), Stacks(B, Burn()) == 2 && Stacks(C, Burn()) == 0);
	return true;
}

STATUS_EFFECT_TEST(FStatusEffectTurnEndTest, "TurnEnd")
bool FStatusEffectTurnEndTest::RunTest(const FString& Parameters)
{
	using namespace StatusEffectTests;
	FFixture Test;
	if (Test.Setup(*this) == false)
	{
		return false;
	}
	AUnit* A = Test.SpawnUnit(EFaction::Player, FIntPoint(2, 2));
	AUnit* B = Test.SpawnUnit(EFaction::Enemy, FIntPoint(5, 2));
	Test.Start();

	// 턴 끝마다 자기 1스택을 줄이고 1턴짜리 약화를 건다
	UStatusEffectDataAsset* Weak = MakeState(Weakness());
	UStatusEffectDataAsset* Decaying = MakeState(Burn(), 5);
	FStatusEffectTrigger& AtTurnEnd = AddTrigger(Decaying, ECombatIncidentType::TurnEnd, ECombatIncidentRole::Victim, EAutoTriggerCenter::Self);
	AddRemoveSelf(Decaying, AtTurnEnd, 1);
	AddApply(Decaying, AtTurnEnd.EffectSet, Weak, 1, 1);
	A->GetStateComponent()->S_ApplyState({ Decaying, 2, StatusEffectConst::Infinite, B });

	auto EndRound = [&Test]()
	{
		Test.Turns->EndCurrentUnitTurn();
		Test.Turns->EndCurrentUnitTurn();
	};
	EndRound();
	TestEqual(TEXT("One stack decayed"), Stacks(A, Burn()), 1);
	TestEqual(TEXT("Applied at the turn end, survives that turn end"), Stacks(A, Weakness()), 1);
	EndRound();
	TestTrue(TEXT("Refreshed at the turn end survives too"), Stacks(A, Burn()) == 0 && Stacks(A, Weakness()) == 1);
	EndRound();
	TestEqual(TEXT("Expires at the next turn end"), Stacks(A, Weakness()), 0);
	return true;
}

STATUS_EFFECT_TEST(FStatusEffectPresentationTest, "Presentation")
bool FStatusEffectPresentationTest::RunTest(const FString& Parameters)
{
	using namespace StatusEffectTests;
	FFixture Test;
	if (Test.Setup(*this) == false)
	{
		return false;
	}
	AUnit* A = Test.SpawnUnit(EFaction::Player, FIntPoint(2, 2));
	Test.SpawnUnit(EFaction::Enemy, FIntPoint(5, 2));
	Test.Start();

	// 두 번째 줄만 대본(오래 기다림)이 있다. 만료나 첫 줄이 그 대본을 틀면 연출이 끝나지 않는다
	UStatusEffectDataAsset* StateData = MakeState(Burn());
	AddTrigger(StateData, ECombatIncidentType::TurnStart, ECombatIncidentRole::Victim, EAutoTriggerCenter::Self);
	FStatusEffectTrigger& AtTurnEnd = AddTrigger(StateData, ECombatIncidentType::TurnEnd, ECombatIncidentRole::Victim, EAutoTriggerCenter::Self);
	UStep_Wait* Wait = NewObject<UStep_Wait>(StateData);
	Wait->Seconds = 1000.f;
	AtTurnEnd.EffectSet.PresentationSteps.Add(Wait);

	Test.Events->SetDebugSkipPresentation(false);
	FEffectEventPayload Payload;
	Payload.SourceAsset = StateData;
	Payload.Subject = A;
	Payload.BodyIndex = INDEX_NONE;
	Test.Events->S_PushEffectEvent(Payload);
	TestFalse(TEXT("Expiration has no steps"), Test.Events->IsPresenting());
	Payload.BodyIndex = 0;
	Test.Events->S_PushEffectEvent(Payload);
	TestFalse(TEXT("First trigger has no steps"), Test.Events->IsPresenting());
	Payload.BodyIndex = 1;
	Test.Events->S_PushEffectEvent(Payload);
	TestTrue(TEXT("Second trigger plays its own steps"), Test.Events->IsPresenting());
	return true;
}

STATUS_EFFECT_TEST(FStatusEffectValidationTest, "Validation")
bool FStatusEffectValidationTest::RunTest(const FString& Parameters)
{
	using namespace StatusEffectTests;
	auto CountErrors = [](const UPrimaryDataAsset* Asset)
	{
		FDataValidationContext Context;
		Asset->IsDataValid(Context);
		return static_cast<int32>(Context.GetNumErrors());
	};
	UStatusEffectDataAsset* Good = MakeBurn(5);
	Good->Params.Add(TEXT("Ratio")).Unit = ESkillParamUnit::Percent;
	AddRemoveSelf(Good, Good->Triggers[0], 1);
	TestEqual(TEXT("Good state"), CountErrors(Good), 0);

	Good->ReapplyRule = EStateReapplyRule::Strongest;
	UCombatValue_RawParam* Strength = NewObject<UCombatValue_RawParam>(Good);
	Strength->Number.ParamName = TEXT("Ratio");
	Good->Strength = Strength;
	TestEqual(TEXT("Strength may read a percent param"), CountErrors(Good), 0);

	UStatusEffectDataAsset* Bad = MakeState(FGameplayTag(), 0);
	Bad->ReapplyRule = EStateReapplyRule::Strongest;
	TestEqual(TEXT("Tag, max stack, strength"), CountErrors(Bad), 3);

	Bad = MakeState(Burn(), 5);
	Bad->StackGrouping = EStateStackGrouping::Separate;
	TestEqual(TEXT("Separate cannot stack"), CountErrors(Bad), 1);

	Bad = MakeState(Burn());
	AddTrigger(Bad, ECombatIncidentType::TurnEnd, ECombatIncidentRole::Victim, EAutoTriggerCenter::Instigator);
	AddTrigger(Bad, ECombatIncidentType::StateApplied, ECombatIncidentRole::Instigator, EAutoTriggerCenter::Self);
	AddRemoveSelf(Bad, Bad->Triggers[0], 1)->TargetType = ECombatEffectTarget::Targets;
	TestEqual(TEXT("Turn without instigator, own state as instigator, wrong target"), CountErrors(Bad), 3);

	// 스킬이 덮어쓰는 파라미터: 정상 / 없는 이름 / 단위가 다름 / 스킬에서 자기 상태를 가리킴
	FFixture Test;
	if (Test.Setup(*this) == false)
	{
		return false;
	}
	AUnit* A = Test.SpawnUnit(EFaction::Player, FIntPoint(2, 2));
	USkillDataAsset* Skill = AddAttack(Test, A, 1);
	Skill->Params.Add(TEXT("Flat")).Value = 1;
	Skill->Params.Add(TEXT("Percent")).Unit = ESkillParamUnit::Percent;
	UEffect_ApplyState* Apply = AddApply(Skill, Skill->EffectSet, Good, 1, 1);
	Apply->ParamOverrides.Add(TEXT("Ratio")).ParamName = TEXT("Percent");
	TestEqual(TEXT("Good override"), CountErrors(Skill), 0);
	Apply->ParamOverrides[TEXT("Ratio")].ParamName = TEXT("Flat");
	Apply->ParamOverrides.Add(TEXT("Unknown")) = 5;
	TestEqual(TEXT("Wrong unit and unknown name"), CountErrors(Skill), 2);
	Apply->ParamOverrides.Reset();
	Apply->TargetType = ECombatEffectTarget::StateBearer;
	TestEqual(TEXT("Skills have no bearer"), CountErrors(Skill), 1);

	// 상태 DA가 비었으면 덮어쓰는 파라미터를 또 지적하지 않는다
	Apply->TargetType = ECombatEffectTarget::Targets;
	Apply->ParamOverrides.Add(TEXT("Ratio")) = 5;
	Apply->StateData = nullptr;
	TestEqual(TEXT("Empty state data"), CountErrors(Skill), 1);
	return true;
}

#undef STATUS_EFFECT_TEST
#endif

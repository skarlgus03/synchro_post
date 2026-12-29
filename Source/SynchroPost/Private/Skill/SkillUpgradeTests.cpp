#include "Skill/SkillUpgradeMerge.h"
#include "Skill/AutoTriggerTestFixture.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Skill/CombatPresentation.h"
#include "Skill/FinalSkill.h"
#include "Skill/SkillUpgradeDataAsset.h"
#include "Skill/Step_Branch.h"

namespace SkillUpgradeTests
{
	using namespace AutoTriggerTests;
	using FUpgradeList = TArray<TObjectPtr<const USkillUpgradeDataAsset>>;

	inline USkillUpgradeDataAsset* MakeUpgrade(USkillDataAsset* Target)
	{
		USkillUpgradeDataAsset* Upgrade = NewObject<USkillUpgradeDataAsset>();
		Upgrade->TargetSkill = Target;
		return Upgrade;
	}

	// 피해 Amount를 주는 줄 하나를 넣거나 바꾼다
	inline UEffect_Damage* ChangeEffect(USkillUpgradeDataAsset* Upgrade, ESkillPartChangeType Type, FName TargetName, FName NewName, int32 Amount = 1)
	{
		FSkillEffectChange& Change = Upgrade->EffectChanges.AddDefaulted_GetRef();
		Change.Type = Type;
		Change.TargetName = TargetName;
		if (Type == ESkillPartChangeType::Remove)
		{
			return nullptr;
		}
		UEffect_Damage* Effect = NewObject<UEffect_Damage>(Upgrade);
		Effect->EffectName = NewName;
		FDamagePartSpec& Part = Effect->Parts.AddDefaulted_GetRef();
		Part.DamageType = SPTags::Action::Damage::True;
		Part.Amount = Fixed(Effect, Amount);
		Change.Effect = Effect;
		return Effect;
	}

	inline UStep_Wait* MakeWait(UObject* Outer, FName Name)
	{
		UStep_Wait* Wait = NewObject<UStep_Wait>(Outer);
		Wait->StepName = Name;
		return Wait;
	}

	inline FSkillStepChange& ChangeStep(USkillUpgradeDataAsset* Upgrade, ESkillPartChangeType Type, FName TargetName, UPresentationStep* Step = nullptr)
	{
		FSkillStepChange& Change = Upgrade->StepChanges.AddDefaulted_GetRef();
		Change.Type = Type;
		Change.TargetName = TargetName;
		Change.Step = Step;
		return Change;
	}

	inline void ChangeParam(USkillUpgradeDataAsset* Upgrade, FName Name, ESkillParamChangeType Type, int32 Value)
	{
		FSkillParamChange& Change = Upgrade->ParamChanges.AddDefaulted_GetRef();
		Change.ParamName = Name;
		Change.Type = Type;
		Change.Value = Value;
	}

	inline FString EffectNames(const FFinalSkill& Skill)
	{
		return FString::JoinBy(Skill.EffectSet.Effects, TEXT(" "), [](const TObjectPtr<UCombatEffect>& Effect) { return Effect->EffectName.ToString(); });
	}

	inline FString StepNames(const TArray<TObjectPtr<UPresentationStep>>& Steps)
	{
		return FString::JoinBy(Steps, TEXT(" "), [](const TObjectPtr<UPresentationStep>& Step) { return Step->StepName.ToString(); });
	}

	// 효과 First, Second를 가진 스킬
	inline USkillDataAsset* MakeSkill()
	{
		USkillDataAsset* Asset = NewObject<USkillDataAsset>();
		Asset->HitArea = NewObject<UCombatHitArea_Pattern>(Asset);
		AddManual(Asset);
		AddDamage(Asset, 10)->EffectName = TEXT("First");
		AddDamage(Asset, 20)->EffectName = TEXT("Second");
		return Asset;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkillUpgradeListTest, "SynchroPost.SkillUpgrade.Lists",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkillUpgradeListTest::RunTest(const FString& Parameters)
{
	using namespace SkillUpgradeTests;
	USkillDataAsset* Skill = MakeSkill();
	TestEqual(TEXT("No upgrades"), EffectNames(SkillUpgradeMerge::Merge(*Skill, {})), TEXT("First Second"));

	USkillUpgradeDataAsset* A = MakeUpgrade(Skill);
	ChangeEffect(A, ESkillPartChangeType::Add, TEXT("First"), TEXT("A_After"));
	ChangeEffect(A, ESkillPartChangeType::Add, TEXT("First"), TEXT("A_Before"));
	A->EffectChanges.Last().Position = ESkillPartPosition::Before;
	ChangeEffect(A, ESkillPartChangeType::Add, NAME_None, TEXT("A_End"));
	USkillUpgradeDataAsset* B = MakeUpgrade(Skill);
	ChangeEffect(B, ESkillPartChangeType::Remove, TEXT("First"), NAME_None);
	ChangeEffect(B, ESkillPartChangeType::Add, TEXT("First"), TEXT("B_After"));

	TestEqual(TEXT("Added around the target and at the end"), EffectNames(SkillUpgradeMerge::Merge(*Skill, { A })), TEXT("A_Before First A_After Second A_End"));
	TestEqual(TEXT("The anchor is gone but the added parts stay"), EffectNames(SkillUpgradeMerge::Merge(*Skill, { A, B })), TEXT("A_Before A_After B_After Second A_End"));
	TestEqual(TEXT("Removed first, same places"), EffectNames(SkillUpgradeMerge::Merge(*Skill, { B, A })), TEXT("A_Before B_After A_After Second A_End"));
	TestEqual(TEXT("Same upgrade twice"), EffectNames(SkillUpgradeMerge::Merge(*Skill, { A, A })), TEXT("A_Before First A_After Second A_End"));

	// 교체한 줄은 원래 이름을 지키고, 업그레이드 DA는 바뀌지 않는다
	USkillUpgradeDataAsset* C = MakeUpgrade(Skill);
	UEffect_Damage* Replacement = ChangeEffect(C, ESkillPartChangeType::Replace, TEXT("First"), TEXT("Other"), 99);
	const FFinalSkill Replaced = SkillUpgradeMerge::Merge(*Skill, { C });
	TestEqual(TEXT("Keeps the base name"), EffectNames(Replaced), TEXT("First Second"));
	TestFalse(TEXT("Uses the new part"), Replaced.EffectSet.Effects[0] == Skill->EffectSet.Effects[0]);
	const UEffect_Damage* RenamedPart = Cast<UEffect_Damage>(Replaced.EffectSet.Effects[0]);
	const UCombatValue_Fixed* RenamedAmount = RenamedPart != nullptr ? Cast<UCombatValue_Fixed>(RenamedPart->Parts[0].Amount) : nullptr;
	TestTrue(TEXT("The renamed part owns its value"), RenamedAmount != nullptr && RenamedAmount->Number.Value == 99 && RenamedAmount->IsIn(RenamedPart));
	TestEqual(TEXT("The upgrade asset is untouched"), Replacement->EffectName, FName(TEXT("Other")));
	TestEqual(TEXT("The base asset is untouched"), Skill->EffectSet.Effects.Num(), 2);

	// 충돌하면 뒤에 있는 것
	TestEqual(TEXT("Replace then remove"), EffectNames(SkillUpgradeMerge::Merge(*Skill, { C, B })), TEXT("B_After Second"));
	TestEqual(TEXT("Remove then replace"), EffectNames(SkillUpgradeMerge::Merge(*Skill, { B, C })), TEXT("First B_After Second"));

	// 없는 이름은 그 줄만 건너뛴다. 다른 업그레이드가 넣은 줄은 가리킬 수 없다
	AddExpectedError(TEXT("가리킨 이름이 없음"), EAutomationExpectedErrorFlags::Contains, 2);
	USkillUpgradeDataAsset* D = MakeUpgrade(Skill);
	ChangeEffect(D, ESkillPartChangeType::Remove, TEXT("A_End"), NAME_None);
	ChangeEffect(D, ESkillPartChangeType::Add, TEXT("Nothing"), TEXT("D_Lost"));
	ChangeEffect(D, ESkillPartChangeType::Add, NAME_None, TEXT("D_End"));
	TestEqual(TEXT("Missing targets"), EffectNames(SkillUpgradeMerge::Merge(*Skill, { A, D })), TEXT("A_Before First A_After Second A_End D_End"));

	// 발동 방식을 바꿔도 이름이 남아 쿨다운이 이어진다
	USkillUpgradeDataAsset* E = MakeUpgrade(Skill);
	FSkillActivationChange& Activation = E->ActivationChanges.AddDefaulted_GetRef();
	Activation.Type = ESkillPartChangeType::Replace;
	Activation.TargetName = TEXT("Manual");
	Activation.Activation = NewObject<USkillActivation_Manual>(E);
	Activation.Activation->Label = TEXT("Quick");
	Activation.Activation->Cooldown = 7;
	E->HitArea = NewObject<UCombatHitArea_Pattern>(E);
	E->SkillName = FText::FromString(TEXT("Upgraded"));
	const FFinalSkill Single = SkillUpgradeMerge::Merge(*Skill, { E });
	const USkillActivation_Manual* Manual = Single.GetManualActivation();
	TestTrue(TEXT("Activation keeps its label"), Manual != nullptr && Manual->Label == TEXT("Manual") && Manual->Cooldown.Value == 7);
	TestTrue(TEXT("Hit area"), Single.HitArea == E->HitArea);
	TestEqual(TEXT("Display name"), Single.SkillName.ToString(), TEXT("Upgraded"));

	USkillUpgradeDataAsset* OtherSkill = MakeUpgrade(MakeSkill());
	ChangeEffect(OtherSkill, ESkillPartChangeType::Remove, TEXT("First"), NAME_None);
	TestEqual(TEXT("Upgrades of other skills and empty slots are ignored"), EffectNames(SkillUpgradeMerge::Merge(*Skill, { OtherSkill, nullptr })), TEXT("First Second"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkillUpgradeParamTest, "SynchroPost.SkillUpgrade.Params",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkillUpgradeParamTest::RunTest(const FString& Parameters)
{
	using namespace SkillUpgradeTests;
	USkillDataAsset* Skill = MakeSkill();
	Skill->Params.Add(TEXT("Damage")).Value = 10;

	USkillUpgradeDataAsset* A = MakeUpgrade(Skill);
	ChangeParam(A, TEXT("Damage"), ESkillParamChangeType::Multiply, 250);
	ChangeParam(A, TEXT("Damage"), ESkillParamChangeType::Add, 5);
	A->NewParams.Add(TEXT("A_Turns")).Value = 3;
	const FName Damage = TEXT("Damage");
	auto Value = [Skill](FName Name, const FUpgradeList& Upgrades) { return SkillUpgradeMerge::Merge(*Skill, Upgrades).Params[Name].Value; };

	TestEqual(TEXT("Adds before multiplying: 15 x 1.25 = 18.75"), Value(Damage, { A }), 19);
	TestEqual(TEXT("Twice, rounded once: 20 x 1.5"), Value(Damage, { A, A }), 30);
	TestEqual(TEXT("New param"), Value(TEXT("A_Turns"), { A, A }), 3);

	USkillUpgradeDataAsset* B = MakeUpgrade(Skill);
	ChangeParam(B, TEXT("Damage"), ESkillParamChangeType::Set, 7);
	USkillUpgradeDataAsset* C = MakeUpgrade(Skill);
	ChangeParam(C, TEXT("Damage"), ESkillParamChangeType::Set, 8);
	TestEqual(TEXT("Set wins regardless of order"), Value(Damage, { B, A }), 7);
	TestEqual(TEXT("The later set wins"), Value(Damage, { B, C }), 8);
	TestEqual(TEXT("The base asset is untouched"), Skill->Params[Damage].Value, 10);

	AddExpectedError(TEXT("없는 수치를 바꿈"), EAutomationExpectedErrorFlags::Contains, 1);
	AddExpectedError(TEXT("새 수치의 이름이 기본 스킬에 있음"), EAutomationExpectedErrorFlags::Contains, 1);
	USkillUpgradeDataAsset* D = MakeUpgrade(Skill);
	ChangeParam(D, TEXT("Nothing"), ESkillParamChangeType::Add, 1);
	D->NewParams.Add(Damage).Value = 1000;
	TestEqual(TEXT("Bad names change nothing"), Value(Damage, { D }), 10);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkillUpgradeStepTest, "SynchroPost.SkillUpgrade.Steps",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkillUpgradeStepTest::RunTest(const FString& Parameters)
{
	using namespace SkillUpgradeTests;
	// Cast, 분기( Hit, 안쪽 분기( Deep ) )
	USkillDataAsset* Skill = MakeSkill();
	TArray<TObjectPtr<UPresentationStep>>& BaseSteps = Skill->EffectSet.PresentationSteps;
	BaseSteps.Add(MakeWait(Skill, TEXT("Cast")));
	UStep_Branch* Branch = NewObject<UStep_Branch>(Skill);
	BaseSteps.Add(Branch);
	Branch->Cases.AddDefaulted_GetRef().Steps.Add(MakeWait(Branch, TEXT("Hit")));
	UStep_Branch* Inner = NewObject<UStep_Branch>(Branch);
	Branch->ElseSteps.Add(Inner);
	Inner->ElseSteps.Add(MakeWait(Inner, TEXT("Deep")));

	USkillUpgradeDataAsset* A = MakeUpgrade(Skill);
	ChangeStep(A, ESkillPartChangeType::Add, TEXT("Cast"), MakeWait(A, TEXT("A_Cast")));
	const FFinalSkill Outside = SkillUpgradeMerge::Merge(*Skill, { A });
	TestEqual(TEXT("Outside the branch"), StepNames(Outside.EffectSet.PresentationSteps), TEXT("Cast A_Cast None"));
	TestTrue(TEXT("The untouched branch is shared"), Outside.EffectSet.PresentationSteps[2] == Branch);

	USkillUpgradeDataAsset* B = MakeUpgrade(Skill);
	ChangeStep(B, ESkillPartChangeType::Add, TEXT("Hit"), MakeWait(B, TEXT("B_Hit")));
	ChangeStep(B, ESkillPartChangeType::Replace, TEXT("Deep"), MakeWait(B, TEXT("Other")));
	const FFinalSkill Inside = SkillUpgradeMerge::Merge(*Skill, { B });
	const UStep_Branch* NewBranch = Cast<UStep_Branch>(Inside.EffectSet.PresentationSteps[1]);
	if (TestTrue(TEXT("The branch is copied"), NewBranch != nullptr && NewBranch != Branch) == false)
	{
		return false;
	}
	TestEqual(TEXT("Added in the case"), StepNames(NewBranch->Cases[0].Steps), TEXT("Hit B_Hit"));
	const UStep_Branch* NewInner = Cast<UStep_Branch>(NewBranch->ElseSteps[0]);
	TestEqual(TEXT("Replaced in the nested branch"), NewInner != nullptr ? StepNames(NewInner->ElseSteps) : FString(), TEXT("Deep"));
	TArray<const UPresentationStep*> Nested;
	NewBranch->CollectNestedSteps(Nested);
	for (const UPresentationStep* Step : Nested)
	{
		TestTrue(TEXT("Everything inside belongs to the copied branch"), Step->IsIn(NewBranch));
	}
	TestEqual(TEXT("The base branch is untouched"), Branch->Cases[0].Steps.Num(), 1);

	// 대본을 통째로 바꾸면 기본 Step을 가리킨 것은 조용히 빠진다
	USkillUpgradeDataAsset* Whole = MakeUpgrade(Skill);
	Whole->PresentationSteps.Add(MakeWait(Whole, TEXT("Whole")));
	TestEqual(TEXT("Whole script"), StepNames(SkillUpgradeMerge::Merge(*Skill, { B, Whole, A }).EffectSet.PresentationSteps), TEXT("Whole"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkillUpgradeConflictTest, "SynchroPost.SkillUpgrade.Conflict",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkillUpgradeConflictTest::RunTest(const FString& Parameters)
{
	using namespace SkillUpgradeTests;
	USkillDataAsset* Skill = MakeSkill();
	USkillUpgradeDataAsset* A = MakeUpgrade(Skill);
	USkillUpgradeDataAsset* B = MakeUpgrade(Skill);
	// 양쪽 순서로 물어도 같은 답이어야 한다
	auto TestConflict = [this, &A, &B, Skill](const TCHAR* What, ESkillUpgradeConflict Expected)
	{
		TestEqual(What, static_cast<int32>(SkillUpgradeMerge::FindConflict(*A, *B)), static_cast<int32>(Expected));
		TestEqual(What, static_cast<int32>(SkillUpgradeMerge::FindConflict(*B, *A)), static_cast<int32>(Expected));
		A = MakeUpgrade(Skill);
		B = MakeUpgrade(Skill);
	};

	ChangeEffect(A, ESkillPartChangeType::Replace, TEXT("First"), NAME_None);
	TestEqual(TEXT("Same upgrade"), static_cast<int32>(SkillUpgradeMerge::FindConflict(*A, *A)), static_cast<int32>(ESkillUpgradeConflict::None));
	ChangeEffect(B, ESkillPartChangeType::Add, TEXT("First"), TEXT("B_New"));
	TestConflict(TEXT("Adding next to a replaced part"), ESkillUpgradeConflict::None);

	ChangeEffect(A, ESkillPartChangeType::Replace, TEXT("First"), NAME_None);
	ChangeEffect(B, ESkillPartChangeType::Remove, TEXT("First"), NAME_None);
	TestConflict(TEXT("Same effect"), ESkillUpgradeConflict::Rules);

	ChangeEffect(A, ESkillPartChangeType::Replace, TEXT("First"), NAME_None);
	ChangeEffect(B, ESkillPartChangeType::Remove, TEXT("First"), NAME_None);
	B->TargetSkill = MakeSkill();
	TestConflict(TEXT("Different skills"), ESkillUpgradeConflict::None);

	ChangeEffect(A, ESkillPartChangeType::Add, NAME_None, TEXT("New"));
	ChangeEffect(B, ESkillPartChangeType::Add, NAME_None, TEXT("New"));
	TestConflict(TEXT("Same new name"), ESkillUpgradeConflict::Rules);

	ChangeEffect(A, ESkillPartChangeType::Add, NAME_None, NAME_None);
	ChangeEffect(B, ESkillPartChangeType::Add, NAME_None, NAME_None);
	TestConflict(TEXT("Unnamed parts"), ESkillUpgradeConflict::None);

	ChangeEffect(A, ESkillPartChangeType::Add, NAME_None, TEXT("A_New"))->RecordName = TEXT("Dealt");
	ChangeEffect(B, ESkillPartChangeType::Add, NAME_None, TEXT("B_New"))->RecordName = TEXT("Dealt");
	TestConflict(TEXT("Same new record name"), ESkillUpgradeConflict::Rules);

	ChangeParam(A, TEXT("Damage"), ESkillParamChangeType::Add, 1);
	ChangeParam(B, TEXT("Damage"), ESkillParamChangeType::Set, 1);
	TestConflict(TEXT("Only one set"), ESkillUpgradeConflict::None);

	ChangeParam(A, TEXT("Damage"), ESkillParamChangeType::Set, 1);
	ChangeParam(B, TEXT("Damage"), ESkillParamChangeType::Set, 2);
	TestConflict(TEXT("Two sets"), ESkillUpgradeConflict::Rules);

	A->HitArea = NewObject<UCombatHitArea_Pattern>(A);
	B->HitArea = NewObject<UCombatHitArea_Pattern>(B);
	TestConflict(TEXT("Two hit areas"), ESkillUpgradeConflict::Rules);

	ChangeStep(A, ESkillPartChangeType::Remove, TEXT("Hit"));
	ChangeStep(B, ESkillPartChangeType::Remove, TEXT("Hit"));
	TestConflict(TEXT("Same step"), ESkillUpgradeConflict::Presentation);

	A->PresentationSteps.Add(MakeWait(A, NAME_None));
	ChangeStep(B, ESkillPartChangeType::Remove, TEXT("Hit"));
	TestConflict(TEXT("A whole script hides step changes"), ESkillUpgradeConflict::Presentation);

	A->SkillName = FText::FromString(TEXT("A"));
	B->SkillName = FText::FromString(TEXT("B"));
	TestConflict(TEXT("Two names"), ESkillUpgradeConflict::Presentation);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkillUpgradeCombatTest, "SynchroPost.SkillUpgrade.Combat",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkillUpgradeCombatTest::RunTest(const FString& Parameters)
{
	using namespace SkillUpgradeTests;
	FFixture Test;
	if (Test.Setup(*this) == false)
	{
		return false;
	}
	AUnit* A = Test.SpawnUnit(EFaction::Player, FIntPoint(2, 2));
	AUnit* Ally = Test.SpawnUnit(EFaction::Player, FIntPoint(2, 3));
	AUnit* Enemy = Test.SpawnUnit(EFaction::Enemy, FIntPoint(3, 2));
	USkillDataAsset* Attack = AddAttack(Test, A, 10);
	Attack->Activations[0]->Cooldown = 3;
	Test.DataByUnit[Ally]->SkillDataAssetMap.Add(Skill1(), Attack);
	USkillComponent* Skills = A->GetSkillComponent();

	USkillUpgradeDataAsset* Stronger = MakeUpgrade(Attack);
	ChangeEffect(Stronger, ESkillPartChangeType::Add, NAME_None, TEXT("Stronger_Hit"), 5);
	USkillUpgradeDataAsset* Unrelated = MakeUpgrade(MakeSkill());

	// 유닛 데이터보다 목록이 먼저 와도 스킬을 만들 때 들어간다
	Skills->SetSkillUpgrades({ Unrelated, Stronger });
	Test.Start();
	const USkillInstance* Skill = Skills->FindSkillByTag(Skill1());
	TestEqual(TEXT("Only this skill's upgrades"), Skill->GetAppliedUpgrades().Num(), 1);
	TestTrue(TEXT("Use"), Test.Use(A, Skill1(), FIntPoint(3, 2)));
	TestEqual(TEXT("Both hits land"), Test.Health(Enemy), 85);
	TestEqual(TEXT("The ally sharing the asset is unchanged"), Ally->GetSkillComponent()->FindSkillByTag(Skill1())->GetFinalSkill().EffectSet.Effects.Num(), 1);

	int32 RefreshCount = 0;
	Skills->OnSkillEntriesChangedEvent.AddLambda([&RefreshCount]() { ++RefreshCount; });
	Skills->SetSkillUpgrades({});
	TestEqual(TEXT("Buttons refresh once"), RefreshCount, 1);
	Skills->SetSkillUpgrades({});
	TestEqual(TEXT("Same list does nothing"), RefreshCount, 1);
	TestEqual(TEXT("Same instance"), Skills->FindSkillByTag(Skill1()), const_cast<USkillInstance*>(Skill));
	TestEqual(TEXT("Cooldown survives"), Skills->GetRemainingCooldownTurns(Skill1()), 3);
	TestFalse(TEXT("Still on cooldown"), Skills->CanExecuteSkill(Skill1()));

	// 발동 방식이 사라졌다 돌아와도 쿨다운이 그대로다
	USkillUpgradeDataAsset* NoManual = MakeUpgrade(Attack);
	FSkillActivationChange& Removed = NoManual->ActivationChanges.AddDefaulted_GetRef();
	Removed.Type = ESkillPartChangeType::Remove;
	Removed.TargetName = TEXT("Manual");
	Skills->SetSkillUpgrades({ NoManual });
	TestNull(TEXT("No manual activation"), Skill->GetManualActivation());
	Skills->SetSkillUpgrades({});
	TestEqual(TEXT("Cooldown is back"), Skills->GetRemainingCooldownTurns(Skill1()), 3);

	// 행동 도중에는 합치지 않는다
	{
		const FCombatActionScope Outer(Test.Events);
		{
			const FCombatActionScope Inner(Test.Events);
			Skills->SetSkillUpgrades({ Stronger });
		}
		TestEqual(TEXT("Unchanged during the action"), Skill->GetFinalSkill().EffectSet.Effects.Num(), 1);
	}
	TestEqual(TEXT("Merged after the action"), Skill->GetFinalSkill().EffectSet.Effects.Num(), 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkillUpgradePresentationTest, "SynchroPost.SkillUpgrade.Presentation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkillUpgradePresentationTest::RunTest(const FString& Parameters)
{
	using namespace SkillUpgradeTests;
	FFixture Test;
	if (Test.Setup(*this) == false)
	{
		return false;
	}
	AUnit* A = Test.SpawnUnit(EFaction::Player, FIntPoint(2, 2));
	Test.SpawnUnit(EFaction::Enemy, FIntPoint(3, 2));
	USkillDataAsset* Attack = AddAttack(Test, A, 10);
	USkillUpgradeDataAsset* Upgrade = MakeUpgrade(Attack);
	UStep_Wait* Wait = MakeWait(Upgrade, TEXT("Upgrade_Wait"));
	Wait->Seconds = 1000.f;
	ChangeStep(Upgrade, ESkillPartChangeType::Add, NAME_None, Wait);
	A->GetSkillComponent()->SetSkillUpgrades({ Upgrade });
	Test.Start();
	Test.HoldEvents();
	Test.Use(A, Skill1(), FIntPoint(3, 2));

	// 쓴 뒤에 목록이 바뀌어도 쓴 순간의 대본으로 재생한다
	A->GetSkillComponent()->SetSkillUpgrades({});
	Test.Events->NotifyPresentationFinished(Test.Events->GetPresentingSerial());
	const FObjectProperty* Property = FindFProperty<FObjectProperty>(UCombatEventComponent::StaticClass(), TEXT("ActivePresentation"));
	const UCombatPresentation* Playing = Cast<UCombatPresentation>(Property->GetObjectPropertyValue_InContainer(Test.Events));
	TestEqual(TEXT("Plays the script of that moment"), Playing != nullptr ? StepNames(Playing->Steps) : FString(), TEXT("Upgrade_Wait"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkillUpgradeSlotTest, "SynchroPost.SkillUpgrade.Slot",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkillUpgradeSlotTest::RunTest(const FString& Parameters)
{
	using namespace SkillUpgradeTests;
	FFixture Test;
	if (Test.Setup(*this) == false)
	{
		return false;
	}
	AUnit* A = Test.SpawnUnit(EFaction::Player, FIntPoint(2, 2));
	AUnit* SameCharacter = Test.SpawnUnit(EFaction::Player, FIntPoint(2, 3));
	AUnit* OtherCharacter = Test.SpawnUnit(EFaction::Player, FIntPoint(2, 4));
	USkillDataAsset* Attack = AddAttack(Test, A, 10);
	A->InitializeUnit(Test.DataByUnit[A]);
	SameCharacter->InitializeUnit(Test.DataByUnit[A]);
	OtherCharacter->InitializeUnit(Test.DataByUnit[OtherCharacter]);
	auto AppliedCount = [](const AUnit* Unit) { return Unit->GetSkillComponent()->FindSkillByTag(Skill1())->GetAppliedUpgrades().Num(); };

	UUnitSlotComponent* Slots = Test.State->GetUnitSlotComponent();
	Slots->EnsureSlotsInitialized();
	UUnitSlot* Slot = Slots->GetUnitSlotByIndex(0);
	USkillUpgradeDataAsset* First = MakeUpgrade(Attack);
	ChangeEffect(First, ESkillPartChangeType::Remove, TEXT("Hit"), NAME_None);
	Attack->EffectSet.Effects[0]->EffectName = TEXT("Hit");

	AddExpectedError(TEXT("추가 거부"), EAutomationExpectedErrorFlags::Contains, 1);
	TestFalse(TEXT("No target skill"), Slot->S_AddSkillUpgrade(NewObject<USkillUpgradeDataAsset>()));
	TestTrue(TEXT("Added to an empty slot"), Slot->S_AddSkillUpgrade(First));
	Slot->SetUnit(A);
	TestEqual(TEXT("The unit receives the list"), AppliedCount(A), 1);

	AddExpectedError(TEXT("규칙이 충돌하는"), EAutomationExpectedErrorFlags::Contains, 1);
	USkillUpgradeDataAsset* Second = MakeUpgrade(Attack);
	ChangeEffect(Second, ESkillPartChangeType::Replace, TEXT("Hit"), NAME_None, 3);
	TestTrue(TEXT("A conflict is only a warning"), Slot->S_AddSkillUpgrade(Second));
	TestEqual(TEXT("The later one is used"), A->GetSkillComponent()->FindSkillByTag(Skill1())->GetFinalSkill().EffectSet.Effects.Num(), 1);

	Slot->SetUnit(SameCharacter);
	TestEqual(TEXT("The unit that left loses them"), AppliedCount(A), 0);
	TestEqual(TEXT("The same character keeps them"), AppliedCount(SameCharacter), 2);
	Slot->SetUnit(OtherCharacter);
	TestEqual(TEXT("Another character starts over"), Slot->CollectSkillUpgrades().Num(), 0);

	Slot->SetUnit(A);
	Slot->S_AddSkillUpgrade(Second);
	Slot->S_ClearSkillUpgrades();
	TestEqual(TEXT("Cleared"), AppliedCount(A), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkillUpgradeStackAreaTest, "SynchroPost.SkillUpgrade.StackArea",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkillUpgradeStackAreaTest::RunTest(const FString& Parameters)
{
	using namespace SkillUpgradeTests;
	FFixture Test;
	if (Test.Setup(*this) == false)
	{
		return false;
	}
	AUnit* A = Test.SpawnUnit(EFaction::Player, FIntPoint(2, 2));
	AUnit* Near = Test.SpawnUnit(EFaction::Enemy, FIntPoint(3, 2));
	AUnit* Far = Test.SpawnUnit(EFaction::Enemy, FIntPoint(4, 2));
	USkillDataAsset* Attack = AddAttack(Test, A, 10);
	UStatusEffectDataAsset* Combo = MakeState(SPTags::StatusEffect::DoT::Burn, 5);

	USkillUpgradeDataAsset* Upgrade = MakeUpgrade(Attack);
	UCombatHitArea_ByCasterStack* ByStack = NewObject<UCombatHitArea_ByCasterStack>(Upgrade);
	ByStack->StateTag = Combo->StatusEffectTag;
	ByStack->RequiredStacks = 2;
	UCombatHitArea_Pattern* Wide = NewObject<UCombatHitArea_Pattern>(ByStack);
	Wide->Offsets = { FIntPoint(0, 0), FIntPoint(1, 0) };
	ByStack->AreaWhenReached = Wide;
	ByStack->AreaOtherwise = NewObject<UCombatHitArea_Pattern>(ByStack);
	Upgrade->HitArea = ByStack;
	A->GetSkillComponent()->SetSkillUpgrades({ Upgrade });
	Test.Start();

	auto AddStack = [A, Combo]()
	{
		FStateApplySpec Spec;
		Spec.StateData = Combo;
		Spec.Duration = StatusEffectConst::Infinite;
		A->GetStateComponent()->S_ApplyState(Spec);
	};
	AddStack();
	TestEqual(TEXT("Preview with one stack"), A->GetSkillComponent()->GetAffectedTiles(Skill1(), FIntPoint(3, 2)).Num(), 1);
	Test.Use(A, Skill1(), FIntPoint(3, 2));
	TestEqual(TEXT("Only the near enemy"), Test.Health(Near) * 1000 + Test.Health(Far), 90100);
	AddStack();
	TestEqual(TEXT("Preview with two stacks"), A->GetSkillComponent()->GetAffectedTiles(Skill1(), FIntPoint(3, 2)).Num(), 2);
	Test.Use(A, Skill1(), FIntPoint(3, 2));
	TestEqual(TEXT("Both enemies"), Test.Health(Near) * 1000 + Test.Health(Far), 80090);

	TestFalse(TEXT("No rotation inside"), ByStack->NeedsDirection());
	Wide->bRotateToCasterDirection = true;
	TestTrue(TEXT("Rotation inside"), ByStack->NeedsDirection());
	return true;
}

#if WITH_EDITOR
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkillUpgradeValidationTest, "SynchroPost.SkillUpgrade.Validation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkillUpgradeValidationTest::RunTest(const FString& Parameters)
{
	using namespace SkillUpgradeTests;
	USkillDataAsset* Skill = MakeSkill();
	Skill->Params.Add(TEXT("Damage")).Value = 10;
	Skill->EffectSet.PresentationSteps.Add(MakeWait(Skill, TEXT("Cast")));
	FCombatCastCondition& BaseCondition = Skill->EffectSet.CastConditions.AddDefaulted_GetRef();
	BaseCondition.Name = TEXT("Marked");
	BaseCondition.Condition = NewObject<UCombatCondition_Tag>(Skill);
	UCombatCondition_CastConditionMet* WasMarked = NewObject<UCombatCondition_CastConditionMet>(Skill->EffectSet.Effects[1]);
	WasMarked->CastConditionName = TEXT("Marked");
	Skill->EffectSet.Effects[1]->Condition = WasMarked;

	USkillUpgradeDataAsset* Upgrade = MakeUpgrade(Skill);
	// 센 뒤에는 새 업그레이드로 시작한다
	auto TestErrors = [this, &Upgrade, Skill](const TCHAR* What, int32 Expected)
	{
		FDataValidationContext Context;
		Upgrade->IsDataValid(Context);
		TestEqual(What, static_cast<int32>(Context.GetNumErrors()), Expected);
		Upgrade = MakeUpgrade(Skill);
	};
	{
		FDataValidationContext BaseContext;
		Skill->IsDataValid(BaseContext);
		TestEqual(TEXT("Good base skill"), static_cast<int32>(BaseContext.GetNumErrors()), 0);
	}

	Upgrade->TargetSkill = nullptr;
	TestErrors(TEXT("No target skill"), 1);

	ChangeEffect(Upgrade, ESkillPartChangeType::Replace, TEXT("First"), NAME_None);
	ChangeEffect(Upgrade, ESkillPartChangeType::Add, TEXT("First"), TEXT("Up_Hit"));
	ChangeStep(Upgrade, ESkillPartChangeType::Replace, TEXT("Cast"), MakeWait(Upgrade, NAME_None));
	ChangeParam(Upgrade, TEXT("Damage"), ESkillParamChangeType::Add, 1);
	TestErrors(TEXT("Good upgrade"), 0);

	ChangeEffect(Upgrade, ESkillPartChangeType::Remove, TEXT("Nothing"), NAME_None);
	ChangeEffect(Upgrade, ESkillPartChangeType::Remove, NAME_None, NAME_None);
	Upgrade->EffectChanges.AddDefaulted();
	ChangeStep(Upgrade, ESkillPartChangeType::Remove, TEXT("First"));
	ChangeParam(Upgrade, TEXT("Nothing"), ESkillParamChangeType::Add, 1);
	Upgrade->NewParams.Add(TEXT("Damage"));
	TestErrors(TEXT("Unknown name, no name, empty part, name of another list, unknown param, taken param"), 6);

	ChangeEffect(Upgrade, ESkillPartChangeType::Remove, TEXT("First"), NAME_None);
	ChangeEffect(Upgrade, ESkillPartChangeType::Remove, TEXT("First"), NAME_None);
	TestErrors(TEXT("Changed twice"), 1);

	ChangeEffect(Upgrade, ESkillPartChangeType::Add, NAME_None, TEXT("First"));
	TestErrors(TEXT("New name collides with the base"), 1);

	ChangeStep(Upgrade, ESkillPartChangeType::Add, NAME_None, MakeWait(Upgrade, TEXT("Cast")));
	TestErrors(TEXT("New step name collides with the base"), 1);

	FSkillActivationChange& SecondManual = Upgrade->ActivationChanges.AddDefaulted_GetRef();
	USkillActivation_Manual* Manual = NewObject<USkillActivation_Manual>(Upgrade);
	Manual->Label = TEXT("Second");
	Manual->AimRule = NewObject<USkillAimRule_SelectTiles>(Manual);
	SecondManual.Activation = Manual;
	TestErrors(TEXT("Two manual activations"), 1);

	Upgrade->HitArea = NewObject<UCombatHitArea_ByCasterStack>(Upgrade);
	TestErrors(TEXT("Empty stack area"), 1);

	FSkillCastConditionChange& Removed = Upgrade->CastConditionChanges.AddDefaulted_GetRef();
	Removed.Type = ESkillPartChangeType::Remove;
	Removed.TargetName = TEXT("Marked");
	TestErrors(TEXT("The base still reads the removed condition"), 1);

	Upgrade->NewParams.Add(TEXT("Up_Chance"));
	ChangeEffect(Upgrade, ESkillPartChangeType::Add, NAME_None, TEXT("Up_Hit"))->Chance.ParamName = TEXT("Up_Chance");
	TestErrors(TEXT("Flat param in a percent field, reported once"), 1);

	ChangeStep(Upgrade, ESkillPartChangeType::Add, NAME_None, MakeWait(Skill, TEXT("Up_Wait")));
	TestErrors(TEXT("Part of another asset"), 1);

	Upgrade->PresentationSteps.Add(MakeWait(Upgrade, NAME_None));
	ChangeStep(Upgrade, ESkillPartChangeType::Remove, TEXT("Cast"));
	TestErrors(TEXT("Whole script and step changes"), 1);
	return true;
}
#endif
#endif

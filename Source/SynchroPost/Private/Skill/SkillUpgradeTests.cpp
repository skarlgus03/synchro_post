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
#endif

#include "Skill/CombatPresentation.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Skill/ProjectileActor.h"
#include "Skill/Step_LaunchProjectiles.h"
#include "Skill/Step_PresentResult.h"
#include "Tests/AutomationCommon.h"
#include "Types/SPGameplayTags.h"
#include "Unit/SkillComponent.h"
#include "Unit/Unit.h"
#include "EngineUtils.h"

namespace CombatPresentationTests
{
	// 큐 태그의 종류는 상관없다. 서로 다르기만 하면 된다
	FGameplayTag CueA() { return SPTags::Action::Heal.GetTag(); }
	FGameplayTag CueB() { return SPTags::Action::Damage::True.GetTag(); }

	struct FFixture
	{
		FTestWorldWrapper WorldWrapper;
		AUnit* Caster = nullptr;
		AUnit* Enemy = nullptr;
		UCombatPresentation* Presentation = nullptr;
		FEffectEventPayload Payload;
		bool bFinished = false;

		bool Setup(FAutomationTestBase& Test)
		{
			if (WorldWrapper.CreateTestWorld(EWorldType::Game) == false)
			{
				WorldWrapper.ForwardErrorMessages(&Test);
				return false;
			}
			WorldWrapper.GetTestWorld()->InitializeActorsForPlay(FURL());
			Caster = WorldWrapper.GetTestWorld()->SpawnActor<AUnit>();
			Enemy = WorldWrapper.GetTestWorld()->SpawnActor<AUnit>();
			if (Test.TestNotNull(TEXT("Caster"), Caster) == false || Test.TestNotNull(TEXT("Enemy"), Enemy) == false)
			{
				return false;
			}
			Enemy->SetActorLocation(FVector(1000.f, 0.f, 0.f));
			Payload.Subject = Caster;
			FAffectedTarget& Target = Payload.Targets.AddDefaulted_GetRef();
			Target.Actor = Enemy;
			Presentation = NewObject<UCombatPresentation>(Caster);
			return true;
		}

		void AddHealth(AUnit* Target, FName EffectName, int32 Before, int32 After, int32 Amount)
		{
			FHealthRecord Health;
			Health.HealthBefore = Before;
			Health.HealthAfter = After;
			Health.ActionData.Amount = Amount;
			if (After > Before)
			{
				Health.ActionData.ActionTypeTags.AddTag(SPTags::Action::Heal);
			}
			FEffectRecord& Record = Payload.Records.AddDefaulted_GetRef();
			Record.Target = Target;
			Record.EffectName = EffectName;
			Record.Data = FInstancedStruct::Make(Health);
		}

		UStep_PresentResult* AddResultStep(TArray<FName> EffectNames, const FGameplayTag& Cue, int32 CueCount = 1)
		{
			UStep_PresentResult* Step = NewObject<UStep_PresentResult>(Presentation);
			Step->EffectNames = EffectNames;
			FResultTrack& Track = Step->Tracks.AddDefaulted_GetRef();
			Track.CueTag = Cue;
			Track.CueCount = CueCount;
			Presentation->Steps.Add(Step);
			return Step;
		}

		void Play()
		{
			Presentation->OnFinishedEvent.BindLambda([this]() { bFinished = true; });
			Presentation->Play(Payload);
		}

		void Cue(const FGameplayTag& Tag) { Caster->GetSkillComponent()->BroadcastSkillCue(Tag); }
		int32 Shown(const AUnit* Unit) { return Presentation->GetResults().GetPresentedHealth(Unit); }
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPresentationClaimTest, "SynchroPost.CombatPresentation.Claim",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPresentationClaimTest::RunTest(const FString& Parameters)
{
	using namespace CombatPresentationTests;
	FFixture Test;
	if (Test.Setup(*this) == false)
	{
		return false;
	}
	Test.AddHealth(Test.Enemy, TEXT("Slash"), 100, 70, 30);
	Test.AddHealth(Test.Enemy, TEXT("Burst"), 70, 0, 100);
	Test.AddHealth(Test.Caster, NAME_None, 10, 40, 30);

	// 나머지를 맡는 Step이 앞에 있어도 이름을 적은 Step의 결과를 뺏지 않는다
	Test.AddResultStep({}, CueA());
	Test.AddResultStep({ TEXT("Slash") }, CueB(), 3);
	Test.Play();
	TestEqual(TEXT("Nothing before the cue"), Test.Shown(Test.Enemy), 100);

	Test.Cue(CueA());
	TestEqual(TEXT("Rest: overkill does not leak into the bar"), Test.Shown(Test.Enemy), 30);
	TestEqual(TEXT("Rest: caster heal"), Test.Shown(Test.Caster), 40);

	Test.Cue(CueB());
	TestEqual(TEXT("One third"), Test.Shown(Test.Enemy), 20);
	Test.Cue(CueB());
	TestFalse(TEXT("Waits for the last cue"), Test.bFinished);
	Test.Cue(CueB());
	TestEqual(TEXT("Ends at the server value"), Test.Shown(Test.Enemy), 0);
	TestTrue(TEXT("Finished"), Test.bFinished);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPresentationLeftoverTest, "SynchroPost.CombatPresentation.Leftover",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPresentationLeftoverTest::RunTest(const FString& Parameters)
{
	using namespace CombatPresentationTests;
	{
		FFixture Test;
		if (Test.Setup(*this) == false)
		{
			return false;
		}
		Test.AddHealth(Test.Enemy, TEXT("Slash"), 100, 70, 30);
		Test.Play();
		TestTrue(TEXT("Empty script finishes at once"), Test.bFinished);
		TestEqual(TEXT("Empty script shows results"), Test.Shown(Test.Enemy), 70);
	}
	{
		FFixture Test;
		if (Test.Setup(*this) == false)
		{
			return false;
		}
		Test.AddHealth(Test.Enemy, TEXT("Slash"), 100, 70, 30);
		Test.AddHealth(Test.Enemy, TEXT("Extra"), 70, 60, 10);
		Test.AddResultStep({ TEXT("Slash") }, CueA());
		AddExpectedMessage(TEXT("Effect=Extra"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
		Test.Play();
		Test.Cue(CueA());
		TestTrue(TEXT("Finished"), Test.bFinished);
		TestEqual(TEXT("Unclaimed result shown at the end"), Test.Shown(Test.Enemy), 60);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPresentationAbortTest, "SynchroPost.CombatPresentation.Abort",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPresentationAbortTest::RunTest(const FString& Parameters)
{
	using namespace CombatPresentationTests;
	FFixture Test;
	if (Test.Setup(*this) == false)
	{
		return false;
	}
	Test.AddHealth(Test.Enemy, TEXT("Slash"), 100, 70, 30);
	Test.AddHealth(Test.Enemy, TEXT("Burst"), 70, 50, 20);

	// 기다리지 않는 투사체가 날아가는 동안 다음 Step에서 끊는다
	UStep_LaunchProjectiles* Launch = NewObject<UStep_LaunchProjectiles>(Test.Presentation);
	Launch->ProjectileClass = AProjectileActor::StaticClass();
	Launch->EffectNames.Add(TEXT("Slash"));
	Launch->bWaitForAllArrivals = false;
	Test.Presentation->Steps.Add(Launch);
	Test.AddResultStep({}, CueA());
	Test.Play();

	auto CountProjectiles = [&Test]()
	{
		int32 Count = 0;
		for (TActorIterator<AProjectileActor> It(Test.WorldWrapper.GetTestWorld()); It; ++It)
		{
			++Count;
		}
		return Count;
	};
	TestEqual(TEXT("Projectile in flight"), CountProjectiles(), 1);
	TestEqual(TEXT("Not shown before arrival"), Test.Shown(Test.Enemy), 100);

	Test.Cue(CueA());
	TestEqual(TEXT("Second result only"), Test.Shown(Test.Enemy), 80);
	TestFalse(TEXT("Script waits for the projectile"), Test.bFinished);

	Test.Presentation->Abort();
	TestEqual(TEXT("Projectile removed"), CountProjectiles(), 0);
	TestEqual(TEXT("Final health"), Test.Shown(Test.Enemy), 50);
	TestFalse(TEXT("Abort does not report completion"), Test.bFinished);
	Test.Cue(CueA());
	TestEqual(TEXT("Late cue ignored"), Test.Shown(Test.Enemy), 50);
	return true;
}
#endif

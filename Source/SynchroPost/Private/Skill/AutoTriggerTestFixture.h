#pragma once

// 자동화 테스트 전용. 진행 중인 전투를 만들고 스킬·상태를 코드로 조립한다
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
	inline const FGameplayTag Passive() { return SPTags::Skill::Slot::Unit::Passive; }
	inline const FGameplayTag Skill1() { return SPTags::Skill::Slot::Unit::Skill1; }
	inline const FGameplayTag Skill2() { return SPTags::Skill::Slot::Unit::Skill2; }
	inline const FGameplayTag AP() { return SPTags::Skill::Resource::AP; }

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

	inline USkillActivation_Manual* AddManual(USkillDataAsset* Asset)
	{
		USkillActivation_Manual* Manual = NewObject<USkillActivation_Manual>(Asset);
		USkillAimRule_SelectTiles* AimRule = NewObject<USkillAimRule_SelectTiles>(Manual);
		AimRule->CastRange = 20;
		AimRule->SelectionMask = static_cast<int32>(ESkillTargetFlags::Enemy | ESkillTargetFlags::Self);
		Manual->AimRule = AimRule;
		Asset->Activations.Add(Manual);
		return Manual;
	}

	inline USkillActivation_Auto* AddAuto(USkillDataAsset* Asset, ECombatIncidentType Type, ECombatIncidentRole MyRole, EAutoTriggerCenter Center)
	{
		USkillActivation_Auto* Auto = NewObject<USkillActivation_Auto>(Asset);
		Auto->Trigger.IncidentType = Type;
		Auto->Trigger.MyRole = MyRole;
		Auto->Trigger.Center = Center;
		Asset->Activations.Add(Auto);
		return Auto;
	}

	inline UCombatValue_Fixed* Fixed(UObject* Outer, int32 Number)
	{
		UCombatValue_Fixed* Value = NewObject<UCombatValue_Fixed>(Outer);
		Value->Number = Number;
		return Value;
	}

	inline UEffect_Damage* AddDamage(USkillDataAsset* Asset, int32 Amount)
	{
		UEffect_Damage* Effect = NewObject<UEffect_Damage>(Asset);
		FDamagePartSpec& Part = Effect->Parts.AddDefaulted_GetRef();
		Part.DamageType = SPTags::Action::Damage::True;
		Part.Amount = Fixed(Effect, Amount);
		Asset->EffectSet.Effects.Add(Effect);
		return Effect;
	}

	inline UEffect_Heal* AddHeal(USkillDataAsset* Asset, int32 Amount)
	{
		UEffect_Heal* Effect = NewObject<UEffect_Heal>(Asset);
		Effect->Amount = Fixed(Effect, Amount);
		Asset->EffectSet.Effects.Add(Effect);
		return Effect;
	}

	inline UCombatCondition_Compare* AtLeast(UObject* Outer, UCombatValue* Value, int32 Minimum)
	{
		UCombatCondition_Compare* Compare = NewObject<UCombatCondition_Compare>(Outer);
		Compare->A = Value;
		Compare->B = Fixed(Compare, Minimum);
		return Compare;
	}

	inline void SetHitArea(USkillDataAsset* Asset, const TArray<FIntPoint>& Offsets, ESkillTargetFlags Mask)
	{
		UCombatHitArea_Pattern* Pattern = CastChecked<UCombatHitArea_Pattern>(Asset->HitArea);
		Pattern->Offsets = Offsets;
		Pattern->TargetMask = static_cast<int32>(Mask);
	}

	// 맞으면 때린 쪽에게 피해
	inline USkillActivation_Auto* AddCounter(FFixture& Test, AUnit* Unit, int32 Amount)
	{
		USkillDataAsset* Asset = Test.AddSkill(Unit, Passive(), TEXT("Counter"));
		AddDamage(Asset, Amount);
		return AddAuto(Asset, ECombatIncidentType::Damage, ECombatIncidentRole::Victim, EAutoTriggerCenter::Instigator);
	}

	inline USkillDataAsset* AddAttack(FFixture& Test, AUnit* Unit, int32 Amount)
	{
		USkillDataAsset* Asset = Test.AddSkill(Unit, Skill1(), TEXT("Attack"));
		AddManual(Asset);
		AddDamage(Asset, Amount);
		return Asset;
	}

	inline UStatusEffectDataAsset* MakeState(const FGameplayTag& Tag, int32 MaxStacks = 1)
	{
		UStatusEffectDataAsset* StateData = NewObject<UStatusEffectDataAsset>();
		StateData->StatusEffectTag = Tag;
		StateData->MaxStackCount = MaxStacks;
		return StateData;
	}
}
#endif

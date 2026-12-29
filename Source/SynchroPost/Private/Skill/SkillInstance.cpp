#include "Skill/SkillInstance.h"
#include "Framework/CombatEventComponent.h"
#include "Framework/GridManager.h"
#include "Skill/CombatCondition.h"
#include "Skill/CombatIncident.h"
#include "Skill/EffectExecution.h"
#include "Skill/CombatHitArea.h"
#include "Skill/CombatTargetingContext.h"
#include "Skill/SkillActivation.h"
#include "Skill/SkillAimRule.h"
#include "Skill/SkillDataAsset.h"
#include "Skill/SkillUpgradeDataAsset.h"
#include "Skill/SkillUpgradeMerge.h"
#include "Unit/SkillComponent.h"
#include "Unit/StateComponent.h"
#include "Unit/Unit.h"
#include "SynchroPost.h"

void USkillInstance::InitializeSkill(USkillDataAsset* InSkillDataAsset, USkillComponent* InOwnerComp)
{
	SkillDataAsset = InSkillDataAsset;
	OwnerComp = InOwnerComp;
	RemainingTurnsByLabel.Reset();

	ApplyUpgrades({});
}

void USkillInstance::ApplyUpgrades(const TArray<TObjectPtr<const USkillUpgradeDataAsset>>& Upgrades)
{
	AppliedUpgrades = Upgrades.FilterByPredicate([this](const USkillUpgradeDataAsset* Upgrade)
	{
		return Upgrade != nullptr && SkillDataAsset != nullptr && Upgrade->TargetSkill == SkillDataAsset;
	});
	FinalSkill = SkillDataAsset != nullptr ? SkillUpgradeMerge::Merge(*SkillDataAsset, AppliedUpgrades) : FFinalSkill();

	FinalParams.Reset();
	for (const TPair<FName, FSkillParam>& Pair : FinalSkill.Params)
	{
		FinalParams.Add(Pair.Key, Pair.Value.Value);
	}
}

AUnit* USkillInstance::GetOwnerUnit() const
{
	return OwnerComp ? Cast<AUnit>(OwnerComp->GetOwner()) : nullptr;
}

bool USkillInstance::S_CanActivate(const USkillActivation& Activation) const
{
	const AUnit* Owner = GetOwnerUnit();
	if (Owner == nullptr || Owner->HasAuthority() == false)
	{
		return false;
	}
	const UStateComponent* States = Owner->GetStateComponent();
	if (States != nullptr && States->GetStateTags().HasAny(Activation.BlockingTags))
	{
		return false;
	}
	if (RemainingTurnsByLabel.FindRef(Activation.Label) > 0)
	{
		return false;
	}
	for (const FSkillCost& Cost : Activation.Cost)
	{
		if (OwnerComp == nullptr || OwnerComp->HasEnoughResource(Cost.ResourceTag, ResolveNonNegative(Cost.Amount)) == false)
		{
			return false;
		}
	}
	return true;
}

bool USkillInstance::S_ExecuteManual(const FSkillTargetData& TargetData)
{
	// 죽은 뒤에 발동하는 방식이 있을 수 있어 수동에서만 막는다
	const AUnit* Owner = GetOwnerUnit();
	if (Owner == nullptr || Owner->IsDead())
	{
		return false;
	}

	const USkillActivation_Manual* Manual = GetManualActivation();
	const USkillAimRule* AimRule = GetAimRule();
	if (AimRule == nullptr || S_CanActivate(*Manual) == false
		|| AimRule->CanSelectAll(MakeTargetingContext(), TargetData.SelectedTiles) == false)
	{
		return false;
	}
	S_CommitCost(*Manual);

	FEffectExecution Execution = MakeExecution(*Manual, TargetData.SelectedTiles);
	const UGridManager* Grid = MakeTargetingContext().Grid;
	S_Execute(Execution, TargetData.SelectedTiles, Grid != nullptr ? Grid->GetOccupantAt(TargetData.SelectedTiles[0]) : nullptr);
	return true;
}

bool USkillInstance::S_TryExecuteAuto(const USkillActivation_Auto& Auto, const FCombatIncident& Incident)
{
	AUnit* Owner = GetOwnerUnit();
	if (Owner == nullptr)
	{
		return false;
	}
	// 죽은 유닛은 자기 사망에만 반응한다 (자폭)
	const bool bOwnDeath = Incident.Type == ECombatIncidentType::Death && Incident.Victim == Owner;
	if (Owner->IsDead() && bOwnDeath == false)
	{
		return false;
	}

	const AActor* CenterActor = nullptr;
	FIntPoint CenterCoordinate = FIntPoint::ZeroValue;
	if (Auto.Trigger.FindCenter(Incident, Owner, CenterActor, CenterCoordinate) == false)
	{
		return false;
	}
	const int32 Range = ResolveNonNegative(Auto.TriggerRange);
	const FIntPoint Delta = CenterCoordinate - Owner->GetGridPosition();
	if (Range > 0 && FMath::Abs(Delta.X) + FMath::Abs(Delta.Y) > Range)
	{
		return false;
	}

	FEffectExecution Execution = MakeExecution(Auto, { CenterCoordinate });
	Execution.Incident = &Incident;
	if (UCombatCondition::CheckOrPass(Auto.Trigger.Condition, Execution, CenterActor) == false || S_CanActivate(Auto) == false)
	{
		return false;
	}
	S_CommitCost(Auto);
	S_Execute(Execution, { CenterCoordinate }, CenterActor);
	return true;
}

int32 USkillInstance::GetMaxUsesPerAction(const USkillActivation_Auto& Auto) const
{
	return ResolveNonNegative(Auto.MaxUsesPerAction);
}

void USkillInstance::S_ReduceCooldownsByOneTurn()
{
	for (auto It = RemainingTurnsByLabel.CreateIterator(); It; ++It)
	{
		if (--It.Value() <= 0)
		{
			It.RemoveCurrent();
		}
	}
}

int32 USkillInstance::GetSelectionCount() const
{
	const USkillAimRule* AimRule = GetAimRule();
	return AimRule != nullptr ? AimRule->GetSelectionCount(MakeTargetingContext()) : 1;
}

TArray<FIntPoint> USkillInstance::GetRangeTiles() const
{
	const USkillAimRule* AimRule = GetAimRule();
	return AimRule != nullptr ? AimRule->GetRangeTiles(MakeTargetingContext()) : TArray<FIntPoint>();
}

TArray<FIntPoint> USkillInstance::GetSelectableTiles() const
{
	const USkillAimRule* AimRule = GetAimRule();
	return AimRule != nullptr ? AimRule->GetSelectableTiles(MakeTargetingContext()) : TArray<FIntPoint>();
}

TArray<FIntPoint> USkillInstance::GetAffectedTiles(const FIntPoint& Center) const
{
	const UCombatHitArea* HitArea = FinalSkill.HitArea;
	return HitArea != nullptr ? HitArea->GetTiles(MakeTargetingContext(), Center) : TArray<FIntPoint>();
}

bool USkillInstance::CanHit(ETargetRelation Relation) const
{
	const UCombatHitArea* HitArea = FinalSkill.HitArea;
	return HitArea != nullptr && HitArea->CanHit(Relation);
}

int32 USkillInstance::ResolveNonNegative(const FEffectNumber& Number) const
{
	return FMath::Max(0, Number.Resolve(FinalParams, SkillDataAsset));
}

void USkillInstance::S_CommitCost(const USkillActivation& Activation)
{
	for (const FSkillCost& Cost : Activation.Cost)
	{
		OwnerComp->S_ConsumeResource(Cost.ResourceTag, ResolveNonNegative(Cost.Amount));
	}
	const int32 Cooldown = ResolveNonNegative(Activation.Cooldown);
	if (Cooldown > 0)
	{
		RemainingTurnsByLabel.Add(Activation.Label, Cooldown);
		OwnerComp->S_RefreshSkillCooldowns();
	}
}

FEffectExecution USkillInstance::MakeExecution(const USkillActivation& Activation, const TArray<FIntPoint>& Centers) const
{
	const FCombatTargetingContext Context = MakeTargetingContext();

	FEffectExecution Execution;
	Execution.Source = this;
	Execution.SourceAsset = SkillDataAsset;
	Execution.Origin = Context.CasterCoordinate;
	Execution.Instigator = GetOwnerUnit();
	Execution.Params = FinalParams;
	if (FinalSkill.HitArea != nullptr)
	{
		Execution.Targets = FinalSkill.HitArea->GatherTargets(Context, Centers);
	}
	else
	{
		UE_LOG(LogSP, Warning, TEXT("[Skill] 맞는 범위가 비어 있음 → 대상 없음 | 스킬=%s"), *GetNameSafe(SkillDataAsset));
	}

	if (Activation.Label.IsNone() == false)
	{
		Execution.MetCastConditions.Add(Activation.Label);
	}
	return Execution;
}

void USkillInstance::S_Execute(FEffectExecution& Execution, const TArray<FIntPoint>& Centers, const AActor* BaseTarget)
{
	AUnit* Caster = GetOwnerUnit();
	UCombatEventComponent* EventComp = Caster != nullptr ? Caster->GetCombatEventComponent() : nullptr;
	const FCombatSettleLock SettleLock(EventComp);
	FinalSkill.EffectSet.S_Execute(Execution, BaseTarget);

	// 스킬 1회 = 이벤트 1개. 체력을 안 바꾼 스킬도 보낸다 (시전 연출이 재생돼야 하므로)
	if (EventComp == nullptr)
	{
		return;
	}

	FEffectEventPayload Payload = Execution.MakeEventPayload();
	Payload.SkillUpgrades = AppliedUpgrades;
	Payload.Subject = Caster;
	Payload.bHasAim = Centers.IsEmpty() == false;
	Payload.AimCoordinate = Payload.bHasAim ? Centers[0] : Execution.Origin;
	EventComp->S_PushEffectEvent(Payload);
}

const USkillAimRule* USkillInstance::GetAimRule() const
{
	const USkillActivation_Manual* Manual = GetManualActivation();
	return Manual != nullptr ? Manual->AimRule : nullptr;
}

FCombatTargetingContext USkillInstance::MakeTargetingContext() const
{
	FCombatTargetingContext Context;
	Context.Params = &FinalParams;
	Context.SourceAsset = SkillDataAsset;
	if (const AUnit* Caster = GetOwnerUnit())
	{
		Context.Grid = Caster->GetWorld()->GetSubsystem<UGridManager>();
		Context.Caster = Caster;
		Context.CasterCoordinate = Caster->GetGridPosition();
		Context.CasterFaction = Caster->GetFaction();
	}
	return Context;
}

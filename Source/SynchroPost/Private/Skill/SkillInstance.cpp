#include "Skill/SkillInstance.h"
#include "Framework/CombatEventComponent.h"
#include "Framework/GridManager.h"
#include "Skill/EffectExecution.h"
#include "Skill/CombatHitArea.h"
#include "Skill/CombatTargetingContext.h"
#include "Skill/SkillActivation.h"
#include "Skill/SkillAimRule.h"
#include "Skill/SkillDataAsset.h"
#include "Unit/SkillComponent.h"
#include "Unit/StateComponent.h"
#include "Unit/Unit.h"
#include "SynchroPost.h"

void USkillInstance::InitializeSkill(USkillDataAsset* InSkillDataAsset, USkillComponent* InOwnerComp)
{
	SkillDataAsset = InSkillDataAsset;
	OwnerComp = InOwnerComp;
	RemainingTurnsByLabel.Reset();

	// TODO(Effect 7): 업그레이드의 파라미터 수정을 여기서 반영한다
	FinalParams.Reset();
	if (SkillDataAsset != nullptr)
	{
		for (const TPair<FName, FSkillParam>& Pair : SkillDataAsset->Params)
		{
			FinalParams.Add(Pair.Key, Pair.Value.Value);
		}
	}
}

AUnit* USkillInstance::GetOwnerUnit() const
{
	return OwnerComp ? Cast<AUnit>(OwnerComp->GetOwner()) : nullptr;
}

const USkillActivation_Manual* USkillInstance::GetManualActivation() const
{
	if (SkillDataAsset != nullptr)
	{
		for (const USkillActivation* Activation : SkillDataAsset->Activations)
		{
			if (const USkillActivation_Manual* Manual = Cast<USkillActivation_Manual>(Activation))
			{
				return Manual;
			}
		}
	}
	return nullptr;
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
	// 자기 스킬로 죽어도 턴은 바로 넘어가지 않는다. 죽은 뒤에 발동하는 방식이 있을 수 있어 수동에서만 막는다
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
	S_Execute(*Manual, TargetData.SelectedTiles);
	return true;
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
	const UCombatHitArea* HitArea = SkillDataAsset != nullptr ? SkillDataAsset->HitArea : nullptr;
	return HitArea != nullptr ? HitArea->GetTiles(MakeTargetingContext(), Center) : TArray<FIntPoint>();
}

bool USkillInstance::CanHit(ETargetRelation Relation) const
{
	const UCombatHitArea* HitArea = SkillDataAsset != nullptr ? SkillDataAsset->HitArea : nullptr;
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
	}
}

void USkillInstance::S_Execute(const USkillActivation& Activation, const TArray<FIntPoint>& Centers)
{
	AUnit* Caster = GetOwnerUnit();
	const FCombatTargetingContext Context = MakeTargetingContext();

	FEffectExecution Execution;
	Execution.Source = this;
	Execution.SourceAsset = SkillDataAsset;
	Execution.Origin = Context.CasterCoordinate;
	Execution.Instigator = Caster;
	Execution.Params = FinalParams;
	if (SkillDataAsset->HitArea != nullptr)
	{
		Execution.Targets = SkillDataAsset->HitArea->GatherTargets(Context, Centers);
	}
	else
	{
		UE_LOG(LogSP, Warning, TEXT("[Skill] 맞는 범위가 비어 있음 → 대상 없음 | 스킬=%s"), *GetNameSafe(SkillDataAsset));
	}

	if (Activation.Label.IsNone() == false)
	{
		Execution.MetCastConditions.Add(Activation.Label);
	}
	const AActor* BaseTarget = Context.Grid != nullptr && Centers.IsEmpty() == false ? Context.Grid->GetOccupantAt(Centers[0]) : nullptr;
	SkillDataAsset->EffectSet.S_Execute(Execution, BaseTarget);

	// 스킬 1회 = 이벤트 1개. 체력을 안 바꾼 스킬도 보낸다 (시전 연출이 재생돼야 하므로)
	UCombatEventComponent* EventComp = Caster != nullptr ? Caster->GetCombatEventComponent() : nullptr;
	if (EventComp == nullptr)
	{
		return;
	}

	FEffectEventPayload Payload = Execution.MakeEventPayload();
	Payload.Subject = Caster;
	Payload.bHasAim = Centers.IsEmpty() == false;
	Payload.AimCoordinate = Payload.bHasAim ? Centers[0] : Context.CasterCoordinate;

	FCombatEvent Event;
	Event.Source = Caster;
	Event.Payload = FInstancedStruct::Make(Payload);
	EventComp->PushEvent(Event);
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

#include "StatusEffect/StatusEffect_DoT.h"
#include "Unit/StateComponent.h"
#include "Unit/Unit.h"
#include "Interfaces/Damageable.h"
#include "Types/SPCombatEventStructure.h"

void UStatusEffect_DoT::InitializeDoT(AUnit* InSource, int32 InDamagePerTurn, const FGameplayTagContainer& InActionTypeTagss)
{
	Source = InSource;
	DamagePerTurn = InDamagePerTurn;
	ActionTypeTags = InActionTypeTagss;
}

void UStatusEffect_DoT::OnTurnEnd_Implementation(const FStateTagEntry& Entry)
{
	AUnit* OwnerUnit = OwnerComp ? Cast<AUnit>(OwnerComp->GetOwner()) : nullptr;
	if (OwnerUnit == nullptr || OwnerUnit->HasAuthority() == false || OwnerUnit->IsDead())
	{
		return;
	}

	FSPHealthActionData ActionData;
	ActionData.Causer = Source.Get();
	ActionData.Amount = DamagePerTurn;
	ActionData.ActionTypeTags = ActionTypeTags;

	FHealthRecord Record;
	Record.HealthBefore = IDamageable::Execute_GetCurrentHealth(OwnerUnit);
	Record.ActionData = IDamageable::Execute_ApplyHealthChange(OwnerUnit, ActionData);
	Record.HealthAfter = IDamageable::Execute_GetCurrentHealth(OwnerUnit);
	OwnerComp->S_PushStateEvent(Entry.DataAsset, FInstancedStruct::Make(Record));
}

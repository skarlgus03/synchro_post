
#include "StatusEffect/StatusEffect_DoT.h"
#include "Unit/StateComponent.h"
#include "Unit/Unit.h"
#include "Interfaces/Damageable.h"
#include "Framework/CombatEventComponent.h"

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

	const FSPHealthActionData Result = IDamageable::Execute_ApplyHealthChange(OwnerUnit, ActionData);
	if (UCombatEventComponent* EventComp = OwnerUnit->GetCombatEventComponent())
	{
		FDoTDamagePayload Damage;
		Damage.EffectTag = Entry.GetTag();
		Damage.Amount = Result.Amount;
		Damage.HealthAfterChange = IDamageable::Execute_GetCurrentHealth(OwnerUnit);
		Damage.bIsCriticalHit = Result.bIsCriticalHit;
		Damage.ActionTypeTags = Result.ActionTypeTags;

		FCombatEvent Event;
		Event.Source = OwnerUnit;
		Event.Payload = FInstancedStruct::Make(Damage);
		EventComp->PushEvent(Event);
	}
}

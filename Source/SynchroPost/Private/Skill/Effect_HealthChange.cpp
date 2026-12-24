#include "Skill/Effect_HealthChange.h"
#include "Skill/CombatValue.h"
#include "Interfaces/Damageable.h"
#include "Types/SPGameplayTags.h"
#include "SynchroPost.h"

int32 UEffect_HealthChange::Apply(FEffectExecution& Execution, const FAffectedTarget& Target) const
{
	AActor* Actor = Target.Actor.Get();
	if (Actor == nullptr || Actor->Implements<UDamageable>() == false)
	{
		return 0;
	}

	const int32 HealthBefore = IDamageable::Execute_GetCurrentHealth(Actor);
	if (HealthBefore <= 0)
	{
		return 0;   // 앞 줄이 이미 죽였거나 부쉈다. 회복으로 되살리지도 않는다
	}

	FSPHealthActionData Hit = BuildHit(Execution, Actor);
	Hit.Causer = Execution.Instigator;

	FHealthRecord Record;
	Record.HealthBefore = HealthBefore;
	Record.ActionData = IDamageable::Execute_ApplyHealthChange(Actor, Hit);
	Record.HealthAfter = IDamageable::Execute_GetCurrentHealth(Actor);
	const int32 ChangedHealth = FMath::Abs(Record.HealthAfter - Record.HealthBefore);

	AddRecord(Execution, Target, FInstancedStruct::Make(Record));
	return ChangedHealth;
}

int32 UEffect_HealthChange::ResolveAmount(const UCombatValue* Amount, const FEffectExecution& Execution, const AActor* Target)
{
	if (Amount == nullptr)
	{
		UE_LOG(LogSP, Warning, TEXT("[Effect] 피해·회복의 Amount가 비어 있음 → 0 | 출처=%s"), *GetNameSafe(Execution.SourceAsset));
		return 0;
	}
	return FMath::Max(0, Amount->Resolve(Execution, Target));
}

FSPHealthActionData UEffect_Damage::BuildHit(const FEffectExecution& Execution, const AActor* Target) const
{
	FSPHealthActionData Hit;

	if (Parts.Num() == 0)
	{
		UE_LOG(LogSP, Warning, TEXT("[Effect] 피해 조각이 비어 있음 → 피해 0 | 출처=%s"), *GetNameSafe(Execution.SourceAsset));
	}

	for (const FDamagePartSpec& Spec : Parts)
	{
		FDamagePart& Part = Hit.Parts.AddDefaulted_GetRef();
		Part.Amount = ResolveAmount(Spec.Amount, Execution, Target);
		Part.Tags = Spec.TraitTags;

		if (Spec.DamageType.IsValid())
		{
			Part.Tags.AddTag(Spec.DamageType);
		}
		else
		{
			UE_LOG(LogSP, Warning, TEXT("[Effect] 피해 유형이 빈 조각 → 방어 무시(고정 피해)로 계산됨 | 출처=%s"), *GetNameSafe(Execution.SourceAsset));
		}
	}

	Hit.SyncTotalsFromParts();   // 방어 전 합계·태그. ActionTypeTags를 보는 곳(회복 판정 등)용
	return Hit;
}

FSPHealthActionData UEffect_Heal::BuildHit(const FEffectExecution& Execution, const AActor* Target) const
{
	FSPHealthActionData Hit;
	Hit.Amount = ResolveAmount(Amount, Execution, Target);
	Hit.ActionTypeTags.AddTag(SPTags::Action::Heal);
	return Hit;
}

#include "Skill/PresentationStep.h"
#include "Unit/Unit.h"
#include "Interfaces/Damageable.h"
#include "Framework/GridManager.h"
#include "GameFramework\Character.h"
#include "Components/SkeletalMeshComponent.h"
#include "SynchroPost.h"

void UPresentationStep::Start(const FPresentationContext& InCtx)
{
	Ctx = InCtx;
	Finish();
}

void UPresentationStep::Finish()
{
	if (bFinished)
	{
		return;
	}
	bFinished = true;
	OnStepFinishedEvent.ExecuteIfBound();
}

UWorld* UPresentationStep::GetContextWorld() const
{
	const AUnit* Caster = Ctx.Caster.Get();
	return Caster ? Caster->GetWorld() : nullptr;
}

void UPresentationStep::PresentTargetResult(const FCombatEventTarget& TargetData) const
{
	AActor* TargetActor = TargetData.Target.Get();
	if (TargetActor == nullptr || TargetActor->Implements<UDamageable>() == false)
	{
		return;
	}

	if (TargetData.ActionData.Amount == 0)
	{
		return;
	}

	const int32 DisplayAmount = TargetData.HealthAfterChange - TargetData.HealthBeforeChange;
	UE_LOG(LogSP, Verbose, TEXT("[SP] 결과표시 %s : HP %d -> %d (%d)"),
		*GetNameSafe(TargetActor),
		TargetData.HealthBeforeChange, TargetData.HealthAfterChange, DisplayAmount);

	IDamageable::Execute_ApplyVisualDamage(
		TargetActor,
		DisplayAmount,
		TargetData.HealthAfterChange,
		TargetData.ActionData.bIsCriticalHit,
		TargetData.ActionData.ActionTypeTags);

}

FVector UPresentationStep::ResolveTargetLocation(const FCombatEventTarget& TargetData, FName InSocketName, const FVector& InOffset) const
{
	FVector Base = FVector::ZeroVector;

	if (const AActor* TargetActor = TargetData.Target.Get())
	{
		Base = TargetActor->GetActorLocation();

		if (const AUnit* TargetUnit = Cast<AUnit>(TargetActor))
		{
			FVector SocketLocation;
			if (TargetUnit->FindSocketLocation(InSocketName, SocketLocation))
			{
				Base = SocketLocation;
			}
		}
	}
	else if (UWorld* World = GetContextWorld())
	{
		if (UGridManager* GridManager = World->GetSubsystem<UGridManager>())
		{
			Base = GridManager->GetTileWorldLocation(TargetData.Coordinate);
		}
	}

	return Base + InOffset;
}

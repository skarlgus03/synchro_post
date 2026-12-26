#include "Skill/PresentationStep.h"
#include "Skill/EffectDataValidation.h"
#include "Skill/CombatPresentation.h"
#include "Unit/Unit.h"
#include "Framework/GridManager.h"
#include "Engine/World.h"

void UPresentationStep::Begin(UCombatPresentation* InPresentation)
{
	Presentation = InPresentation;
	Start();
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

void UPresentationStep::CollectErrors(const FEffectSetNames& KnownNames, TArray<FText>& OutErrors) const
{
	const TArray<FName>* Names = GetResultNames();
	if (Names == nullptr)
	{
		return;
	}
	for (const FName& Name : *Names)
	{
		if (KnownNames.EffectNames.Contains(Name) == false)
		{
			OutErrors.Add(FText::Format(NSLOCTEXT("PresentationStep", "UnknownEffectName", "연출 Step({0})이 없는 EffectName을 가리킨다: {1}"),
				FText::FromString(GetClass()->GetName()), FText::FromName(Name)));
		}
	}
}

const FEffectEventPayload& UPresentationStep::GetPayload() const
{
	check(Presentation != nullptr);   // Begin 뒤에만 부른다
	return Presentation->GetPayload();
}

USkillComponent* UPresentationStep::GetCueSource() const
{
	const AUnit* Subject = GetSubject();
	return Subject != nullptr ? Subject->GetSkillComponent() : nullptr;
}

FVector UPresentationStep::GetTileLocation(const FIntPoint& Coordinate) const
{
	const UWorld* World = GetWorld();
	const UGridManager* GridManager = World != nullptr ? World->GetSubsystem<UGridManager>() : nullptr;
	return GridManager != nullptr ? GridManager->GetTileWorldLocation(Coordinate) : FVector::ZeroVector;
}

FVector UPresentationStep::ResolveTargetLocation(const FAffectedTarget& Target, FName InSocketName, const FVector& InOffset) const
{
	const AActor* TargetActor = Target.Actor.Get();
	if (IsValid(TargetActor) == false)
	{
		return GetTileLocation(Target.Coordinate) + InOffset;
	}

	FVector SocketLocation;
	const AUnit* TargetUnit = Cast<AUnit>(TargetActor);
	if (TargetUnit != nullptr && TargetUnit->FindSocketLocation(InSocketName, SocketLocation))
	{
		return SocketLocation + InOffset;
	}
	return TargetActor->GetActorLocation() + InOffset;
}

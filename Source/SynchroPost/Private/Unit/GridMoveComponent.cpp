#include "Unit/GridMoveComponent.h"
#include "Net/UnrealNetwork.h"
#include "Unit/Unit.h"
#include "Math/StatMath.h"
#include "Unit/StateComponent.h"
#include "Types/SPCombatEventStructure.h"
#include "Framework/CombatEventComponent.h"
#include "Framework/SynchroPostSettings.h"
#include "Framework/GridManager.h"
#include "Framework/TurnManager.h"


// Sets default values for this component's properties
UGridMoveComponent::UGridMoveComponent()
{
	PrimaryComponentTick.bCanEverTick = false;

	SetIsReplicatedByDefault(true);

}


// Called when the game starts
void UGridMoveComponent::BeginPlay()
{
	Super::BeginPlay();
	
	OwnerUnit = Cast<AUnit>(GetOwner());
	if (UWorld* World = GetWorld())
	{
		CachedGridManager = World->GetSubsystem<UGridManager>();
	}
}

void UGridMoveComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(UGridMoveComponent, CurrentMovePoint);
	DOREPLIFETIME(UGridMoveComponent, BaseMovePoint);
}

bool UGridMoveComponent::RequestMove(const FIntPoint& Destination)
{
	if (GetOwnerRole() != ROLE_Authority || IsValid(OwnerUnit) == false || CachedGridManager == nullptr || CanMove() == false)
	{
		return false;
	}

	const TArray<FIntPoint> Path = CachedGridManager->FindPath(OwnerUnit->GetGridPosition(), Destination, GetAvailableMovePoint());
	if (Path.IsEmpty())
	{
		return false;
	}

	UCombatEventComponent* Events = OwnerUnit->GetCombatEventComponent();
	const bool bPlayerMove = OwnerUnit->GetControllingPlayerState() != nullptr;
	int32 Walked = 0;
	{
		FCombatActionScope ActionScope(Events);
		Walked = CachedGridManager->S_WalkPath(OwnerUnit, Path, [this]()
		{
			--CurrentMovePoint;
		}, [this, Events](const FMoveStep& Step)
		{
			if (Events == nullptr)
			{
				return;
			}
			FCombatEvent Event;
			Event.Source = OwnerUnit;
			if (Step.StepType == EMoveStepType::Segment)
			{
				FMoveEventPayload Segment;
				Segment.Waypoints = Step.Waypoints;
				Event.Payload = FInstancedStruct::Make(Segment);
			}
			else
			{
				FTriggerEventPayload Trigger;
				Trigger.Trigger = Step.Trigger;
				Trigger.Result = Step.Result;
				Event.Payload = FInstancedStruct::Make(Trigger);
			}
			Events->PushEvent(Event);
		});
	}

	// AI는 자신의 실행 루프에서 종료한다. 플레이어는 사망 후 입력을 기다리지 않는다.
	if (Walked > 0 && bPlayerMove && IsValid(OwnerUnit) && OwnerUnit->IsDead())
	{
		if (UTurnManager* Turns = GetWorld()->GetSubsystem<UTurnManager>())
		{
			Turns->S_FinishDeadMover(OwnerUnit);
		}
	}
	return Walked > 0;
}

bool UGridMoveComponent::CanMove() const
{
	return IsValid(OwnerUnit) && OwnerUnit->IsDead() == false && GetAvailableMovePoint() > 0;
}

float UGridMoveComponent::GetMovementPenaltyMultiplier() const
{
	if (OwnerUnit == nullptr || OwnerUnit->GetStateComponent() == nullptr)
	{
		return 1.0f;
	}

	const USynchroPostSettings* GlobalRules = GetDefault<USynchroPostSettings>();
	const FGameplayTagContainer CurrentTags = OwnerUnit->GetStateComponent()->GetStateTags();

	int32 WorstRemainingPercent = StatMath::PercentScale; // 기본값: 페널티 없음

	for (const FGameplayTag& Tag : CurrentTags)
	{
		if (const int32* Override = PenaltyOverrideByTag.Find(Tag))
		{
			WorstRemainingPercent = FMath::Min(WorstRemainingPercent, *Override);
		}
		else if (const int32* GlobalValue = GlobalRules->DefaultMovementPenaltyTable.Find(Tag))
		{
			WorstRemainingPercent = FMath::Min(WorstRemainingPercent, *GlobalValue);
		}
	}

	return FMath::Clamp(StatMath::PercentToFloat(WorstRemainingPercent), 0.0f, 1.0f);
}

void UGridMoveComponent::RefillMovePoint()
{
	if (OwnerUnit)
	{
		const USynchroPostSettings* GlobalRules = GetDefault<USynchroPostSettings>();
		BaseMovePoint = FMath::FloorToInt32(OwnerUnit->GetSpeed() * GlobalRules->SpeedToMovePointRatio);
		CurrentMovePoint = BaseMovePoint;
		UE_LOG(LogTemp, Log, TEXT("RefillMovePoint: %s, BaseMovePoint=%d, CurrentMovePoint=%d"), *OwnerUnit->GetName(), BaseMovePoint, CurrentMovePoint);
	}
}

void UGridMoveComponent::SetMovementPenaltyOverride(const FGameplayTag& Tag, float NewPenalty)
{
	PenaltyOverrideByTag.Add(Tag, NewPenalty);
}

int32 UGridMoveComponent::GetAvailableMovePoint() const
{
	const int32 PenalizedCap = FMath::FloorToInt32(BaseMovePoint * GetMovementPenaltyMultiplier());
	return FMath::Min(CurrentMovePoint, PenalizedCap);
}

void UGridMoveComponent::OnRep_MovePoint()
{
}





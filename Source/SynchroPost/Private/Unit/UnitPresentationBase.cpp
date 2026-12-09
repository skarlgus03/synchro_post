#include "Unit/UnitPresentationBase.h"
#include "Unit/Unit.h"
#include "Math/GridMath.h"

void UUnitPresentationBase::PresentDeath_Implementation(AUnit* Owner)
{
	if (Owner == nullptr)
	{
		return;
	}

	Owner->SetActorHiddenInGame(true);
	Owner->SetActorEnableCollision(false);
	Owner->NotifyMyPresentationFinished(Owner->GetPresentationSerial());
}

void UUnitPresentationBase::PresentRevive_Implementation(AUnit* Owner)
{
	if (Owner == nullptr)
	{
		return;
	}

	Owner->SetActorHiddenInGame(false);
	Owner->SetActorEnableCollision(true);
	Owner->NotifyMyPresentationFinished(Owner->GetPresentationSerial());
}

void UUnitPresentationBase::PresentMoveSegment_Implementation(AUnit* Owner, const TArray<FIntPoint>& Waypoints)
{
	if (Owner == nullptr)
	{
		return;
	}
	if (Waypoints.Num() > 0)
	{
		Owner->SnapToTile(Waypoints.Last());
	}
	Owner->NotifyMyPresentationFinished(Owner->GetPresentationSerial());
}

void UUnitPresentationBase::PresentHit_Implementation(AUnit* Owner)
{
	
}

void UUnitPresentationBase::PresentFace_Implementation(AUnit* Owner, const FIntPoint& From, const FIntPoint& Toward)
{
	FRotator Target;
	if (Owner && CalcFacingRotation(From, Toward, Target))
	{
		Owner->SetActorRotation(Target);
	}
}

void UUnitPresentationBase::FinalizeDeath(AUnit* Owner)
{
	if (Owner)
	{
		Owner->SetActorHiddenInGame(true);
		Owner->SetActorEnableCollision(false);
	}
}

void UUnitPresentationBase::FinalizeRevive(AUnit* Owner)
{
	if (Owner)
	{
		Owner->SetActorHiddenInGame(false);
		Owner->SetActorEnableCollision(true);
	}
}

void UUnitPresentationBase::FinalizeMoveSegment(AUnit* Owner, const TArray<FIntPoint>& Waypoints)
{
	if (Owner == nullptr || Waypoints.Num() == 0)
	{
		return;
	}
	Owner->SnapToTile(Waypoints.Last());

	FRotator FinalRotation;
	if (Waypoints.Num() >= 2 && CalcFacingRotation(Waypoints[Waypoints.Num() - 2], Waypoints.Last(), FinalRotation))
	{
		Owner->SetActorRotation(FinalRotation);
	}
}

bool UUnitPresentationBase::CalcFacingRotation(const FIntPoint& From, const FIntPoint& Toward, FRotator& OutRotation)
{
	if (From == Toward)
	{
		return false;
	}

	const FIntPoint Dir = GridMath::ToCardinalDirection(Toward - From);
	OutRotation = FRotator(0.f, FVector(Dir.X, Dir.Y, 0.f).Rotation().Yaw, 0.f);
	return true;
}

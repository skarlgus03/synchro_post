#include "Skill/Step_LaunchProjectiles.h"
#include "Skill/CombatPresentation.h"
#include "Skill/ProjectileActor.h"
#include "Unit/Unit.h"
#include "TimerManager.h"
#include "Engine/World.h"
#include "SynchroPost.h"

namespace Step_LaunchProjectilesPrivate
{
	const FVector ChestOffset(0.f, 0.f, 60.f);
}

void UStep_LaunchProjectiles::Start()
{
	MyPieces = GetPresentation()->GetClaimedPieces(this);

	// 쏠 수 없으면 맡은 결과는 대본이 끝날 때 표시한다
	UWorld* World = GetWorld();
	const int32 ShotCount = GetPayload().Targets.Num();
	if (World == nullptr || ProjectileClass == nullptr || ShotCount == 0)
	{
		UE_LOG(LogSP, Verbose, TEXT("[SP] 투사체 발사: 투사체 클래스 또는 대상 없음"));
		Finish();
		return;
	}

	PendingArrivals = ShotCount;
	UE_LOG(LogSP, Verbose, TEXT("[SP] 투사체 %d발 발사"), PendingArrivals);

	// IntervalBetweenShots이 0이면 동시 발사, 0보다 크면 순차 발사
	for (int32 i = 0; i < ShotCount; ++i)
	{
		if (IntervalBetweenShots <= 0.f || i == 0)
		{
			LaunchOne(i);
			continue;
		}

		FTimerHandle& Handle = ShotTimers.AddDefaulted_GetRef();
		World->GetTimerManager().SetTimer(Handle,
			FTimerDelegate::CreateUObject(this, &UStep_LaunchProjectiles::LaunchOne, i),
			IntervalBetweenShots * i, false);
	}

	if (bWaitForAllArrivals == false)
	{
		Finish();
	}
}

void UStep_LaunchProjectiles::LaunchOne(int32 Index)
{
	const FAffectedTarget& Target = GetPayload().Targets[Index];
	AUnit* Subject = GetSubject();

	FVector SpawnLocation = Subject != nullptr
		? Subject->GetActorLocation()
		: GetTileLocation(GetPayload().OriginCoordinate) + Step_LaunchProjectilesPrivate::ChestOffset;
	FVector MuzzleLocation;
	if (Subject != nullptr && Subject->FindSocketLocation(MuzzleSocketName, MuzzleLocation))
	{
		SpawnLocation = MuzzleLocation;
	}

	const FVector Destination = IsValid(Target.Actor)
		? Target.Actor->GetActorLocation() + Step_LaunchProjectilesPrivate::ChestOffset
		: GetTileLocation(Target.Coordinate);

	FActorSpawnParameters SpawnParams;
	SpawnParams.Owner = Subject;
	AProjectileActor* Projectile = GetWorld()->SpawnActor<AProjectileActor>(
		ProjectileClass, SpawnLocation, (Destination - SpawnLocation).Rotation(), SpawnParams);

	// 발사 실패해도 결과는 표시하고 카운트를 깎는다. 안 그러면 대본이 멈춘다.
	if (Projectile == nullptr)
	{
		UE_LOG(LogSP, Warning, TEXT("[SP] 투사체 발사 실패 - 즉시 결과 표시로 대체"));
		HandleArrival(Index);
		return;
	}

	ExpectedSeconds = FMath::Max(ExpectedSeconds, IntervalBetweenShots * GetPayload().Targets.Num()
		+ static_cast<float>(FVector::Dist(SpawnLocation, Destination)) / ProjectileSpeed);

	// 구독을 먼저, Initialize(타이머 시작)를 나중에.
	FlyingProjectiles.Add(Projectile);
	Projectile->OnArrivedEvent.AddUObject(this, &UStep_LaunchProjectiles::HandleArrival, Index);
	Projectile->Initialize(Destination, ImpactEffect, ProjectileSpeed);
}

void UStep_LaunchProjectiles::HandleArrival(int32 Index)
{
	--PendingArrivals;
	UE_LOG(LogSP, Verbose, TEXT("[SP] 투사체 도착 (남은 %d)"), PendingArrivals);

	// 이 투사체의 대상만 표시한다. 거리가 달라 도착 시각이 제각각이어도 각자 자기 시점에 터진다.
	// 투사체가 안 가는 대상의 결과(흡혈로 회복한 시전자 등)는 마지막 도착 때 표시한다.
	const AActor* Target = GetPayload().Targets[Index].Actor.Get();
	FPresentationResults& Results = GetPresentation()->GetResults();
	for (const int32 PieceIndex : MyPieces)
	{
		if (PendingArrivals <= 0 || Results.GetRecord(Results.GetPieces()[PieceIndex]).Target.Get() == Target)
		{
			Results.ShowRemaining(PieceIndex, /*bDoHitMontage*/ true);
		}
	}

	if (PendingArrivals > 0)
	{
		return;
	}
	if (IsFinished())
	{
		GetPresentation()->NotifyBackgroundWorkFinished();
	}
	else
	{
		Finish();
	}
}

void UStep_LaunchProjectiles::Abort()
{
	if (UWorld* World = GetWorld())
	{
		for (FTimerHandle& Handle : ShotTimers)
		{
			World->GetTimerManager().ClearTimer(Handle);
		}
	}
	ShotTimers.Reset();

	// 남은 결과는 대본이 바로 보여주므로 날아가던 것이 뒤늦게 터지면 안 된다
	for (const TWeakObjectPtr<AProjectileActor>& Projectile : FlyingProjectiles)
	{
		if (Projectile.IsValid())
		{
			Projectile->OnArrivedEvent.RemoveAll(this);
			Projectile->Destroy();
		}
	}
	FlyingProjectiles.Reset();
	PendingArrivals = 0;
}

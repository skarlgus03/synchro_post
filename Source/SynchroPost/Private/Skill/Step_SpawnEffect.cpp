#include "Skill/Step_SpawnEffect.h"
#include "NiagaraSystem.h"
#include "TimerManager.h"
#include "NiagaraFunctionLibrary.h"
#include "Engine/World.h"
#include "SynchroPost.h"

void UStep_SpawnEffect::Start()
{
	UWorld* World = GetWorld();
	UNiagaraSystem* System = Effect.LoadSynchronous();

	const TArray<FAffectedTarget>& Targets = GetPayload().Targets;
	if (World == nullptr || System == nullptr)
	{
		UE_LOG(LogSP, Warning, TEXT("[SP] 이펙트 스폰: 이펙트 없음"));
		Finish();
		return;
	}

	if (bPerTarget)
	{
		for (const FAffectedTarget& TargetData : Targets)
		{
			const FVector Location = ResolveTargetLocation(TargetData, SocketName, Offset);
			UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, System, Location);
		}
		UE_LOG(LogSP, Verbose, TEXT("[SP] 이펙트 %d개 스폰"), Targets.Num());
	}
	else
	{
		// 타겟들의 중심 한 곳에만. Offset은 중심을 구한 뒤 한 번만 더한다.
		FVector Center = FVector::ZeroVector;
		for (const FAffectedTarget& TargetData : Targets)
		{
			Center += ResolveTargetLocation(TargetData, SocketName) / Targets.Num();
		}
		if (Targets.IsEmpty())
		{
			// 아무도 안 맞았으면 조준한 칸, 조준이 없으면 기준 칸
			Center = GetTileLocation(GetPayload().bHasAim ? GetPayload().AimCoordinate : GetPayload().OriginCoordinate);
		}

		UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, System, Center + Offset);
		UE_LOG(LogSP, Verbose, TEXT("[SP] 이펙트 1개 스폰 (타겟 중심)"));
	}

	if (WaitSeconds <= 0.f)
	{
		Finish();
		return;
	}

	World->GetTimerManager().SetTimer(WaitTimer, this,
		&UStep_SpawnEffect::HandleWaitFinished, WaitSeconds, false);
}

void UStep_SpawnEffect::Abort()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(WaitTimer);
	}
}

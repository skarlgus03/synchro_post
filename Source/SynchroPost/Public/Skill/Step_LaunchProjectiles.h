#pragma once

#include "CoreMinimal.h"
#include "Skill/PresentationStep.h"
#include "Step_LaunchProjectiles.generated.h"

class AProjectileActor;
class UNiagaraSystem;

UCLASS(DisplayName = "투사체 발사")
class SYNCHROPOST_API UStep_LaunchProjectiles : public UPresentationStep
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	virtual void Abort() override;
	virtual float GetExpectedSeconds() const override { return ExpectedSeconds; }
	virtual const TArray<FName>* GetResultNames() const override { return &EffectNames; }
	virtual bool HasBackgroundWork() const override { return PendingArrivals > 0; }

protected:
	virtual void Start() override;

private:
	void LaunchOne(int32 Index);
	void HandleArrival(int32 Index);

	// ======================================== PROPERTIES ========================================
public:
	// 도착할 때 보여줄 Effect 줄의 이름. 비우면 다른 Step이 맡지 않은 나머지 전부
	UPROPERTY(EditAnywhere, Category = "Projectile")
	TArray<FName> EffectNames;

	UPROPERTY(EditAnywhere, Category = "Projectile")
	TSubclassOf<AProjectileActor> ProjectileClass;

	UPROPERTY(EditAnywhere, Category = "Projectile")
	TSoftObjectPtr<UNiagaraSystem> ImpactEffect;

	/** 비어있으면 연출 주체 위치에서 발사. 주체가 없으면 기준 칸 */
	UPROPERTY(EditAnywhere, Category = "Projectile")
	FName MuzzleSocketName = NAME_None;

	// 발사 속도. cm/s 단위. 0이면 ProjectileActor의 기본값 사용
	UPROPERTY(EditAnywhere, Category = "Projectile", meta = (ClampMin = "1.0"))
	float ProjectileSpeed = 2000.f;

	/** 0이면 동시 발사. 0보다 크면 그 간격으로 순차 발사 (연사) */
	UPROPERTY(EditAnywhere, Category = "Projectile", meta = (ClampMin = "0.0"))
	float IntervalBetweenShots = 0.f;

	/** true면 마지막 투사체가 도착해야 다음 줄로. false면 쏘기만 하고 즉시 다음 줄 */
	UPROPERTY(EditAnywhere, Category = "Projectile")
	bool bWaitForAllArrivals = true;

private:
	TArray<int32> MyPieces;
	TArray<TWeakObjectPtr<AProjectileActor>> FlyingProjectiles;
	TArray<FTimerHandle> ShotTimers;
	int32 PendingArrivals = 0;
	float ExpectedSeconds = 0.f;
};

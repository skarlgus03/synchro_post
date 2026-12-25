#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ProjectileActor.generated.h"

class UNiagaraComponent;
class UNiagaraSystem;
class UProjectileMovementComponent;

DECLARE_MULTICAST_DELEGATE(FOnProjectileArrived);

UCLASS()
class SYNCHROPOST_API AProjectileActor : public AActor
{
	GENERATED_BODY()

	// ========================================== EVENTS ==========================================
public:
	// 도착시 발생. Step이 구독해서 결과를 표시 + 도착 카운트를 한다.
	FOnProjectileArrived OnArrivedEvent;

	// ========================================= FUNCTIONS ========================================
public:
	AProjectileActor();

	void Initialize(const FVector& DestinationLocation, TSoftObjectPtr<UNiagaraSystem> InImpactEffect, float Speed = 2000.f);

protected:
	UFUNCTION()
	void OnArrival();

	// ======================================== PROPERTIES ========================================
protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Projectile")
	TObjectPtr<UNiagaraComponent> TravelEffectComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Projectile")
	TObjectPtr<UProjectileMovementComponent> ProjectileMovement;

	TSoftObjectPtr<UNiagaraSystem> ImpactEffect;
	FTimerHandle ArrivalTimerHandle;
};



#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Grid/Tile.h"
#include "GridStateComponent.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnTileGridUpdate);

UCLASS( ClassGroup=(Custom), meta=(BlueprintSpawnableComponent) )
class SYNCHROPOST_API UGridStateComponent : public UActorComponent
{
	GENERATED_BODY()

	// ========================================== EVENTS ==========================================
public:
	UPROPERTY(BlueprintAssignable)
	FOnTileGridUpdate OnTileGridUpdatedEvent;

	// ========================================= FUNCTIONS ========================================
public:
	UGridStateComponent();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	static UGridStateComponent* Get(const UObject* WorldContext);

	FTileGrid& GetTileGridMutable() { return TileGrid; }
	const FTileGrid& GetTileGrid() const { return TileGrid; }

	// 서버 전용. 그리드를 생성하고 초기화함.
	void S_InitializeGrid(int32 Width, int32 Height, float TileSize, const FVector& Origin);

protected:
	UFUNCTION()
	void OnRep_TileGrid();

	UFUNCTION()
	void OnRep_GridDimensions();

private:
	void TryBroadcastGridUpdated();

	// ======================================== PROPERTIES ========================================
protected:
	UPROPERTY(ReplicatedUsing = OnRep_TileGrid)
	FTileGrid TileGrid;

	/** 그리드 치수의 단일 출처. TileGrid 안의 GridWidth/Height/TileSize는 이것의 캐시다. */
	UPROPERTY(ReplicatedUsing = OnRep_GridDimensions)
	FIntPoint GridDimensions = FIntPoint::ZeroValue;

	UPROPERTY(ReplicatedUsing = OnRep_GridDimensions)
	float GridTileSize = 100.0f;

	UPROPERTY(ReplicatedUsing = OnRep_GridDimensions)
	FVector GridOrigin = FVector::ZeroVector;
};


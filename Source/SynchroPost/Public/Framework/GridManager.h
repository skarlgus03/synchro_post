
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Grid/Tile.h"
#include "Grid/GridTrigger.h"
#include "Types/SPCombatEventStructure.h"
#include "Interfaces/TileTrigger.h"
#include "GridManager.generated.h"

class UTileMapDataAsset;
class AUnit;

USTRUCT()
struct FTileTriggerList
{
    GENERATED_BODY()

    UPROPERTY()
    TArray<TScriptInterface<ITileTrigger>> Triggers;
};

USTRUCT(BlueprintType)
struct FGridReachability
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly)
    TMap<FIntPoint, int32> DistanceFromStart;
};

UCLASS()
class SYNCHROPOST_API UGridManager : public UWorldSubsystem
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	// 이 기기의 그리드가 다 도착했나 (치수 + 모든 칸). 클라는 치수와 칸이 따로 와서 BeginPlay 때 아직일 수 있다.
	// 아니면 UGridStateComponent::OnTileGridUpdatedEvent를 구독하고 콜백에서 다시 확인한다 (알림은 "바뀌었다"는 뜻일 뿐)
	bool IsGridReady() const;

	// 스테이지 시작시, 호출
	UFUNCTION(BlueprintCallable, Category = "Grid")
	void LoadGrid(UTileMapDataAsset* StageData);

	// 좌표에 있는 유닛을 반환. 없으면 nullptr 반환
	UFUNCTION(BlueprintCallable, Category = "Grid")
	AUnit* GetUnitAt(const FIntPoint& Coord) const;

	// 좌표가 이동 가능한지 확인. 이동 불가하면 false 반환
	UFUNCTION(BlueprintCallable, Category = "Grid")
	bool IsWalkable(const FIntPoint& Coord) const;

	// 좌표에 유닛을 배치. 이미 유닛이 있으면 덮어씀
	UFUNCTION(BlueprintCallable, Category = "Grid")
	void SetUnitAt(const FIntPoint& Coord, AUnit* Unit);

	// 좌표에 있는 유닛 제거
	UFUNCTION(BlueprintCallable, Category = "Grid")
	void ClearUnitAt(const FIntPoint& Coord);

	// 좌표에 있는 액터(유닛 또는 장애물)를 반환. 없으면 nullptr 반환
	UFUNCTION(BlueprintCallable, Category = "Grid")
	AActor* GetOccupantAt(const FIntPoint& Coord) const;

	UFUNCTION(BlueprintCallable, Category = "Grid")
	void SetOccupantAt(const FIntPoint& Coord, AActor* Occupant);

	UFUNCTION(BlueprintCallable, Category = "Grid")
	void ClearOccupantAt(const FIntPoint& Coord);

	// 좌표에 있는 타일의 타입을 변경
	UFUNCTION(BlueprintCallable, Category = "Grid")
	void SetTileType(const FIntPoint& Coord, ETileType NewType);

	// 좌표에 타일 효과를 추가. Duration이 -1이면 무한 지속, 0이면 즉시 제거
	UFUNCTION(BlueprintCallable, Category = "Grid")
	void AddTileEffect(const FIntPoint& Coord, FGameplayTag EffectTag, int32 Duration = -1);

	UFUNCTION(BlueprintCallable, Category = "Grid")
	void RemoveTileEffect(const FIntPoint& Coord, FGameplayTag EffectTag);

	// 칸 효과 태그별 목록
	TMap<FGameplayTag, TArray<FIntPoint>> GetTileEffectTiles() const;

	// 유닛의 좌표를 즉시 이동시킨다. 내부적으로 SetUnitAt, ClearUnitAt를 호출한다.
	UFUNCTION(BlueprintCallable, Category = "Grid")
	void MoveUnitAt(const FIntPoint& ToCoord, AUnit* Unit);

	// 유닛을 경로를 따라 이동시키고, 이동중에 트리거가 발생할 경우, 트리거를 실행하고 결과를 반환한다.
	UFUNCTION(BlueprintCallable, Category = "Grid")
	TArray<FMoveStep> MoveUnitAlongPath(AUnit* Unit, const TArray<FIntPoint>& Path);

	// 이동 구간을 반응보다 먼저 발행한다. 반환값은 실제로 걸은 칸 수다.
	int32 S_WalkPath(AUnit* Unit, const TArray<FIntPoint>& Path, TFunctionRef<void()> SpendPoint,
		TFunctionRef<void(const FMoveStep&)> Emit);

	// 전투 중 등록. 실패하거나 초기 점유 통보로 바로 소진하면 0을 반환한다.
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Grid Trigger")
	int64 S_RegisterGridTrigger(UGridTriggerDataAsset* Definition, const TArray<FIntPoint>& Coordinates,
		AActor* Receiver, AUnit* Source);

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Grid Trigger")
	bool S_RemoveGridTrigger(int64 Handle);

	// 특정 좌표에 트리거를 하나 추가한다. 이미 같은 트리거가 있으면 무시
	UFUNCTION(BlueprintCallable, Category = "Grid")
	void AddTileTrigger(const FIntPoint& Coord, TScriptInterface<ITileTrigger> Trigger);

	// 특정 좌표에서 특정 트리거를 하나 제거한다.
	UFUNCTION(BlueprintCallable, Category = "Grid")
	void RemoveTileTrigger(const FIntPoint& Coord, TScriptInterface<ITileTrigger> Trigger);

	// 특정 좌표에서 MaxRange만큼 이동 가능한 좌표들을 반환한다.
	UFUNCTION(BlueprintCallable, Category = "Grid")
	FGridReachability GetReachableTiles(const FIntPoint& Start, int32 MaxRange) const;

	// A* 알고리즘을 이용하여, Start에서 Destination까지의 경로를 반환한다. Tie-breaker는 목적지 방향으로의 직선 이탈 정도를 고려한다. MaxRange를 초과하면 빈 배열 반환
	UFUNCTION(BlueprintCallable, Category = "Grid")
	TArray<FIntPoint> FindPath(const FIntPoint& Start, const FIntPoint& Destination, int32 MaxRange) const;

	UFUNCTION(BlueprintCallable, Category = "Grid")
	FVector GetTileWorldLocation(const FIntPoint& Coord) const;

	const TArray<FTile>& GetAllTiles() const
	{
		static const TArray<FTile> EmptyTiles;
		FTileGrid* Grid = GetTileGrid();
		return Grid ? Grid->Entries : EmptyTiles;
	}

	UFUNCTION(BlueprintCallable, Category = "Grid")
	FIntPoint WorldLocationToCoord(const FVector& WorldLocation) const;

	UFUNCTION()
	void HandleUnitDied(AUnit* Unit);

	// 특정 타입의 타일 좌표들을 반환한다.
	UFUNCTION(BlueprintCallable, Category = "Grid")
	TArray<FIntPoint> GetTilesOfType(ETileType Type) const;

	UFUNCTION(BlueprintCallable, Category = "Grid")
	float GetTileSize() const;

	// 장애물 타일 좌표들을 반환한다. (ETileType::Normal이 아닌 타일)
	UFUNCTION(BlueprintCallable, Category = "Grid")
	TArray<FIntPoint> GetObstacleTiles() const;

private:
	UFUNCTION()
	void HandleGridRoundEnd(int32 Round);

	UFUNCTION()
	void HandleGridCombatEnd(ECombatResult Result);

	bool CanRunTriggers() const;
	void RecordOccupant(const FIntPoint& Coord);
	void FlushOccupancyChanges();
	void DispatchTriggers(const TArray<int64>& Handles, EGridTriggerEvent Event, AUnit* Unit,
		FIntPoint From, FIntPoint To, TFunctionRef<void()> BeforeAction);

	// 스테이지 서브레벨이 빠질 때 그 레벨의 트리거를 지운다. 등록은 트리거 BP의 BeginPlay가 하고 해제하는 곳이 없다.
	// LoadGrid에서 비우면 안 된다: 새 스테이지 트리거가 LoadGrid보다 먼저 등록된다 (레벨 표시 → AssembleCommon → AssembleCombat)
	void HandlePreLevelRemovedFromWorld(ULevel* Level, UWorld* World);

	FTileGrid* GetTileGrid() const;
	class UGridStateComponent* GetGridStateComponent() const;

	// ======================================== PROPERTIES ========================================
protected:
	UPROPERTY()
	TMap<FIntPoint, FTileTriggerList> TriggerListByCoord;

private:
	FDelegateHandle PreLevelRemovedHandle;

	UPROPERTY()
	FGridTriggerRegistry GridTriggers;

	int32 GridStageSerial = INDEX_NONE;
	TMap<FIntPoint, TWeakObjectPtr<AActor>> OriginalOccupantByCoord;
	bool bWalking = false;
	bool bDispatching = false;
	TSet<int64> ActivatedThisMove;
	TArray<int64> PendingInitialChecks;
};

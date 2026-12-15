#pragma once

#include "CoreMinimal.h"
#include "Framework/SPGameMode.h"
#include "Types/SPGameFlowStructure.h"
#include "Grid/TileMapDataAsset.h"
#include "StageGameMode.generated.h"

class UStageDataAsset;
class UCombatStageDataAsset;
class UGridManager;
class AUnit;
class UFloorDataAsset;
class ASPPlayerController;
enum class ECombatResult : uint8;
class AGridObstacle;
class UObstacleDataAsset;

UCLASS()
class SYNCHROPOST_API AStageGameMode : public ASPGameMode
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	// 스트리밍으로 새 스테이지가 로드된 직후 RunProgressComponent이 호출함
	UFUNCTION(BlueprintCallable, Category = "Stage")
	void AssembleCurrentStage();

protected:
	virtual void PostLogin(APlayerController* NewPlayer) override;

private:
	// 테스트 층으로 런을 시작한다. 시작 노드·자동 준비·첫 전투 승리·시작 명령은 USPTestSettings(개인 설정)를 따른다
	void StartTestRun();

	// 시작 시나리오의 "첫 전투 바로 승리". 첫 Combat 단계에서 한 번만 돌고 바인딩을 푼다
	UFUNCTION()
	void HandleRunPhaseChangedForTest(ERunPhase NewPhase);

	// 플레이어가 접속하면 파티를 스폰하고, 플레이어의 UnitSlotComponent에 연결
	void SpawnPartyForRun();

	// 프롭, 엔티티, 출구 등 공통적인 스테이지 구성 요소를 배치
	void AssembleCommon(const UStageDataAsset* StageData, ULevel* StageLevel);
	// 전투 스테이지에만 해당하는 구성 요소를 배치
	void AssembleCombat(const FStageNode& Node, const UCombatStageDataAsset* CombatStageData, ULevel* StageLevel);

	void SpawnProps(const UStageDataAsset* StageData, ULevel* StageLevel);
	void SpawnEntities(const UStageDataAsset* StageData, ULevel* StageLevel);
	void SpawnExits(const UStageDataAsset* StageData, ULevel* StageLevel);
	TArray<AUnit*> SpawnEnemies(UGridManager* GridManager, const TArray<FEnemySpawnInfo>& Composition, ULevel* StageLevel);
	void SpawnObstacles(UGridManager* GridManager, const TArray<FObstacleSpawnInfo>& ObstacleInfos, ULevel* StageLevel);

	TArray<AUnit*> PlaceAllyUnits(UGridManager* GridManager);

	UFUNCTION()
	void HandleCombatEnd(ECombatResult Result);

	// ======================================== PROPERTIES ========================================
protected:
	UPROPERTY(EditAnywhere, Category = "Test")
	TObjectPtr<UFloorDataAsset> TestFloorDataAsset;
};

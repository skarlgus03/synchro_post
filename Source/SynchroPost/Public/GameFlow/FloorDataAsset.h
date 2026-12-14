
#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Types/SPGameFlowStructure.h"
#include "FloorDataAsset.generated.h"

class USpawnTableDataAsset;
class UBossSpawnTableDataAsset;
class UCombatStageDataAsset;
class URestStageDataAsset;
class UShopStageDataAsset;
class UUpgradeStageDataAsset;
class UDraftStageDataAsset;
class UEventStageDataAsset;
class URewardTableDataAsset;

UCLASS()
class SYNCHROPOST_API UFloorDataAsset : public UPrimaryDataAsset
{
	GENERATED_BODY()

	// ======================================== PROPERTIES ========================================
public:
	// 노드 그래프 생성 규칙
	UPROPERTY(EditAnywhere, Category = "Generation")
	FFloorGenerationConfig GenerationConfig;
	

	// 몬스터 스폰 테이블 풀

	UPROPERTY(EditAnywhere, Category = "Floor|SpawnTable")
	TArray<TObjectPtr<USpawnTableDataAsset>> NormalPool;

	UPROPERTY(EditAnywhere, Category = "Floor|SpawnTable")
	TArray<TObjectPtr<USpawnTableDataAsset>> ElitePool;
	
	UPROPERTY(EditAnywhere, Category = "Floor|SpawnTable")
	TArray<TObjectPtr<UBossSpawnTableDataAsset>> BossPool;


	// 스테이지 데이터 에셋 풀

	UPROPERTY(EditAnywhere, Category = "Floor|Stage")
	TArray<TObjectPtr<UCombatStageDataAsset>> CombatArenaPool;

	UPROPERTY(EditAnywhere, Category = "Floor|Stage")
	TArray<TObjectPtr<URestStageDataAsset>>	RestStagePool;

	UPROPERTY(EditAnywhere, Category = "Floor|Stage")
	TArray<TObjectPtr<UShopStageDataAsset>>	ShopStagePool;

	UPROPERTY(EditAnywhere, Category = "Floor|Stage")
	TArray<TObjectPtr<UUpgradeStageDataAsset>> UpgradeStagePool;

	UPROPERTY(EditAnywhere, Category = "Floor|Stage")
	TArray<TObjectPtr<UDraftStageDataAsset>> DraftStagePool;

	UPROPERTY(EditAnywhere, Category = "Floor|Stage")
	TArray<TObjectPtr<UEventStageDataAsset>> EventStagePool;


	// 전투 보상 목록 (결정 0030). 비어 있으면 그 전투는 보상 없이 바로 투표로 간다

	UPROPERTY(EditAnywhere, Category = "Floor|Reward")
	TObjectPtr<URewardTableDataAsset> CombatRewardTable;

	UPROPERTY(EditAnywhere, Category = "Floor|Reward")
	TObjectPtr<URewardTableDataAsset> EliteRewardTable;
};

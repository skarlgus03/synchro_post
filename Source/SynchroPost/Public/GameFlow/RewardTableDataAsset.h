#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "RewardTableDataAsset.generated.h"

class UItemDataAsset;

/**
 * 전투 보상 목록 (결정 0030). 승리하면 서버가 여기서 아이템을 뽑아 하나씩 공개한다.
 * 새 장비는 아이템 DA를 만들어 ItemPool에 넣기만 하면 보상으로 나온다.
 */
UCLASS()
class SYNCHROPOST_API URewardTableDataAsset : public UPrimaryDataAsset
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	// 개수를 [Min, Max]에서 뽑고, 풀에서 하나씩 무작위로 뽑는다 (같은 아이템이 또 나올 수 있다). 서버에서만 부른다
	TArray<UItemDataAsset*> RollRewardItems() const;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif

	// ======================================== PROPERTIES ========================================
public:
	// 나올 수 있는 아이템. 같은 확률로 뽑는다 (드롭 비율은 밸런스 조정 때)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reward")
	TArray<TObjectPtr<UItemDataAsset>> ItemPool;

	// 한 번에 나오는 아이템 수의 최소
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reward", meta = (ClampMin = "0"))
	int32 MinRewardCount = 1;

	// 한 번에 나오는 아이템 수의 최대
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reward", meta = (ClampMin = "0"))
	int32 MaxRewardCount = 2;
};

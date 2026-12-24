
#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "UnitResistanceDataAsset.generated.h"


UCLASS()
class SYNCHROPOST_API UUnitResistanceDataAsset : public UPrimaryDataAsset
{
	GENERATED_BODY()

	// ======================================== PROPERTIES ========================================
public:
	// 태그별 저항, 0.1% 단위 (200 = 20%, 1000 = 면역, 음수 = 약점)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stats")
	TMap<FGameplayTag, int32> ResistanceMap;
};

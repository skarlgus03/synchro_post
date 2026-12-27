#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "GameFramework/Actor.h"
#include "StructUtils/InstancedStruct.h"

#include "FancyDetailsExportTestTypes.generated.h"

UCLASS(EditInlineNew, DefaultToInstanced, Hidden)
class UFancyExportTestSubEffect : public UObject
{
	GENERATED_BODY()

public:
	/** 효과 이름 (테스트 주석). */
	UPROPERTY(EditAnywhere, Category = "Effect")
	FName EffectName = NAME_None;

	UPROPERTY(EditAnywhere, Category = "Effect", meta = (ClampMin = "0", ClampMax = "999", Units = "Percent"))
	int32 Power = 100;

	UPROPERTY(EditAnywhere, Category = "Effect|Visual")
	TSoftObjectPtr<UTexture2D> SubIcon;
};

USTRUCT()
struct FFancyExportTestInnerStruct
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Inner", meta = (DisplayName = "Custom Label"))
	FString Label;

	UPROPERTY(EditAnywhere, Category = "Inner", meta = (EditCondition = "bEnableBonus", EditConditionHides))
	int32 BonusValue = 0;

	UPROPERTY(EditAnywhere, Category = "Inner")
	bool bEnableBonus = false;
};

UCLASS(Hidden)
class UFancyExportTestDataAsset : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Wrapper", meta = (ShowOnlyInnerProperties))
	FFancyExportTestInnerStruct Wrapper;

	UPROPERTY(EditAnywhere, Category = "Visual", meta = (FancyPreview))
	TSoftObjectPtr<UTexture2D> MainIcon;

	UPROPERTY(EditAnywhere, Category = "Visual")
	TSoftObjectPtr<UStaticMesh> PreviewMesh;

	UPROPERTY(EditAnywhere, Category = "Visual")
	TSoftClassPtr<AActor> PreviewActorClass;

	UPROPERTY(VisibleAnywhere, Category = "ReadOnly")
	TSoftObjectPtr<UTexture2D> ReadOnlyIcon;

	UPROPERTY(EditAnywhere, Category = "Unsupported")
	TWeakObjectPtr<UTexture2D> WeakIcon;

	UPROPERTY(EditAnywhere, Category = "Secret", meta = (FancyHide))
	int32 HiddenCode = 42;

	UPROPERTY(EditAnywhere, Category = "Fixed")
	int32 FixedValues[3] = { 1, 2, 3 };

	UPROPERTY(EditAnywhere, Instanced, Category = "Effects")
	TArray<TObjectPtr<UFancyExportTestSubEffect>> Effects;

	UPROPERTY(EditAnywhere, Category = "Maps")
	TMap<FString, TSoftObjectPtr<UTexture2D>> IconByKey;

	UPROPERTY(EditAnywhere, Category = "Advanced")
	FInstancedStruct DynamicPayload;
};

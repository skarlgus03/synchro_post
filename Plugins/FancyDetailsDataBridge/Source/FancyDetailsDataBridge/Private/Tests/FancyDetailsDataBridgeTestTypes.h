#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Engine/Texture2D.h"

#include "FancyDetailsDataBridgeTestTypes.generated.h"

UENUM()
enum class EFancyBridgeTestKeyEnum : uint8
{
	Alpha,
	Beta,
};

USTRUCT()
struct FFancyBridgeTestWrappedStruct
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Wrapped")
	TSoftObjectPtr<UTexture2D> WrappedIcon;
};

UCLASS(EditInlineNew, DefaultToInstanced, Hidden)
class UFancyBridgeTestSubObject : public UObject
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Sub")
	FString Label;

	UPROPERTY(EditAnywhere, Category = "Sub")
	TSoftObjectPtr<UTexture2D> SubIcon;
};

UCLASS(Hidden)
class UFancyBridgeTestDataAsset : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "General")
	FString Title = TEXT("Default");

	UPROPERTY(EditAnywhere, Category = "General")
	int32 Power = 10;

	UPROPERTY(EditAnywhere, Category = "Wrapper", meta = (ShowOnlyInnerProperties))
	FFancyBridgeTestWrappedStruct Wrapped;

	UPROPERTY(EditAnywhere, Category = "Fixed")
	TSoftObjectPtr<UTexture2D> FixedIcons[2];

	UPROPERTY(EditAnywhere, Instanced, Category = "Effects")
	TArray<TObjectPtr<UFancyBridgeTestSubObject>> Effects;

	UPROPERTY(EditAnywhere, Category = "Visual")
	TMap<FString, TSoftObjectPtr<UTexture2D>> IconByKey;

	UPROPERTY(EditAnywhere, Category = "Visual")
	TMap<EFancyBridgeTestKeyEnum, TSoftObjectPtr<UTexture2D>> IconByEnum;

	UPROPERTY(EditAnywhere, Category = "Visual")
	TMap<int32, TSoftObjectPtr<UTexture2D>> IconByInt;

	UPROPERTY(EditAnywhere, Category = "Visual")
	TMap<TSoftObjectPtr<UTexture2D>, TSoftObjectPtr<UTexture2D>> IconBySoftKey;

	UPROPERTY(EditAnywhere, Category = "Visual")
	TSet<TSoftObjectPtr<UTexture2D>> IconSet;
};

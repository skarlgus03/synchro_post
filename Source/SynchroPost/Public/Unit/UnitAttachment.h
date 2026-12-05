#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "UnitAttachment.generated.h"

class AUnit;
class UMeshComponent;
class USkeletalMesh;
class UStaticMesh;

UCLASS(Abstract, EditInlineNew, DefaultToInstanced, BlueprintType)
class SYNCHROPOST_API UUnitAttachment : public UObject
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	UMeshComponent* CreateAttachedComponent(AUnit* Owner) const;

protected:
	virtual UMeshComponent* NewMeshComponent(AUnit* Owner) const;

	// ======================================== PROPERTIES ========================================
protected:
	UPROPERTY(EditAnywhere)
	FName AttachSocketName;

	UPROPERTY(EditAnywhere)
	FTransform RelativeTransform;
};

UCLASS(BlueprintType, EditInlineNew, DefaultToInstanced)
class SYNCHROPOST_API USkeletalMeshAttachment : public UUnitAttachment
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
protected:
	virtual UMeshComponent* NewMeshComponent(AUnit* Owner) const override;

	// ======================================== PROPERTIES ========================================
protected:
	UPROPERTY(EditAnywhere)
	TSoftObjectPtr<USkeletalMesh> SkeletalMesh;
};

UCLASS(BlueprintType, EditInlineNew, DefaultToInstanced)
class SYNCHROPOST_API UStaticMeshAttachment : public UUnitAttachment
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
protected:
	virtual UMeshComponent* NewMeshComponent(AUnit* Owner) const override;

	// ======================================== PROPERTIES ========================================
protected:
	UPROPERTY(EditAnywhere)
	TSoftObjectPtr<UStaticMesh> StaticMesh;
};

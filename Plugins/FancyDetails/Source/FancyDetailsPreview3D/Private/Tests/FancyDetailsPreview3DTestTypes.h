#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DataAsset.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "FXSystemAsset.h"
#include "GameFramework/Actor.h"

#include "FancyDetailsPreview3DTestTypes.generated.h"

UCLASS(Transient, HideDropdown)
class AFancyTestPreviewActor : public AActor
{
	GENERATED_BODY()

public:
	AFancyTestPreviewActor()
	{
		MeshComp = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PreviewMeshComp"));
		RootComponent = MeshComp;
	}

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> MeshComp = nullptr;
};

UCLASS(Abstract, Transient, HideDropdown)
class AFancyTestAbstractActor : public AActor
{
	GENERATED_BODY()
};

USTRUCT()
struct FFancyTest3DEntry
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Entry")
	FString DisplayName = TEXT("3DEntry");

	UPROPERTY(EditAnywhere, Category = "Entry")
	TObjectPtr<UStaticMesh> EntryMesh = nullptr;

	UPROPERTY(EditAnywhere, Category = "Entry")
	TSoftClassPtr<AActor> EntryActorClass;

	UPROPERTY(EditAnywhere, Category = "Entry")
	TObjectPtr<UAnimSequence> EntryAnim = nullptr;
};

/**
 * 3D Auto-Preview 자동 감지(StaticMesh/SkeletalMesh/AnimMontage/ActorClass/SoftClass/FancyHide) 및
 * Master-Detail 선택 연동 검증용 DA.
 */
UCLASS(Transient, HideDropdown)
class UFancyTestPreview3DAsset : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Model")
	TObjectPtr<UStaticMesh> SecondaryMesh = nullptr;

	UPROPERTY(EditAnywhere, Category = "Model", meta = (FancyPreview))
	TObjectPtr<UStaticMesh> PrimaryMesh = nullptr;

	UPROPERTY(EditAnywhere, Category = "Model")
	TObjectPtr<USkeletalMesh> CharacterMesh = nullptr;

	UPROPERTY(EditAnywhere, Category = "Anim")
	TObjectPtr<UAnimMontage> AttackMontage = nullptr;

	UPROPERTY(EditAnywhere, Category = "Actor")
	TSubclassOf<AActor> SpawnActorClass;

	UPROPERTY(EditAnywhere, Category = "Actor")
	TSoftClassPtr<AActor> SoftActorClass;

	UPROPERTY(EditAnywhere, Category = "Model", meta = (FancyHide))
	TObjectPtr<UStaticMesh> HiddenMesh = nullptr;

	UPROPERTY(EditAnywhere, Category = "Entries", meta = (FancyMasterTitle = "DisplayName"))
	TArray<FFancyTest3DEntry> Entries;
};

/**
 * 3D TSoftObjectPtr 온디맨드 로드 + 지연 Viewport 생성 검증용 DA.
 */
UCLASS(Transient, HideDropdown)
class UFancyTestSoft3DAsset : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Soft3D", meta = (FancyPreview))
	TSoftObjectPtr<UStaticMesh> FirstSoftMesh;

	UPROPERTY(EditAnywhere, Category = "Soft3D")
	TSoftObjectPtr<UStaticMesh> SecondSoftMesh;
};

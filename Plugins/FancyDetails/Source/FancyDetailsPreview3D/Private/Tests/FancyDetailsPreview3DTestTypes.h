#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DataAsset.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "FXSystemAsset.h"
#include "FXSystemComponent.h"
#include "GameFramework/Actor.h"

#include "FancyDetailsPreview3DTestTypes.generated.h"

UCLASS(Transient, HideDropdown)
class UFancyTestStrayFXComponent : public UFXSystemComponent
{
	GENERATED_BODY()
};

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

USTRUCT()
struct FFancyTestNestedVisualStruct
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Visual")
	TObjectPtr<UStaticMesh> NestedMesh = nullptr;

	UPROPERTY(EditAnywhere, Category = "Visual")
	TObjectPtr<UTexture2D> NestedIcon = nullptr;
};

/**
 * 부모 구조체 경로("Visual") hiddenProperties 지정 시 하위 2D/3D 프리뷰 제외 회귀 검증용 DA.
 */
UCLASS(Transient, HideDropdown)
class UFancyTestHiddenNestedAsset : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Visual")
	FFancyTestNestedVisualStruct Visual;

	UPROPERTY(EditAnywhere, Category = "Other")
	TObjectPtr<UStaticMesh> RootMesh = nullptr;
};

/**
 * 스켈레톤이 다른 SkeletalMesh와 AnimSequence 공존 시 잘못된 짝 메시 매칭 차단 검증용 DA.
 */
UCLASS(Transient, HideDropdown)
class UFancyTestSkeletonMismatchAsset : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Anim", meta = (FancyPreview))
	TObjectPtr<UAnimSequence> CharacterAnim = nullptr;

	UPROPERTY(EditAnywhere, Category = "Weapon")
	TObjectPtr<USkeletalMesh> WeaponMesh = nullptr;
};

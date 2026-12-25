#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Misc/DataValidation.h"
#include "StructUtils/InstancedStruct.h"
#include "Styling/SlateBrush.h"

#include "FancyDetailsTestTypes.generated.h"

class UMaterialInterface;
class UStaticMesh;
class UTexture2D;

UENUM()
enum class EFancyTestKeyEnum : uint8
{
	Alpha,
	Beta,
	Gamma,
};

USTRUCT()
struct FFancyTestPayload
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Payload")
	FString Note = TEXT("DefaultPayload");

	UPROPERTY(EditAnywhere, Category = "Payload")
	int32 Weight = 10;
};

UCLASS(EditInlineNew, DefaultToInstanced, Transient, HideDropdown)
class UFancyTestSubObject : public UObject
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "SubObject")
	FName TagName = NAME_None;

	UPROPERTY(EditAnywhere, Category = "SubObject")
	float Multiplier = 1.0f;
};

USTRUCT()
struct FFancyTestEntry
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Basic")
	FString DisplayName = TEXT("Entry");

	UPROPERTY(EditAnywhere, Category = "Basic")
	int32 Power = 0;

	UPROPERTY(EditAnywhere, Category = "Condition")
	bool bEnableBonus = false;

	UPROPERTY(EditAnywhere, Category = "Condition", meta = (EditCondition = "bEnableBonus", EditConditionHides))
	float BonusScale = 1.5f;

	UPROPERTY(EditAnywhere, Category = "Advanced")
	FInstancedStruct ExtraPayload;

	UPROPERTY(EditAnywhere, Instanced, Category = "Advanced")
	TObjectPtr<UFancyTestSubObject> SubObject = nullptr;
};

USTRUCT()
struct FFancyTestInnerWrapper
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Entries", meta = (TitleProperty = "{DisplayName}"))
	TArray<FFancyTestEntry> Entries;

	UPROPERTY(EditAnywhere, Category = "InlineOnly", meta = (FancyInline))
	TArray<FFancyTestEntry> InlineEntries;

	UPROPERTY(EditAnywhere, Category = "InlineOnly")
	TArray<FVector> Points;
};

USTRUCT()
struct FFancyTestOuterWrapper
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Outer", meta = (ShowOnlyInnerProperties))
	FFancyTestInnerWrapper Inner;
};

UCLASS(Transient, HideDropdown)
class UFancyTestWrapperAsset : public UDataAsset
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	virtual void PostEditChangeChainProperty(FPropertyChangedChainEvent& PropertyChangedEvent) override
	{
		Super::PostEditChangeChainProperty(PropertyChangedEvent);
		++PostEditChangeChainCallCount;
	}

	// ======================================== PROPERTIES ========================================
public:
	UPROPERTY(EditAnywhere, Category = "Root", meta = (ShowOnlyInnerProperties))
	FFancyTestOuterWrapper Wrapper;

	UPROPERTY(EditAnywhere, Category = "General")
	FString AssetSummary = TEXT("WrapperTest");

	int32 PostEditChangeChainCallCount = 0;
};

UCLASS(Transient, HideDropdown)
class UFancyTestMapAsset : public UDataAsset
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	virtual void PostEditChangeChainProperty(FPropertyChangedChainEvent& PropertyChangedEvent) override
	{
		Super::PostEditChangeChainProperty(PropertyChangedEvent);
		++PostEditChangeChainCallCount;
	}

	// ======================================== PROPERTIES ========================================
public:
	UPROPERTY(EditAnywhere, Category = "MapData")
	TMap<FName, FFancyTestEntry> EntryById;

	UPROPERTY(EditAnywhere, Category = "Forced", meta = (FancyMasterDetail))
	TArray<FName> ForcedNameList;

	UPROPERTY(EditAnywhere, Category = "MapInt")
	TMap<int32, FFancyTestEntry> EntryByInt;

	UPROPERTY(EditAnywhere, Category = "MapEnum")
	TMap<EFancyTestKeyEnum, FFancyTestEntry> EntryByEnum;

	int32 PostEditChangeChainCallCount = 0;
};

UCLASS(Transient, HideDropdown)
class UFancyTestLargeAsset : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Large", meta = (FancyMasterTitle = "DisplayName"))
	TArray<FFancyTestEntry> LargeEntries;
};

UCLASS(Blueprintable, Transient, HideDropdown, meta = (FancyShowBrowser))
class UFancyTestRichAsset : public UPrimaryDataAsset
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override
	{
		EDataValidationResult Result = EDataValidationResult::Valid;
		if (BaseDamage <= 0)
		{
			Context.AddError(FText::FromString(TEXT("BaseDamage must be greater than 0.")));
			Result = EDataValidationResult::Invalid;
		}
		if (SoundVolume > 1.0f)
		{
			Context.AddWarning(FText::FromString(TEXT("SoundVolume exceeds 1.0.")));
		}
		return Result;
	}

	UFUNCTION(CallInEditor, Category = "Tools")
	void FixDefaultValues()
	{
		BaseDamage = 25;
		SoundVolume = 0.8f;
		++ActionCallCount;
	}

	// ======================================== PROPERTIES ========================================
public:
	UPROPERTY(EditAnywhere, Category = "Stats")
	int32 BaseDamage = 0;

	UPROPERTY(EditAnywhere, Category = "Visual")
	FLinearColor TintColor = FLinearColor::White;

	UPROPERTY(EditAnywhere, Category = "Audio")
	float SoundVolume = 1.5f;

	UPROPERTY(EditAnywhere, Category = "Misc", meta = (FancyTab = "CustomTab"))
	FString SpecialNote = TEXT("Hello");

	UPROPERTY(EditAnywhere, Category = "Entries")
	TArray<FFancyTestEntry> BlueprintEntries;

	int32 ActionCallCount = 0;
};

UCLASS(Transient, HideDropdown)
class UFancyTestPlainObject : public UObject
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Entries")
	TArray<FFancyTestEntry> Items;

	UPROPERTY(EditAnywhere, Category = "Basic")
	FString Label = TEXT("PlainUObject");
};

UCLASS(EditInlineNew, DefaultToInstanced, Transient, HideDropdown, meta = (DisplayName = "Test Step"))
class UFancyTestStepObject : public UObject
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Step")
	float Duration = 0.5f;
};

UCLASS(EditInlineNew, DefaultToInstanced, Transient, HideDropdown)
class UFancyTestPresentationObject : public UObject
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Instanced, Category = "Presentation")
	TArray<TObjectPtr<UFancyTestStepObject>> Steps;
};

/**
 * 실제 USkillDataAsset 패턴(Instanced UObject 배열 + 단일 Instanced UObject 내부 배열 + Skill|* 계층 카테고리) 검증용 DA.
 */
UCLASS(Transient, HideDropdown)
class UFancyTestSkillLikeAsset : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Skill|Data")
	FString SkillName = TEXT("FireSlash");

	UPROPERTY(EditAnywhere, Category = "Skill|Data")
	int32 Cooldown = 1;

	UPROPERTY(EditAnywhere, Instanced, Category = "Skill|Effect")
	TArray<TObjectPtr<UFancyTestSubObject>> Effects;

	UPROPERTY(EditAnywhere, Instanced, Category = "Skill|Presentation")
	TObjectPtr<UFancyTestPresentationObject> Presentation = nullptr;
};

/**
 * 읽기 전용(VisibleAnywhere / CPF_EditConst) 및 크기 고정(EditFixedSize) 컨테이너 보호 회귀 테스트용 DA.
 */
UCLASS(Transient, HideDropdown)
class UFancyTestConstrainedAsset : public UDataAsset
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	virtual void PostEditChangeChainProperty(FPropertyChangedChainEvent& PropertyChangedEvent) override
	{
		Super::PostEditChangeChainProperty(PropertyChangedEvent);
		++PostEditChangeChainCallCount;
	}

	// ======================================== PROPERTIES ========================================
public:
	UPROPERTY(VisibleAnywhere, Category = "ReadOnly")
	TMap<FName, FFancyTestEntry> ReadOnlyMap;

	UPROPERTY(VisibleAnywhere, Category = "ReadOnly")
	TArray<FFancyTestEntry> ReadOnlyArray;

	UPROPERTY(EditAnywhere, EditFixedSize, Category = "Fixed")
	TArray<FFancyTestEntry> FixedSizeArray;

	UPROPERTY(EditAnywhere, EditFixedSize, Category = "Fixed")
	TMap<FName, FFancyTestEntry> FixedSizeMap;

	int32 PostEditChangeChainCallCount = 0;
};

USTRUCT()
struct FFancyTestPreviewItem
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Preview")
	FString DisplayName = TEXT("VisualEntry");

	UPROPERTY(EditAnywhere, Category = "Preview")
	TObjectPtr<UTexture2D> ItemIcon = nullptr;

	UPROPERTY(EditAnywhere, Category = "Preview")
	TSoftObjectPtr<UTexture2D> SoftBanner;
};

/**
 * 2D Auto-Preview 자동 감지, FancyPreview 우선순위, 갤러리 모드, Master-Detail 선택 연동 검증용 DA.
 */
UCLASS(Transient, HideDropdown)
class UFancyTestPreview2DAsset : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Visual")
	TObjectPtr<UTexture2D> SecondaryIcon = nullptr;

	UPROPERTY(EditAnywhere, Category = "Visual", meta = (FancyPreview))
	TObjectPtr<UTexture2D> PrimaryIcon = nullptr;

	UPROPERTY(EditAnywhere, Category = "Visual")
	TSoftObjectPtr<UMaterialInterface> SoftMaterial;

	UPROPERTY(EditAnywhere, Category = "Visual")
	FSlateBrush BadgeBrush;

	UPROPERTY(EditAnywhere, Category = "Entries", meta = (FancyMasterTitle = "DisplayName"))
	TArray<FFancyTestPreviewItem> VisualEntries;
};

/**
 * TSoftObjectPtr 온디맨드 로드(미로드 보장 → 선택·표시 시에만 로드) 검증용 DA.
 */
UCLASS(Transient, HideDropdown)
class UFancyTestSoftPreviewAsset : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "SoftVisual", meta = (FancyPreview))
	TSoftObjectPtr<UTexture2D> FirstSoftTex;

	UPROPERTY(EditAnywhere, Category = "SoftVisual")
	TSoftObjectPtr<UTexture2D> SecondSoftTex;
};

/**
 * 2D + 3D 프리뷰 공존 스위처 및 FancyPreview 우선 모드 선택 검증용 DA.
 */
UCLASS(Transient, HideDropdown)
class UFancyTestMixed2D3DAsset : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Visual")
	TObjectPtr<UTexture2D> IconTexture = nullptr;

	UPROPERTY(EditAnywhere, Category = "Visual", meta = (FancyPreview))
	TObjectPtr<UStaticMesh> PrimaryModel = nullptr;
};

/**
 * 3D 표시 중 2D + Soft 3D(FancyPreview 없음) 에셋으로 전환 시 비활성 3D Soft 미로드 회귀 검증용 DA.
 */
UCLASS(Transient, HideDropdown)
class UFancyTestMixed2DSoft3DAsset : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Visual")
	TObjectPtr<UTexture2D> IconTexture = nullptr;

	UPROPERTY(EditAnywhere, Category = "Visual")
	TSoftObjectPtr<UStaticMesh> SoftModel;
};

USTRUCT()
struct FFancyTestMixed2DSoft3DEntry
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Entry")
	FString DisplayName = TEXT("MixedEntry");

	UPROPERTY(EditAnywhere, Category = "Entry")
	TObjectPtr<UTexture2D> EntryIcon = nullptr;

	UPROPERTY(EditAnywhere, Category = "Entry")
	TSoftObjectPtr<UStaticMesh> EntrySoftMesh;
};

/**
 * 루트 프리뷰 0개 + 배열 항목에 2D + Soft 3D(FancyPreview 없음)가 공존할 때
 * 초기 열기 및 Master-Detail 항목 선택 전환에서 비활성 3D Soft 미로드 회귀 검증용 DA.
 */
UCLASS(Transient, HideDropdown)
class UFancyTestContainerMixed2DSoft3DAsset : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Entries", meta = (FancyMasterTitle = "DisplayName"))
	TArray<FFancyTestMixed2DSoft3DEntry> Entries;
};

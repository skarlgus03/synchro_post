#pragma once

#include "CoreMinimal.h"
#include "Styling/SlateBrush.h"

/**
 * Master-Detail로 승격된 컨테이너 종류.
 */
enum class EFancyContainerKind : uint8
{
	Array,
	Map,
};

/**
 * Auto-Preview 대상 리소스 종류.
 * 2D 리소스(Texture2D, Material, SlateBrush)와
 * 3D/Anim/VFX 리소스(StaticMesh, SkeletalMesh, AnimationAsset, ActorClass, NiagaraSystem)를 통합 표현한다.
 */
enum class EFancyPreviewResourceKind : uint8
{
	Texture2D,
	Material,
	SlateBrush,
	StaticMesh,
	SkeletalMesh,
	AnimationAsset,
	ActorClass,
	NiagaraSystem,
};

inline bool IsFancyPreview2DKind(EFancyPreviewResourceKind Kind)
{
	return Kind == EFancyPreviewResourceKind::Texture2D
		|| Kind == EFancyPreviewResourceKind::Material
		|| Kind == EFancyPreviewResourceKind::SlateBrush;
}

inline bool IsFancyPreview3DKind(EFancyPreviewResourceKind Kind)
{
	return Kind == EFancyPreviewResourceKind::StaticMesh
		|| Kind == EFancyPreviewResourceKind::SkeletalMesh
		|| Kind == EFancyPreviewResourceKind::AnimationAsset
		|| Kind == EFancyPreviewResourceKind::ActorClass
		|| Kind == EFancyPreviewResourceKind::NiagaraSystem;
}

/**
 * ShowOnlyInnerProperties 언랩을 거쳐 대상 프로퍼티에 도달하기 위한 체인 경로.
 * 예: WrapperStruct -> Entries
 */
struct FANCYDETAILSCORE_API FFancyPropertyChain
{
	TArray<FName> SegmentNames;

	bool IsValid() const
	{
		return SegmentNames.Num() > 0;
	}

	FString ToPathString() const;
	FName GetLeafName() const;
	static FFancyPropertyChain FromPathString(const FString& InPath);
};

/**
 * 자동 분석기가 수집한 Auto-Preview 리소스 필드 명세.
 */
struct FANCYDETAILSCORE_API FFancyPreviewFieldSpec
{
	FFancyPropertyChain PropertyChain;
	EFancyPreviewResourceKind ResourceKind = EFancyPreviewResourceKind::Texture2D;
	FText DisplayName;

	/** TSoftObjectPtr 기반 소프트 참조 여부 (온디맨드 로드 대상). */
	bool bIsSoftReference = false;

	/** FancyPreview / DAEditorPreview 메타로 최우선 기본 프리뷰 지정 여부. */
	bool bIsPrimary = false;

	/** 루트 객체가 아니라 현재 선택된 Master-Detail 컨테이너 항목에서 동적 추출된 필드인지 여부. */
	bool bFromSelectedContainerItem = false;
};

/**
 * 대상 객체(또는 선택된 Master-Detail 항목)에서 실제 값을 읽어낸 2D 프리뷰 항목 스냅샷.
 * TSoftObjectPtr는 이 단계에서 강제 로드하지 않고 이미 로드된 포인터(Get)와 SoftObjectPath만 보관한다.
 */
struct FANCYDETAILSCORE_API FFancyResolvedPreview2DItem
{
	FFancyPreviewFieldSpec Spec;
	TWeakObjectPtr<UObject> LoadedAsset;
	FSoftObjectPath SoftAssetPath;
	FSlateBrush InlineBrush;
	bool bHasReference = false;

	bool IsLoaded() const
	{
		if (Spec.ResourceKind == EFancyPreviewResourceKind::SlateBrush)
		{
			// FSlateBrush 기본 생성자는 DrawAs=Image이므로(SlateBrush.cpp:13) 실제 리소스 유무로 판정한다.
			return InlineBrush.GetResourceObject() != nullptr || InlineBrush.GetResourceName() != NAME_None;
		}
		return LoadedAsset.IsValid();
	}

	bool IsUnloadedSoftAsset() const
	{
		return Spec.bIsSoftReference && bHasReference && LoadedAsset.IsValid() == false && SoftAssetPath.IsNull() == false;
	}

	FString GetAssetDisplayName() const
	{
		if (UObject* Asset = LoadedAsset.Get())
		{
			return Asset->GetName();
		}
		if (SoftAssetPath.IsNull() == false)
		{
			return SoftAssetPath.GetAssetName();
		}
		if (Spec.ResourceKind == EFancyPreviewResourceKind::SlateBrush)
		{
			if (UObject* BrushRes = InlineBrush.GetResourceObject())
			{
				return BrushRes->GetName();
			}
		}
		return TEXT("(None)");
	}
};

/**
 * 대상 객체(또는 선택된 Master-Detail 항목)에서 실제 값을 읽어낸 3D/Anim/VFX 프리뷰 항목 스냅샷.
 * TSoftObjectPtr / TSoftClassPtr는 이 단계에서 강제 로드하지 않고 이미 로드된 포인터와 SoftObjectPath만 보관한다.
 */
struct FANCYDETAILSCORE_API FFancyResolvedPreview3DItem
{
	FFancyPreviewFieldSpec Spec;
	TWeakObjectPtr<UObject> LoadedAsset;
	TWeakObjectPtr<UClass> LoadedActorClass;
	FSoftObjectPath SoftAssetPath;
	bool bHasReference = false;

	bool IsLoaded() const
	{
		if (Spec.ResourceKind == EFancyPreviewResourceKind::ActorClass)
		{
			return LoadedActorClass.IsValid();
		}
		return LoadedAsset.IsValid();
	}

	bool IsUnloadedSoftAsset() const
	{
		return Spec.bIsSoftReference && bHasReference && IsLoaded() == false && SoftAssetPath.IsNull() == false;
	}

	UObject* GetPrimaryObject() const
	{
		if (Spec.ResourceKind == EFancyPreviewResourceKind::ActorClass)
		{
			return LoadedActorClass.Get();
		}
		return LoadedAsset.Get();
	}

	FString GetAssetDisplayName() const
	{
		if (Spec.ResourceKind == EFancyPreviewResourceKind::ActorClass)
		{
			if (UClass* Cls = LoadedActorClass.Get())
			{
				return Cls->GetName();
			}
		}
		else if (UObject* Asset = LoadedAsset.Get())
		{
			return Asset->GetName();
		}
		if (SoftAssetPath.IsNull() == false)
		{
			return SoftAssetPath.GetAssetName();
		}
		return TEXT("(None)");
	}

	FString GetKindDisplayName() const
	{
		switch (Spec.ResourceKind)
		{
		case EFancyPreviewResourceKind::StaticMesh:
			return TEXT("StaticMesh");
		case EFancyPreviewResourceKind::SkeletalMesh:
			return TEXT("SkeletalMesh");
		case EFancyPreviewResourceKind::AnimationAsset:
			return TEXT("Animation");
		case EFancyPreviewResourceKind::ActorClass:
			return TEXT("Actor");
		case EFancyPreviewResourceKind::NiagaraSystem:
			return TEXT("Niagara");
		default:
			return TEXT("3D");
		}
	}
};

/**
 * 자동 분석기가 Master-Detail 탭으로 분류한 컨테이너 명세.
 */
struct FANCYDETAILSCORE_API FFancyContainerSpec
{
	FFancyPropertyChain PropertyChain;
	EFancyContainerKind Kind = EFancyContainerKind::Array;
	FText DisplayName;
	FName CategoryName = NAME_None;

	/** Master 리스트 라벨로 우선 사용할 Struct 필드명 (FancyMasterTitle / TitleProperty). */
	FName TitlePropertyName = NAME_None;

	/** 값 타입이 구조체인지 여부 (우측 Detail 평탄화 분기용). */
	bool bValueIsStruct = false;

	/** 값 타입이 Instanced(EditInlineNew) UObject*인지 여부 (클래스 표시명 라벨 + 자동 펼침 분기용). */
	bool bValueIsInstancedObject = false;

	/** 프로퍼티 리네임 추적용 별칭 목록 (.fancystyle.json aliases). */
	TArray<FString> Aliases;
};

/**
 * 일반 스칼라/소형 프로퍼티들을 묶는 카테고리(또는 FancyTab 커스텀 그룹) 탭 명세.
 */
struct FANCYDETAILSCORE_API FFancyCategoryTabSpec
{
	FName TabName = NAME_None;
	FText DisplayName;

	/** 이 탭에 포함할 카테고리 이름 목록. */
	TArray<FName> IncludedCategories;

	/** FancyTab 메타로 명시적으로 배정된 프로퍼티 체인 경로 목록. */
	TArray<FString> ExplicitPropertyPaths;
};

/**
 * UFUNCTION(CallInEditor) 파라미터 없는 액션 함수 명세.
 */
struct FANCYDETAILSCORE_API FFancyActionFunctionSpec
{
	FName FunctionName = NAME_None;
	FText DisplayName;
	FText ToolTip;
};

/**
 * 자동 생성 탭 옆에 추가되는 커스텀 UMG Extra Tab 명세.
 * FancyDetailsCore의 UMG 비의존 원칙을 지키기 위해 위젯 클래스는 순수 경로 문자열로 보관한다.
 */
struct FANCYDETAILSCORE_API FFancyExtraTabSpec
{
	FName TabName = NAME_None;
	FText DisplayName;
	FString WidgetClassPath;
};

/**
 * C++ 모듈에서 특정 UClass에 등록하는 UMG UI 오버라이드 명세(FancyDetailsCore 순수 데이터).
 */
struct FANCYDETAILSCORE_API FFancyClassUIOverrideSpec
{
	FString PreviewWidgetClassPath;
	TArray<FFancyExtraTabSpec> ExtraTabs;
	FString FullOverrideWidgetClassPath;
};

/**
 * 분석기(FFancyPropertyAnalyzer)와 StyleSheet(.fancystyle.json)가 공유하는
 * 메모리 내 레이아웃 IR(중간 표현).
 */
struct FANCYDETAILSCORE_API FFancyLayoutModel
{
	int32 SchemaVersion = 1;
	TWeakObjectPtr<const UClass> TargetClass;
	FString TargetClassPath;

	/** Master-Detail 탭으로 승격된 컨테이너 목록. */
	TArray<FFancyContainerSpec> Containers;

	/** 자동 분할된 카테고리/커스텀 탭 목록 (일반 카테고리가 3개 이상이거나 FancyTab이 존재할 때 생성). */
	TArray<FFancyCategoryTabSpec> CategoryTabs;

	/** 일반 Details 영역에서 발견된 편집 가능 카테고리 목록(등장 순서 유지). */
	TArray<FName> GeneralCategories;

	/** CallInEditor 메타가 붙은 파라미터 없는 UFUNCTION 목록. */
	TArray<FFancyActionFunctionSpec> ActionFunctions;

	/** 자동 분석으로 발견된 2D 프리뷰 리소스 필드 목록 (FancyPreview 메타가 최상단 우선). */
	TArray<FFancyPreviewFieldSpec> Preview2DFields;

	/** 자동 분석으로 발견된 3D/Anim/VFX 프리뷰 리소스 필드 목록 (FancyPreview 메타가 최상단 우선). */
	TArray<FFancyPreviewFieldSpec> Preview3DFields;

	/** 에디터에서 숨김 처리된 프로퍼티 경로 목록 (FancyHide / .fancystyle.json). */
	TArray<FString> HiddenPropertyPaths;

	/** 오버레이(.fancystyle.json)로 Master-Detail 승격에서 제외된 컨테이너 경로 목록. */
	TArray<FString> DisabledContainerPaths;

	/** 좌측 동일 클래스 에셋 브라우저 기본 펼침 여부 (UCLASS FancyShowBrowser 또는 .fancystyle.json). */
	bool bShowAssetBrowser = false;

	/** 상단 IsDataValid 검증 배너 표시 여부. */
	bool bShowValidationBanner = true;

	/** 우측 프리뷰 패널 표시 여부 (실제 프리뷰 대상이 0개면 true여도 자동 숨김). */
	bool bShowPreviewPanel = true;

	/** IDetailsView 스타일 밀도 옵션 (true = Card 기본값, false = Classic). */
	bool bUseCardStyle = true;

	/** FancyDetails 창 전체 DPI 스케일 배율 (0.85 ~ 1.35, SDPIScaler 전용). */
	float UIScale = 1.0f;

	/** 기본 테마 프리셋 이름 (.fancytheme.json 또는 내장 프리셋). */
	FName ThemeName = FName(TEXT("DefaultDark"));

	/** Preview Slot Override용 UMG 위젯 클래스 경로 (IFancyPreviewWidget 구현 필수). */
	FString PreviewWidgetClassPath;

	/** 자동 탭 뒤에 추가할 커스텀 UMG Extra Tab 목록. */
	TArray<FFancyExtraTabSpec> ExtraTabs;

	/** Full Custom Override용 UMG 위젯 클래스 경로 (워크스페이스 전체 교체). */
	FString FullOverrideWidgetClassPath;

	bool HasContainers() const
	{
		return Containers.Num() > 0;
	}

	bool HasCategoryTabs() const
	{
		return CategoryTabs.Num() > 0;
	}

	bool HasPreview2DFields() const
	{
		return Preview2DFields.Num() > 0;
	}

	bool HasPreview3DFields() const
	{
		return Preview3DFields.Num() > 0;
	}

	bool HasAnyPreviewFields() const
	{
		return Preview2DFields.Num() > 0 || Preview3DFields.Num() > 0;
	}

	bool HasPreviewWidgetOverride() const
	{
		return PreviewWidgetClassPath.IsEmpty() == false;
	}

	bool HasExtraTabs() const
	{
		return ExtraTabs.Num() > 0;
	}

	bool HasFullOverrideWidget() const
	{
		return FullOverrideWidgetClassPath.IsEmpty() == false;
	}

	bool HasAnyPreviewSource() const
	{
		return HasAnyPreviewFields() || HasPreviewWidgetOverride();
	}
};

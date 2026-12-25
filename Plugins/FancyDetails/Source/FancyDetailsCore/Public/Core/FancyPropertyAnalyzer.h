#pragma once

#include "CoreMinimal.h"
#include "Core/FancyLayoutModel.h"

class FProperty;
class UStruct;

/**
 * UObject / UClass의 리플렉션을 분석해 메모리 내 레이아웃 IR(FFancyLayoutModel)을 생성한다.
 * UI 위젯을 직접 만들지 않고 순수 데이터 모델만 반환한다.
 */
class FANCYDETAILSCORE_API FFancyPropertyAnalyzer
{
	// ========================================= FUNCTIONS ========================================
public:
	static FFancyLayoutModel AnalyzeObject(const UObject* TargetObject);
	static FFancyLayoutModel AnalyzeClass(const UClass* TargetClass);

	/** 프로퍼티 체인 경로를 기준으로 RootStruct에서 실제 FProperty를 찾는다. */
	static const FProperty* FindPropertyByChain(const UStruct* RootStruct, const FFancyPropertyChain& Chain);

	/**
	 * 대상 객체와 현재 선택된 Master-Detail 항목(있는 경우)에서 2D 프리뷰 리소스 값들을 추출한다.
	 * TSoftObjectPtr는 강제 로드하지 않고 이미 로드된 포인터(Get)와 SoftObjectPath만 기록한다.
	 */
	static void ResolvePreview2DItems(
		const UObject* TargetObject,
		const FFancyLayoutModel& LayoutModel,
		FName SelectedContainerPath,
		int32 SelectedElementIndex,
		TArray<FFancyResolvedPreview2DItem>& OutItems);

	/**
	 * 대상 객체와 현재 선택된 Master-Detail 항목(있는 경우)에서 3D/Anim/VFX 프리뷰 리소스 값들을 추출한다.
	 * TSoftObjectPtr / TSoftClassPtr는 강제 로드하지 않고 이미 로드된 포인터와 SoftObjectPath만 기록한다.
	 */
	static void ResolvePreview3DItems(
		const UObject* TargetObject,
		const FFancyLayoutModel& LayoutModel,
		FName SelectedContainerPath,
		int32 SelectedElementIndex,
		TArray<FFancyResolvedPreview3DItem>& OutItems);

private:
	static void AnalyzeStructRecursive(
		const UStruct* CurrentStruct,
		const void* CurrentContainerPtr,
		bool bContainersOnly,
		TArray<FName>& InOutChain,
		TSet<const UStruct*>& InOutVisitedStructs,
		TMap<FName, TArray<FString>>& InOutCustomTabPaths,
		TArray<FString>& InOutRawCategoryPaths,
		FFancyLayoutModel& OutModel);

	static void CollectNestedPreview2DFields(
		const UStruct* CurrentStruct,
		TArray<FName>& InOutChain,
		TSet<const UStruct*>& InOutVisitedStructs,
		bool bFromSelectedItem,
		TArray<FFancyPreviewFieldSpec>& OutSpecs);

	static void CollectNestedPreview3DFields(
		const UStruct* CurrentStruct,
		TArray<FName>& InOutChain,
		TSet<const UStruct*>& InOutVisitedStructs,
		bool bFromSelectedItem,
		TArray<FFancyPreviewFieldSpec>& OutSpecs);

	static bool TryClassifyPreview2DProperty(
		const FProperty* Property,
		EFancyPreviewResourceKind& OutKind,
		bool& bOutIsSoftReference);

	static bool TryClassifyPreview3DProperty(
		const FProperty* Property,
		EFancyPreviewResourceKind& OutKind,
		bool& bOutIsSoftReference);

	static bool ResolveValuePtrByChain(
		const UStruct* RootStruct,
		const void* RootPtr,
		const FFancyPropertyChain& Chain,
		const FProperty*& OutProperty,
		const void*& OutContainerPtr);

	static bool ResolveSelectedContainerElement(
		const UObject* TargetObject,
		FName ContainerPath,
		int32 ElementIndex,
		const UStruct*& OutElementStruct,
		const void*& OutElementPtr);

	static bool BuildResolvedPreview2DItem(
		const UStruct* RootStruct,
		const void* RootPtr,
		const FFancyPreviewFieldSpec& Spec,
		FFancyResolvedPreview2DItem& OutItem);

	static bool BuildResolvedPreview3DItem(
		const UStruct* RootStruct,
		const void* RootPtr,
		const FFancyPreviewFieldSpec& Spec,
		FFancyResolvedPreview3DItem& OutItem);

	static void CollectCallInEditorFunctions(const UClass* TargetClass, FFancyLayoutModel& OutModel);
	static void BuildCategoryTabs(
		const TMap<FName, TArray<FString>>& CustomTabPaths,
		const TArray<FString>& RawCategoryPaths,
		FFancyLayoutModel& InOutModel);

	static bool ShouldUnwrapStructProperty(const FProperty* Property);
	static bool IsSingleInstancedObjectProperty(const FProperty* Property);
	static bool ShouldPromoteToMasterDetail(
		const FProperty* Property,
		EFancyContainerKind& OutKind,
		bool& bOutValueIsStruct,
		bool& bOutValueIsInstancedObject);
	static FName ResolveTitlePropertyName(const FProperty* ContainerProperty, const FProperty* ValueProperty);
};

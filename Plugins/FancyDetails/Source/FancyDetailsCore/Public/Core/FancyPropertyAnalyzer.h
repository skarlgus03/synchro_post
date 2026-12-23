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

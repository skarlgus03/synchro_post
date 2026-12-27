#pragma once

#include "CoreMinimal.h"
#include "Core/FancyLayoutModel.h"

class UClass;

/**
 * 메모리 내 레이아웃 IR(FFancyLayoutModel)과 .fancystyle.json 간의 직렬화·역직렬화 담당.
 * - 프로퍼티 리네임 대응: FCoreRedirects(Type_Property) → aliases → 누락 시 경고 + Graceful Fallback.
 * - 저장 경로 2단 레이어링: Config/FancyDetails/(팀 공용) → Saved/Config/FancyDetails/(개인 로컬 오버라이드).
 */
class FANCYDETAILSCORE_API FFancyStyleSheetSerializer
{
	// ========================================= FUNCTIONS ========================================
public:
	static constexpr int32 SupportedSchemaVersion = 1;

	static FString ExportToJsonString(const FFancyLayoutModel& Model);

	static bool ImportFromJsonString(
		const FString& JsonString,
		const UClass* TargetClass,
		const FFancyLayoutModel& FallbackModel,
		FFancyLayoutModel& OutModel,
		TArray<FString>& OutWarnings);

	static FString GetTeamStyleDirectory();
	static FString GetLocalOverrideStyleDirectory();
	static FString GetTeamStyleFilePath(const UClass* TargetClass);
	static FString GetLocalOverrideStyleFilePath(const UClass* TargetClass);

	static bool TryLoadStyleForClass(
		const UClass* TargetClass,
		const FFancyLayoutModel& FallbackModel,
		FFancyLayoutModel& OutModel,
		TArray<FString>& OutWarnings,
		bool bIncludeLocalOverrides = true);

	static bool SaveLocalOverrideStyle(const FFancyLayoutModel& Model, FString* OutSavedPath = nullptr);

private:
	static bool ResolvePropertyChainWithRedirects(
		const UClass* TargetClass,
		const FString& PrimaryPath,
		const TArray<FString>& Aliases,
		FFancyPropertyChain& OutResolvedChain,
		const FProperty*& OutProperty);
};

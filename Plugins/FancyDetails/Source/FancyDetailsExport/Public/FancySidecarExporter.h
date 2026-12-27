#pragma once

#include "CoreMinimal.h"
#include "FancyThumbnailExtractor.h"

class FJsonObject;
class UClass;
class UObject;

struct FANCYDETAILSEXPORT_API FFancySidecarExportOptions
{
	/** true면 프리뷰 대상 리소스의 2단계 썸네일 PNG를 함께 추출한다. */
	bool bExtractThumbnails = false;

	/** true면 types 테이블의 UClass 항목에 FFancyPropertyAnalyzer + StyleSheet 병합 레이아웃 요약을 포함한다. */
	bool bIncludeLayoutSummary = true;

	/** true면 에셋별 IsDataValid 결과를 포함한다 (고속 저장 훅 기본은 false). */
	bool bIncludeValidation = false;

	/** true면 사용된 클래스의 .fancystyle.json과 .fancytheme.json 번들을 출력 폴더에 함께 내보낸다. */
	bool bIncludeStyleAndThemeFiles = false;

	/** true면 Saved/Config/FancyDetails/ 개인 오버라이드 스타일도 병합한다 (CI/공유 Commandlet은 false 권장). */
	bool bIncludeLocalStyleOverrides = true;

	/** 썸네일·스타일·테마 출력 기준 폴더 (비어 있으면 출력 파일의 상위 폴더 사용). */
	FString OutputDirectory;

	FFancyThumbnailExtractOptions ThumbnailOptions;
};

struct FANCYDETAILSEXPORT_API FFancySidecarExportStats
{
	int32 ExportedAssetCount = 0;
	int32 UniqueTypeCount = 0;
	/** 신규로 추출(패키지/렌더)한 고유 썸네일 개수. */
	int32 ExtractedThumbnailCount = 0;
	/** 헤드리스 환경에서 내장 썸네일 미존재로 스킵한 고유 썸네일 개수. */
	int32 SkippedHeadlessThumbnailCount = 0;
	/** 사이드카 내 썸네일 필드 참조 총 개수(중복 참조 포함). */
	int32 ThumbnailReferenceCount = 0;
	double ElapsedMilliseconds = 0.0;
};

/**
 * 외부 정적 HTML 뷰어(Track 4b) 및 CI용 UI 메타·썸네일 사이드카(*.ui.json) Exporter.
 * DataBridge C++ 코드에 의존하지 않으며, 경로 표기 규칙(MakeKeySegment, [Index], $class)만 1:1 계약으로 맞춘다.
 */
class FANCYDETAILSEXPORT_API FFancySidecarExporter
{
	// ========================================= FUNCTIONS ========================================
public:
	static constexpr const TCHAR* FormatVersion = TEXT("fancydetails-ui/1");
	static constexpr int32 MaxInstancedDepth = 32;

	/**
	 * 대상 에셋 목록을 fancydetails-ui/1 JSON 객체로 생성한다.
	 * TSoftObjectPtr / TSoftClassPtr는 강제 로드하지 않고 경로만 수집한다.
	 */
	static TSharedPtr<FJsonObject> BuildSidecarJson(
		TConstArrayView<const UObject*> Assets,
		const FFancySidecarExportOptions& Options,
		FFancySidecarExportStats* OutStats = nullptr,
		bool* bOutAllBundleFilesWritten = nullptr);

	/** 대상 에셋 목록을 지정 경로에 UTF-8 JSON 파일(*.ui.json)로 기록한다. */
	static bool ExportAssetsToFile(
		TConstArrayView<const UObject*> Assets,
		const FString& OutputFilePath,
		const FFancySidecarExportOptions& Options,
		FFancySidecarExportStats* OutStats = nullptr);

	/** 대상 클래스들의 .fancystyle.json과 사용 가능한 .fancytheme.json 번들을 출력 디렉터리에 기록한다. */
	static bool ExportStylesAndThemesToDirectory(
		TConstArrayView<const UClass*> Classes,
		const FString& OutputDirectory,
		TArray<FString>* OutWrittenFiles = nullptr,
		bool bIncludeLocalStyleOverrides = true);

	/** DataBridge::MakeKeySegment와 동일한 경로 세그먼트 규칙 ('.', '[', ']' 포함 시 ["..."]). */
	static FString MakeKeySegment(const FString& Key);
	static FString JoinPath(const FString& BasePath, const FString& Segment);
	static FString JoinIndexPath(const FString& BasePath, int32 Index);

	/** "/Game/A/DA_X.DA_X" -> "/Game/A/DA_X" (대표 에셋 선호 표기). */
	static FString ToPreferredAssetPath(const FString& ObjectPath);

	/** 로컬 자동 Export 기본 디렉터리 (Saved/FancyDetailsExports). */
	static FString GetDefaultSavedExportDirectory();

	/** 단일 에셋의 로컬 자동 Export 기본 파일 경로 (Saved/FancyDetailsExports/.../*.ui.json). */
	static FString GetDefaultSavedSidecarPath(const UObject* Asset);
};

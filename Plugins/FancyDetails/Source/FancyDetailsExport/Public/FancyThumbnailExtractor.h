#pragma once

#include "CoreMinimal.h"
#include "UObject/SoftObjectPath.h"

class FObjectThumbnail;

enum class EFancyThumbnailExtractStatus : uint8
{
	NotExtracted,
	ExtractedFromPackage,
	Rendered,
	SkippedHeadless,
	Missing,
	Failed,
};

struct FANCYDETAILSEXPORT_API FFancyThumbnailExtractOptions
{
	/** 추출된 PNG를 저장할 절대 디렉터리 경로. */
	FString OutputDirectory;

	/** 사이드카 JSON의 file 필드에 기록할 상대 하위 폴더명 (예: "thumbnails"). */
	FString RelativeSubDir = TEXT("thumbnails");

	/** 1순위(패키지 내장 썸네일) 실패 시 에디터 GUI 환경에서 RenderThumbnail 폴백 허용 여부. */
	bool bAllowRenderFallback = true;

	/** RenderThumbnail 폴백 시 해상도. */
	int32 RenderSize = 256;

	/** 실제 PNG 파일을 디스크에 기록할지 여부 (false면 추출 가능 여부만 점검). */
	bool bWritePngToDisk = true;
};

struct FANCYDETAILSEXPORT_API FFancyThumbnailExtractResult
{
	FString AssetPath;
	FString RelativeFilePath;
	FString AbsoluteFilePath;
	EFancyThumbnailExtractStatus Status = EFancyThumbnailExtractStatus::NotExtracted;
	int32 Width = 0;
	int32 Height = 0;
};

/**
 * 2단계 썸네일 추출기 (헤드리스 -nullrhi 호환).
 * 1순위(GPU·에셋 로드 불필요): ThumbnailTools::FindCachedThumbnail / LoadThumbnailFromPackage.
 * 2순위(GUI 폴백): FApp::CanEverRender() && GIsRHIInitialized && GEditor != nullptr && !IsRunningCommandlet() 가드 하에서만 RenderThumbnail 호출.
 */
class FANCYDETAILSEXPORT_API FFancyThumbnailExtractor
{
	// ========================================= FUNCTIONS ========================================
public:
	/** 배치 내 동일 리소스·동일 옵션의 중복 추출을 방지하는 캐시를 유지하며 썸네일을 추출한다. */
	bool ExtractForAssetPath(
		const FSoftObjectPath& SoftPath,
		const FFancyThumbnailExtractOptions& Options,
		FFancyThumbnailExtractResult& OutResult,
		bool* bOutWasCacheHit = nullptr);

	void ResetCache();

	/** 현재 프로세스 환경에서 2순위 RenderThumbnail 폴백을 안전하게 호출할 수 있는지 여부. */
	static bool CanUseRenderFallback();

	/** FObjectThumbnail(BGRA8-sRGB / JPEG·PNG 압축)을 표준 PNG 바이트 배열로 인코딩한다. */
	static bool EncodeThumbnailToPng(
		FObjectThumbnail& Thumbnail,
		TArray64<uint8>& OutPngBytes,
		int32& OutWidth,
		int32& OutHeight);

	/**
	 * BlueprintGeneratedClass 경로(/Game/.../BP_Foo.BP_Foo_C)를 UBlueprint 에셋 경로(/Game/.../BP_Foo.BP_Foo)로 정규화한다.
	 * 네이티브 클래스(/Script/...)는 썸네일 대상 외이므로 false를 반환한다.
	 */
	static bool ResolveThumbnailTargetPath(const FSoftObjectPath& InPath, FSoftObjectPath& OutTargetPath);

	static FString MakeSafeThumbnailFileName(const FString& PreferredAssetPath);
	static const TCHAR* StatusToString(EFancyThumbnailExtractStatus Status);

	// ======================================== PROPERTIES ========================================
private:
	TMap<FString, FFancyThumbnailExtractResult> ResultByCacheKey;
};

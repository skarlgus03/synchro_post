#include "FancyThumbnailExtractor.h"

#include "AssetRegistry/AssetData.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Editor.h"
#include "Engine/Blueprint.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "FancyDetailsCoreModule.h"
#include "FancySidecarExporter.h"
#include "HAL/FileManager.h"
#include "ImageCore.h"
#include "ImageUtils.h"
#include "Misc/App.h"
#include "Misc/Crc.h"
#include "Misc/FileHelper.h"
#include "Misc/ObjectThumbnail.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "ObjectTools.h"
#include "RHI.h"

namespace FancyThumbnailExtractorPrivate
{
	FString SanitizeFileToken(const FString& InText)
	{
		FString Out;
		Out.Reserve(InText.Len());
		for (const TCHAR Ch : InText)
		{
			if (FChar::IsAlnum(Ch) || Ch == TEXT('_') || Ch == TEXT('-'))
			{
				Out.AppendChar(Ch);
			}
			else
			{
				Out.AppendChar(TEXT('_'));
			}
		}
		if (Out.IsEmpty())
		{
			Out = TEXT("Asset");
		}
		return Out;
	}

	FString MakeCacheKey(const FString& TargetPath, const FFancyThumbnailExtractOptions& Options)
	{
		return FString::Printf(
			TEXT("%s|%s|%s|%d|%d|%d"),
			*TargetPath,
			*Options.OutputDirectory,
			*Options.RelativeSubDir,
			Options.bWritePngToDisk ? 1 : 0,
			Options.bAllowRenderFallback ? 1 : 0,
			Options.RenderSize);
	}

	bool WritePngBytesToFile(const TArray64<uint8>& PngBytes, const FString& AbsoluteFilePath)
	{
		if (PngBytes.Num() == 0 || AbsoluteFilePath.IsEmpty())
		{
			return false;
		}

		const FString DirPath = FPaths::GetPath(AbsoluteFilePath);
		if (DirPath.IsEmpty() == false)
		{
			IFileManager::Get().MakeDirectory(*DirPath, true);
		}

		return FFileHelper::SaveArrayToFile(PngBytes, *AbsoluteFilePath);
	}
}

bool FFancyThumbnailExtractor::ExtractForAssetPath(
	const FSoftObjectPath& SoftPath,
	const FFancyThumbnailExtractOptions& Options,
	FFancyThumbnailExtractResult& OutResult,
	bool* bOutWasCacheHit)
{
	OutResult = FFancyThumbnailExtractResult();
	if (bOutWasCacheHit != nullptr)
	{
		*bOutWasCacheHit = false;
	}

	if (SoftPath.IsNull())
	{
		OutResult.Status = EFancyThumbnailExtractStatus::Missing;
		return false;
	}

	const FString PreferredPath = FFancySidecarExporter::ToPreferredAssetPath(SoftPath.ToString());
	OutResult.AssetPath = PreferredPath;

	FSoftObjectPath ThumbnailTargetPath;
	if (ResolveThumbnailTargetPath(SoftPath, ThumbnailTargetPath) == false)
	{
		// 네이티브 C++ UClass(/Script/...) 등은 패키지 썸네일이 없으므로 Missing으로 즉시 반환한다.
		OutResult.Status = EFancyThumbnailExtractStatus::Missing;
		return false;
	}

	const FString CacheKey = FancyThumbnailExtractorPrivate::MakeCacheKey(ThumbnailTargetPath.ToString(), Options);
	if (const FFancyThumbnailExtractResult* Cached = ResultByCacheKey.Find(CacheKey))
	{
		OutResult = *Cached;
		OutResult.AssetPath = PreferredPath;
		if (bOutWasCacheHit != nullptr)
		{
			*bOutWasCacheHit = true;
		}
		return OutResult.Status == EFancyThumbnailExtractStatus::ExtractedFromPackage
			|| OutResult.Status == EFancyThumbnailExtractStatus::Rendered;
	}

	if (Options.bWritePngToDisk && Options.OutputDirectory.IsEmpty())
	{
		UE_LOG(LogFancyDetails, Warning, TEXT("[FancyDetailsExport] 썸네일 OutputDirectory가 비어 있어 디스크 저장을 중단함 | Asset=%s"), *PreferredPath);
		OutResult.Status = EFancyThumbnailExtractStatus::Failed;
		ResultByCacheKey.Add(CacheKey, OutResult);
		return false;
	}

	const FString FileName = MakeSafeThumbnailFileName(PreferredPath);
	const FString RelativeFile = Options.RelativeSubDir.IsEmpty()
		? FileName
		: (Options.RelativeSubDir / FileName);
	const FString AbsoluteFile = Options.OutputDirectory.IsEmpty()
		? FString()
		: (Options.OutputDirectory / FileName);

	IAssetRegistry* AssetRegistry = IAssetRegistry::Get();
	FAssetData AssetData;
	if (AssetRegistry != nullptr)
	{
		AssetData = AssetRegistry->GetAssetByObjectPath(ThumbnailTargetPath);
	}

	FObjectThumbnail Thumbnail;
	bool bHasThumbnail = false;
	EFancyThumbnailExtractStatus SuccessStatus = EFancyThumbnailExtractStatus::ExtractedFromPackage;

	// 1순위 (GPU·에셋 로드 불필요): 메모리 썸네일 캐시 -> .uasset 내장 썸네일 로드(ObjectTools.h:893)
	if (AssetData.IsValid())
	{
		FNameBuilder FullNameBuilder;
		AssetData.GetFullName(FullNameBuilder);
		if (const FObjectThumbnail* CachedThumb = ThumbnailTools::FindCachedThumbnail(FString(FullNameBuilder.ToView())))
		{
			if (CachedThumb->IsEmpty() == false && CachedThumb->HasValidImageData())
			{
				Thumbnail = *CachedThumb;
				bHasThumbnail = true;
			}
		}

		if (bHasThumbnail == false)
		{
			FObjectThumbnail PackageThumb;
			if (ThumbnailTools::LoadThumbnailFromPackage(AssetData, PackageThumb)
				&& PackageThumb.IsEmpty() == false
				&& PackageThumb.HasValidImageData())
			{
				Thumbnail = MoveTemp(PackageThumb);
				bHasThumbnail = true;
			}
		}
	}
	else if (UObject* AlreadyLoadedObj = ThumbnailTargetPath.ResolveObject())
	{
		if (const FObjectThumbnail* CachedThumb = ThumbnailTools::FindCachedThumbnail(AlreadyLoadedObj->GetFullName()))
		{
			if (CachedThumb->IsEmpty() == false && CachedThumb->HasValidImageData())
			{
				Thumbnail = *CachedThumb;
				bHasThumbnail = true;
			}
		}
	}

	// 2순위 (에디터 GUI 폴백): 내장 썸네일이 없을 때만, RHI/Editor 가드 하에서 RenderThumbnail 수행
	if (bHasThumbnail == false)
	{
		const bool bAssetExists = AssetData.IsValid() || ThumbnailTargetPath.ResolveObject() != nullptr;
		if (bAssetExists == false)
		{
			OutResult.Status = EFancyThumbnailExtractStatus::Missing;
			ResultByCacheKey.Add(CacheKey, OutResult);
			return false;
		}

		if (Options.bAllowRenderFallback == false || CanUseRenderFallback() == false)
		{
			OutResult.Status = EFancyThumbnailExtractStatus::SkippedHeadless;
			ResultByCacheKey.Add(CacheKey, OutResult);
			return false;
		}

		if (UObject* LoadedObj = ThumbnailTargetPath.TryLoad())
		{
			const uint32 RenderSize = static_cast<uint32>(FMath::Clamp(Options.RenderSize, 32, 512));
			FObjectThumbnail RenderedThumb;
			ThumbnailTools::RenderThumbnail(
				LoadedObj,
				RenderSize,
				RenderSize,
				ThumbnailTools::EThumbnailTextureFlushMode::NeverFlush,
				nullptr,
				&RenderedThumb);

			if (RenderedThumb.IsEmpty() == false && RenderedThumb.HasValidImageData())
			{
				Thumbnail = MoveTemp(RenderedThumb);
				bHasThumbnail = true;
				SuccessStatus = EFancyThumbnailExtractStatus::Rendered;
			}
		}
	}

	if (bHasThumbnail == false)
	{
		OutResult.Status = EFancyThumbnailExtractStatus::Failed;
		ResultByCacheKey.Add(CacheKey, OutResult);
		return false;
	}

	TArray64<uint8> PngBytes;
	int32 EncodedWidth = 0;
	int32 EncodedHeight = 0;
	if (EncodeThumbnailToPng(Thumbnail, PngBytes, EncodedWidth, EncodedHeight) == false)
	{
		UE_LOG(LogFancyDetails, Warning, TEXT("[FancyDetailsExport] 썸네일 PNG 인코딩 실패 | Asset=%s"), *PreferredPath);
		OutResult.Status = EFancyThumbnailExtractStatus::Failed;
		ResultByCacheKey.Add(CacheKey, OutResult);
		return false;
	}

	if (Options.bWritePngToDisk)
	{
		if (FancyThumbnailExtractorPrivate::WritePngBytesToFile(PngBytes, AbsoluteFile) == false)
		{
			UE_LOG(LogFancyDetails, Warning, TEXT("[FancyDetailsExport] 썸네일 PNG 저장 실패 | Path=%s"), *AbsoluteFile);
			OutResult.Status = EFancyThumbnailExtractStatus::Failed;
			ResultByCacheKey.Add(CacheKey, OutResult);
			return false;
		}
		OutResult.RelativeFilePath = RelativeFile;
		OutResult.AbsoluteFilePath = AbsoluteFile;
	}

	OutResult.Width = EncodedWidth;
	OutResult.Height = EncodedHeight;
	OutResult.Status = SuccessStatus;
	ResultByCacheKey.Add(CacheKey, OutResult);
	return true;
}

void FFancyThumbnailExtractor::ResetCache()
{
	ResultByCacheKey.Reset();
}

bool FFancyThumbnailExtractor::CanUseRenderFallback()
{
	// RenderThumbnailInternal은 !FApp::CanEverRender()에서 조기 리턴하지만
	// 내부에 check(GIsRHIInitialized)와 GEditor->GetScratchRenderTarget 호출이 있다 (ObjectTools.cpp:6022,6033,6045).
	return FApp::CanEverRender()
		&& GIsRHIInitialized
		&& GEditor != nullptr
		&& IsRunningCommandlet() == false;
}

bool FFancyThumbnailExtractor::EncodeThumbnailToPng(
	FObjectThumbnail& Thumbnail,
	TArray64<uint8>& OutPngBytes,
	int32& OutWidth,
	int32& OutHeight)
{
	OutPngBytes.Reset();
	OutWidth = 0;
	OutHeight = 0;

	if (Thumbnail.IsEmpty() || Thumbnail.HasValidImageData() == false)
	{
		return false;
	}

	const int32 Width = Thumbnail.GetImageWidth();
	const int32 Height = Thumbnail.GetImageHeight();
	if (Width <= 0 || Height <= 0)
	{
		return false;
	}

	// UE 5.9 FObjectThumbnail은 내장 썸네일을 JPEG/PNG로 압축 저장하고(ObjectThumbnail.cpp:8,158)
	// 비압축 픽셀은 항상 BGRA8-sRGB다(ObjectThumbnail.h:203).
	const TArray<uint8>& RawBytes = Thumbnail.GetUncompressedImageData();
	const int64 ExpectedByteCount = static_cast<int64>(Width) * static_cast<int64>(Height) * 4;
	if (RawBytes.Num() == ExpectedByteCount)
	{
		const TArrayView64<const FColor> ColorView(
			reinterpret_cast<const FColor*>(RawBytes.GetData()),
			static_cast<int64>(Width) * static_cast<int64>(Height));
		FImageUtils::PNGCompressImageArray(Width, Height, ColorView, OutPngBytes);
		if (OutPngBytes.Num() > 0)
		{
			OutWidth = Width;
			OutHeight = Height;
			return true;
		}
	}

	// 헤드리스 환경에서 ThumbnailCompressor가 미등록된 경우 CompressedImageData를 FImageUtils로 복호화해 PNG로 변환한다.
	const TArray<uint8>& CompressedBytes = Thumbnail.AccessCompressedImageData();
	if (CompressedBytes.Num() > 0)
	{
		FImage DecodedImage;
		if (FImageUtils::DecompressImage(CompressedBytes.GetData(), CompressedBytes.Num(), DecodedImage)
			&& DecodedImage.SizeX > 0
			&& DecodedImage.SizeY > 0)
		{
			if (FImageUtils::CompressImage(OutPngBytes, TEXT("png"), DecodedImage) && OutPngBytes.Num() > 0)
			{
				OutWidth = DecodedImage.SizeX;
				OutHeight = DecodedImage.SizeY;
				return true;
			}
		}
	}

	return false;
}

bool FFancyThumbnailExtractor::ResolveThumbnailTargetPath(const FSoftObjectPath& InPath, FSoftObjectPath& OutTargetPath)
{
	OutTargetPath.Reset();
	if (InPath.IsNull())
	{
		return false;
	}

	const FString PackageNameStr = InPath.GetLongPackageName();
	if (PackageNameStr.StartsWith(TEXT("/Script/")))
	{
		return false;
	}

	// 이미 로드된 BlueprintGeneratedClass면 원본 UBlueprint 에셋으로 치환한다 (ThumbnailManager.cpp:188-197).
	if (UObject* ResolvedObj = InPath.ResolveObject())
	{
		if (UBlueprintGeneratedClass* BPGC = Cast<UBlueprintGeneratedClass>(ResolvedObj))
		{
			if (UBlueprint* OwnerBP = Cast<UBlueprint>(BPGC->ClassGeneratedBy))
			{
				OutTargetPath = FSoftObjectPath(OwnerBP);
				return OutTargetPath.IsNull() == false;
			}
		}
	}

	// 미로드 BP 생성 클래스("/Game/.../BP_Foo.BP_Foo_C")는 로드 없이 "_C"를 떼어 UBlueprint 에셋 경로로 맞춘다.
	FString AssetNameStr = InPath.GetAssetName();
	if (AssetNameStr.EndsWith(TEXT("_C")) && PackageNameStr.IsEmpty() == false)
	{
		AssetNameStr.LeftChopInline(2, EAllowShrinking::No);
		if (AssetNameStr.IsEmpty() == false)
		{
			OutTargetPath = FSoftObjectPath(PackageNameStr + TEXT(".") + AssetNameStr);
			return true;
		}
	}

	OutTargetPath = InPath;
	return true;
}

FString FFancyThumbnailExtractor::MakeSafeThumbnailFileName(const FString& PreferredAssetPath)
{
	const FString ShortName = FancyThumbnailExtractorPrivate::SanitizeFileToken(FPackageName::GetShortName(PreferredAssetPath));
	const uint32 PathHash = FCrc::StrCrc32(*PreferredAssetPath.ToLower());
	return FString::Printf(TEXT("%s_%08X.png"), *ShortName, PathHash);
}

const TCHAR* FFancyThumbnailExtractor::StatusToString(EFancyThumbnailExtractStatus Status)
{
	switch (Status)
	{
	case EFancyThumbnailExtractStatus::NotExtracted:
		return TEXT("NotExtracted");
	case EFancyThumbnailExtractStatus::ExtractedFromPackage:
		return TEXT("ExtractedFromPackage");
	case EFancyThumbnailExtractStatus::Rendered:
		return TEXT("Rendered");
	case EFancyThumbnailExtractStatus::SkippedHeadless:
		return TEXT("SkippedHeadless");
	case EFancyThumbnailExtractStatus::Missing:
		return TEXT("Missing");
	case EFancyThumbnailExtractStatus::Failed:
		return TEXT("Failed");
	default:
		return TEXT("Failed");
	}
}

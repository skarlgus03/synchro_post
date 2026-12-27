#include "FancyDetailsExportCommandlet.h"

#include "AssetRegistry/ARFilter.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Engine/DataAsset.h"
#include "FancyDetailsCoreModule.h"
#include "FancySidecarExporter.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

namespace FancyDetailsExportCommandletPrivate
{
	FString NormalizePathArg(FString PathStr)
	{
		PathStr.TrimStartAndEndInline();
		PathStr.TrimQuotesInline();
		while (PathStr.Len() > 1 && PathStr.EndsWith(TEXT("/")))
		{
			PathStr.LeftChopInline(1, EAllowShrinking::No);
		}
		return PathStr;
	}

	bool MatchesClassFilter(const FAssetData& AssetData, const FString& ClassFilterName)
	{
		if (ClassFilterName.IsEmpty())
		{
			return true;
		}
		const FString AssetClassName = AssetData.AssetClassPath.GetAssetName().ToString();
		const FString AssetClassPathStr = AssetData.AssetClassPath.ToString();
		return AssetClassName.Equals(ClassFilterName, ESearchCase::IgnoreCase)
			|| AssetClassPathStr.Equals(ClassFilterName, ESearchCase::IgnoreCase);
	}
}

UFancyDetailsExportCommandlet::UFancyDetailsExportCommandlet()
{
	IsClient = false;
	IsServer = false;
	IsEditor = true;
	LogToConsole = true;
}

int32 UFancyDetailsExportCommandlet::Main(const FString& Params)
{
	FString PathsParam;
	FParse::Value(*Params, TEXT("Paths="), PathsParam);
	if (PathsParam.IsEmpty())
	{
		PathsParam = TEXT("/Game");
	}

	FString OutDir;
	FParse::Value(*Params, TEXT("OutDir="), OutDir);
	if (OutDir.IsEmpty())
	{
		OutDir = FFancySidecarExporter::GetDefaultSavedExportDirectory() / TEXT("Commandlet");
	}
	else if (FPaths::IsRelative(OutDir))
	{
		OutDir = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir(), OutDir);
	}

	FString ClassFilterName;
	FParse::Value(*Params, TEXT("Class="), ClassFilterName);

	const bool bThumbnails = FParse::Param(*Params, TEXT("Thumbnails"));
	const bool bIncludeStyles = FParse::Param(*Params, TEXT("IncludeStyles"));
	const bool bIncludeLocalStyles = FParse::Param(*Params, TEXT("IncludeLocalStyles"));
	const bool bIncludeValidation = FParse::Param(*Params, TEXT("Validate"));

	IAssetRegistry& AssetRegistry = IAssetRegistry::GetChecked();
	AssetRegistry.SearchAllAssets(true);

	TArray<FString> RawPaths;
	PathsParam.ParseIntoArray(RawPaths, TEXT(","), true);

	TArray<const UObject*> TargetAssets;
	for (const FString& RawPath : RawPaths)
	{
		const FString PathStr = FancyDetailsExportCommandletPrivate::NormalizePathArg(RawPath);
		if (PathStr.IsEmpty())
		{
			continue;
		}

		// 단일 에셋 경로 우선 시도 ("/Game/A/DA_X" 선호 표기와 "/Game/A/DA_X.DA_X" 모두 지원)
		FString NormalizedObjPath = PathStr;
		if (NormalizedObjPath.Contains(TEXT(".")) == false)
		{
			NormalizedObjPath = PathStr + TEXT(".") + FPackageName::GetShortName(PathStr);
		}
		const FAssetData DirectAsset = AssetRegistry.GetAssetByObjectPath(FSoftObjectPath(NormalizedObjPath));
		if (DirectAsset.IsValid())
		{
			if (DirectAsset.IsInstanceOf(UDataAsset::StaticClass())
				&& FancyDetailsExportCommandletPrivate::MatchesClassFilter(DirectAsset, ClassFilterName))
			{
				if (UObject* Loaded = DirectAsset.GetAsset())
				{
					TargetAssets.AddUnique(Loaded);
				}
			}
			continue;
		}

		// 폴더 경로 재귀 스캔
		FARFilter Filter;
		Filter.ClassPaths.Add(UDataAsset::StaticClass()->GetClassPathName());
		Filter.bRecursiveClasses = true;
		Filter.PackagePaths.Add(FName(*PathStr));
		Filter.bRecursivePaths = true;

		TArray<FAssetData> FoundAssets;
		AssetRegistry.GetAssets(Filter, FoundAssets);
		for (const FAssetData& AssetData : FoundAssets)
		{
			if (FancyDetailsExportCommandletPrivate::MatchesClassFilter(AssetData, ClassFilterName) == false)
			{
				continue;
			}

			if (UObject* Loaded = AssetData.GetAsset())
			{
				TargetAssets.AddUnique(Loaded);
			}
		}
	}

	if (TargetAssets.Num() == 0)
	{
		UE_LOG(LogFancyDetails, Error, TEXT("[FancyDetailsExport] Commandlet 실패: 내보낼 DataAsset이 0건입니다 | Paths=%s Class=%s"),
			*PathsParam, *ClassFilterName);
		return 1;
	}

	TargetAssets.Sort([](const UObject& A, const UObject& B)
	{
		return A.GetPathName() < B.GetPathName();
	});

	FFancySidecarExportOptions Options;
	Options.bExtractThumbnails = bThumbnails;
	Options.bIncludeLayoutSummary = true;
	Options.bIncludeValidation = bIncludeValidation;
	Options.bIncludeStyleAndThemeFiles = bIncludeStyles;
	Options.bIncludeLocalStyleOverrides = bIncludeLocalStyles;
	Options.OutputDirectory = OutDir;

	const FString SidecarFilePath = OutDir / TEXT("ui.json");
	FFancySidecarExportStats Stats;
	if (FFancySidecarExporter::ExportAssetsToFile(TargetAssets, SidecarFilePath, Options, &Stats) == false)
	{
		UE_LOG(LogFancyDetails, Error, TEXT("[FancyDetailsExport] Commandlet 사이드카 저장 실패 | Out=%s"), *SidecarFilePath);
		return 1;
	}

	UE_LOG(LogFancyDetails, Log, TEXT("[FancyDetailsExport] Commandlet 완료 | Assets=%d Types=%d Thumbs=%d(Refs=%d) SkippedHeadless=%d TimeMs=%.2f Out=%s"),
		Stats.ExportedAssetCount,
		Stats.UniqueTypeCount,
		Stats.ExtractedThumbnailCount,
		Stats.ThumbnailReferenceCount,
		Stats.SkippedHeadlessThumbnailCount,
		Stats.ElapsedMilliseconds,
		*SidecarFilePath);
	return 0;
}

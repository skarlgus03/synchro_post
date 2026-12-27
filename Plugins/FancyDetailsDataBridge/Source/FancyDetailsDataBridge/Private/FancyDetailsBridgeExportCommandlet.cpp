#include "FancyDetailsBridgeExportCommandlet.h"

#include "AssetRegistry/ARFilter.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "DataBridgePipeline.h"
#include "DataBridgeRegistry.h"
#include "DataBridgeTypes.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Engine/DataAsset.h"
#include "FancyDetailsDataBridgeModule.h"
#include "FancySidecarExporter.h"
#include "HAL/FileManager.h"
#include "Interfaces/DataBridgeFormat.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

namespace FancyDetailsBridgeExportCommandletPrivate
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

	bool WriteJsonObjectToFile(const TSharedRef<FJsonObject>& Obj, const FString& OutFilePath)
	{
		FString OutputText;
		TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&OutputText);
		if (FJsonSerializer::Serialize(Obj, Writer) == false)
		{
			return false;
		}

		const FString Dir = FPaths::GetPath(OutFilePath);
		if (Dir.IsEmpty() == false)
		{
			IFileManager::Get().MakeDirectory(*Dir, true);
		}
		return FFileHelper::SaveStringToFile(OutputText, *OutFilePath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	}
}

UFancyDetailsBridgeExportCommandlet::UFancyDetailsBridgeExportCommandlet()
{
	IsClient = false;
	IsServer = false;
	IsEditor = true;
	LogToConsole = true;
}

int32 UFancyDetailsBridgeExportCommandlet::Main(const FString& Params)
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
		OutDir = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("FancyDetailsExports") / TEXT("BridgeBundle"));
	}
	else if (FPaths::IsRelative(OutDir))
	{
		OutDir = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir(), OutDir);
	}

	FString ClassFilterName;
	FParse::Value(*Params, TEXT("Class="), ClassFilterName);

	const bool bThumbnails = FParse::Param(*Params, TEXT("Thumbnails"));
	const bool bDescribe = FParse::Param(*Params, TEXT("Describe"));
	const bool bIncludeStyles = FParse::Param(*Params, TEXT("IncludeStyles"));
	const bool bIncludeLocalStyles = FParse::Param(*Params, TEXT("IncludeLocalStyles"));
	const bool bValidate = FParse::Param(*Params, TEXT("Validate"));

	IAssetRegistry& AssetRegistry = IAssetRegistry::GetChecked();
	AssetRegistry.SearchAllAssets(true);

	TArray<FString> RawPaths;
	PathsParam.ParseIntoArray(RawPaths, TEXT(","), true);

	TArray<UObject*> MutableAssets;
	TArray<const UObject*> ConstAssets;
	TArray<FString> CatalogRoots;

	for (const FString& RawPath : RawPaths)
	{
		const FString PathStr = FancyDetailsBridgeExportCommandletPrivate::NormalizePathArg(RawPath);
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
				&& FancyDetailsBridgeExportCommandletPrivate::MatchesClassFilter(DirectAsset, ClassFilterName))
			{
				if (UObject* Loaded = DirectAsset.GetAsset())
				{
					if (MutableAssets.Contains(Loaded) == false)
					{
						MutableAssets.Add(Loaded);
						ConstAssets.Add(Loaded);
					}
				}
			}
			continue;
		}

		CatalogRoots.AddUnique(PathStr);

		FARFilter Filter;
		Filter.ClassPaths.Add(UDataAsset::StaticClass()->GetClassPathName());
		Filter.bRecursiveClasses = true;
		Filter.PackagePaths.Add(FName(*PathStr));
		Filter.bRecursivePaths = true;

		TArray<FAssetData> FoundAssets;
		AssetRegistry.GetAssets(Filter, FoundAssets);
		for (const FAssetData& AssetData : FoundAssets)
		{
			if (FancyDetailsBridgeExportCommandletPrivate::MatchesClassFilter(AssetData, ClassFilterName) == false)
			{
				continue;
			}

			if (UObject* Loaded = AssetData.GetAsset())
			{
				if (MutableAssets.Contains(Loaded) == false)
				{
					MutableAssets.Add(Loaded);
					ConstAssets.Add(Loaded);
				}
			}
		}
	}

	if (MutableAssets.Num() == 0)
	{
		UE_LOG(LogFancyDetailsDataBridge, Error, TEXT("[FancyDetailsBridgeExport] 실패: 내보낼 DataAsset이 0건입니다 | Paths=%s Class=%s"),
			*PathsParam, *ClassFilterName);
		return 1;
	}

	MutableAssets.Sort([](const UObject& A, const UObject& B) { return A.GetPathName() < B.GetPathName(); });
	ConstAssets.Reset(MutableAssets.Num());
	for (UObject* Obj : MutableAssets)
	{
		ConstAssets.Add(Obj);
	}

	IFileManager::Get().MakeDirectory(*OutDir, true);

	// 1. DataBridge Export (databridge/1)
	const IDataBridgeFormat* JsonFormat = FDataBridgeRegistry::FindFormatByExtension(TEXT("json"));
	if (JsonFormat == nullptr)
	{
		UE_LOG(LogFancyDetailsDataBridge, Error, TEXT("[FancyDetailsBridgeExport] DataBridge JSON 포맷 미등록"));
		return 1;
	}

	FDataBridgeContext ExportCtx;
	TSharedPtr<FDataBridgeObject> ExportRoot = FDataBridgePipeline::Export(MutableAssets, ExportCtx);
	if (ExportRoot.IsValid() == false || ExportCtx.HasErrors())
	{
		UE_LOG(LogFancyDetailsDataBridge, Error, TEXT("[FancyDetailsBridgeExport] DataBridge Export 실패\n%s"), *ExportCtx.BuildReport());
		return 1;
	}

	FString ExportText;
	if (JsonFormat->Write(ExportRoot.ToSharedRef(), ExportText, ExportCtx) == false)
	{
		UE_LOG(LogFancyDetailsDataBridge, Error, TEXT("[FancyDetailsBridgeExport] export.json 직렬화 실패"));
		return 1;
	}

	const FString ExportFilePath = OutDir / TEXT("export.json");
	if (FFileHelper::SaveStringToFile(ExportText, *ExportFilePath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM) == false)
	{
		UE_LOG(LogFancyDetailsDataBridge, Error, TEXT("[FancyDetailsBridgeExport] export.json 저장 실패 | Path=%s"), *ExportFilePath);
		return 1;
	}

	// 2. FancyDetailsExport 사이드카 + 썸네일 + 스타일/테마 번들
	FFancySidecarExportOptions SidecarOpts;
	SidecarOpts.bExtractThumbnails = bThumbnails;
	SidecarOpts.bIncludeLayoutSummary = true;
	SidecarOpts.bIncludeValidation = bValidate;
	SidecarOpts.bIncludeStyleAndThemeFiles = bIncludeStyles;
	SidecarOpts.bIncludeLocalStyleOverrides = bIncludeLocalStyles;
	SidecarOpts.OutputDirectory = OutDir;

	const FString SidecarFilePath = OutDir / TEXT("ui.json");
	FFancySidecarExportStats SidecarStats;
	if (FFancySidecarExporter::ExportAssetsToFile(ConstAssets, SidecarFilePath, SidecarOpts, &SidecarStats) == false)
	{
		UE_LOG(LogFancyDetailsDataBridge, Error, TEXT("[FancyDetailsBridgeExport] ui.json 저장 실패 | Path=%s"), *SidecarFilePath);
		return 1;
	}

	// 3. 선택적 DataBridge Describe (대상 에셋의 고유 클래스별, 경로 오름차순으로 결정적 출력)
	TArray<TSharedPtr<FJsonValue>> DescribeRelFiles;
	bool bHadDescribeError = false;
	if (bDescribe)
	{
		TSet<const UClass*> UniqueClassSet;
		for (const UObject* Obj : ConstAssets)
		{
			UniqueClassSet.Add(Obj->GetClass());
		}
		TArray<const UClass*> SortedClasses = UniqueClassSet.Array();
		SortedClasses.Sort([](const UClass& A, const UClass& B)
		{
			return A.GetPathName() < B.GetPathName();
		});

		for (const UClass* Cls : SortedClasses)
		{
			FDataBridgeContext DescCtx;
			TSharedPtr<FDataBridgeObject> DescRoot = FDataBridgePipeline::Describe(Cls, DescCtx, CatalogRoots);
			if (DescRoot.IsValid() == false || DescCtx.HasErrors())
			{
				UE_LOG(LogFancyDetailsDataBridge, Error, TEXT("[FancyDetailsBridgeExport] Describe 실패 | Class=%s\n%s"),
					*Cls->GetName(), *DescCtx.BuildReport());
				bHadDescribeError = true;
				continue;
			}

			FString DescText;
			if (JsonFormat->Write(DescRoot.ToSharedRef(), DescText, DescCtx) == false)
			{
				UE_LOG(LogFancyDetailsDataBridge, Error, TEXT("[FancyDetailsBridgeExport] Describe 직렬화 실패 | Class=%s"), *Cls->GetName());
				bHadDescribeError = true;
				continue;
			}

			const FString RelName = FString::Printf(TEXT("Describe_%s.json"), *Cls->GetName());
			const FString AbsPath = OutDir / RelName;
			if (FFileHelper::SaveStringToFile(DescText, *AbsPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM) == false)
			{
				UE_LOG(LogFancyDetailsDataBridge, Error, TEXT("[FancyDetailsBridgeExport] Describe 저장 실패 | Path=%s"), *AbsPath);
				bHadDescribeError = true;
				continue;
			}
			DescribeRelFiles.Add(MakeShared<FJsonValueString>(RelName));
		}
	}

	// 4. Track 4b 정적 HTML 뷰어용 번들 manifest.json
	TSharedRef<FJsonObject> ManifestObj = MakeShared<FJsonObject>();
	ManifestObj->SetStringField(TEXT("format"), TEXT("fancydetails-bundle/1"));
	ManifestObj->SetStringField(TEXT("export"), TEXT("export.json"));
	ManifestObj->SetStringField(TEXT("ui"), TEXT("ui.json"));
	ManifestObj->SetArrayField(TEXT("describes"), DescribeRelFiles);
	ManifestObj->SetNumberField(TEXT("assetCount"), SidecarStats.ExportedAssetCount);
	ManifestObj->SetNumberField(TEXT("extractedThumbnailCount"), SidecarStats.ExtractedThumbnailCount);
	ManifestObj->SetNumberField(TEXT("thumbnailReferenceCount"), SidecarStats.ThumbnailReferenceCount);
	ManifestObj->SetNumberField(TEXT("skippedHeadlessThumbnailCount"), SidecarStats.SkippedHeadlessThumbnailCount);

	const FString ManifestPath = OutDir / TEXT("manifest.json");
	if (FancyDetailsBridgeExportCommandletPrivate::WriteJsonObjectToFile(ManifestObj, ManifestPath) == false)
	{
		UE_LOG(LogFancyDetailsDataBridge, Error, TEXT("[FancyDetailsBridgeExport] manifest.json 저장 실패 | Path=%s"), *ManifestPath);
		return 1;
	}

	if (bHadDescribeError)
	{
		UE_LOG(LogFancyDetailsDataBridge, Error, TEXT("[FancyDetailsBridgeExport] 일부 Describe 실패로 비정상 종료 | OutDir=%s"), *OutDir);
		return 1;
	}

	UE_LOG(LogFancyDetailsDataBridge, Log, TEXT("[FancyDetailsBridgeExport] 완료 | Assets=%d Describes=%d Thumbs=%d(Refs=%d) SkippedHeadless=%d SidecarMs=%.2f OutDir=%s"),
		SidecarStats.ExportedAssetCount,
		DescribeRelFiles.Num(),
		SidecarStats.ExtractedThumbnailCount,
		SidecarStats.ThumbnailReferenceCount,
		SidecarStats.SkippedHeadlessThumbnailCount,
		SidecarStats.ElapsedMilliseconds,
		*OutDir);
	return 0;
}

#include "FancyDetailsExportModule.h"

#include "AssetRegistry/ARFilter.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Engine/DataAsset.h"
#include "FancyDetailsCoreModule.h"
#include "FancySidecarExporter.h"
#include "HAL/IConsoleManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "UObject/ObjectSaveContext.h"
#include "UObject/Package.h"
#include "UObject/UObjectHash.h"

namespace FancyDetailsExportModulePrivate
{
	TAutoConsoleVariable<int32> CVarAutoExportOnSave(
		TEXT("FancyDetails.Export.AutoExportOnSave"),
		1,
		TEXT("1이면 DataAsset 저장 시 Saved/FancyDetailsExports/에 경량 사이드카(*.ui.json)를 자동 기록한다."),
		ECVF_Default);

	bool IsContentPackage(const UPackage* Package)
	{
		if (IsValid(Package) == false)
		{
			return false;
		}
		const FString PkgName = Package->GetName();
		if (PkgName.StartsWith(TEXT("/Temp/"))
			|| PkgName.StartsWith(TEXT("/Engine/"))
			|| PkgName.StartsWith(TEXT("/Script/"))
			|| PkgName.StartsWith(TEXT("/Memory/")))
		{
			return false;
		}
		return Package->HasAnyPackageFlags(PKG_PlayInEditor) == false;
	}

	FString NormalizeInputPath(const FString& RawPath)
	{
		FString Trimmed = RawPath.TrimStartAndEnd().TrimQuotes();
		while (Trimmed.Len() > 1 && Trimmed.EndsWith(TEXT("/")))
		{
			Trimmed.LeftChopInline(1, EAllowShrinking::No);
		}
		return Trimmed;
	}
}

void FFancyDetailsExportModule::StartupModule()
{
	PackageSavedHandle = UPackage::PackageSavedWithContextEvent.AddRaw(
		this,
		&FFancyDetailsExportModule::HandlePackageSaved);

	RegisterConsoleCommands();
}

void FFancyDetailsExportModule::ShutdownModule()
{
	UnregisterConsoleCommands();

	if (PackageSavedHandle.IsValid())
	{
		UPackage::PackageSavedWithContextEvent.Remove(PackageSavedHandle);
		PackageSavedHandle.Reset();
	}
}

FFancyDetailsExportModule& FFancyDetailsExportModule::Get()
{
	return FModuleManager::LoadModuleChecked<FFancyDetailsExportModule>(TEXT("FancyDetailsExport"));
}

bool FFancyDetailsExportModule::IsAvailable()
{
	return FModuleManager::Get().IsModuleLoaded(TEXT("FancyDetailsExport"));
}

bool FFancyDetailsExportModule::ShouldAutoExportOnPackageSave(
	const UPackage* Package,
	const FObjectPostSaveContext& SaveContext,
	bool bAllowDuringAutomationTest)
{
	if (FancyDetailsExportModulePrivate::CVarAutoExportOnSave.GetValueOnGameThread() == 0)
	{
		return false;
	}
	if (IsRunningCommandlet())
	{
		return false;
	}
	if (bAllowDuringAutomationTest == false && GIsAutomationTesting)
	{
		return false;
	}
	// 저장 실패·Cooking·ProceduralSave·AutoSave 제외 (ObjectSaveContext.h:463,479,484,499)
	if (SaveContext.SaveSucceeded() == false
		|| SaveContext.IsCooking()
		|| SaveContext.IsProceduralSave()
		|| SaveContext.IsFromAutoSave())
	{
		return false;
	}
	if (FancyDetailsExportModulePrivate::IsContentPackage(Package) == false)
	{
		return false;
	}

	return true;
}

void FFancyDetailsExportModule::HandlePackageSaved(
	const FString& PackageFileName,
	UPackage* Package,
	FObjectPostSaveContext SaveContext)
{
	if (ShouldAutoExportOnPackageSave(Package, SaveContext) == false)
	{
		return;
	}

	// 멀티 에셋 패키지도 누락하지 않도록 패키지 내 모든 대표 UDataAsset을 수집한다.
	TArray<const UObject*> DataAssets;
	ForEachObjectWithPackage(Package, [&DataAssets](UObject* Obj)
	{
		if (IsValid(Obj) && Obj->IsAsset() && Obj->IsA<UDataAsset>())
		{
			DataAssets.AddUnique(Obj);
		}
		return true;
	}, EGetObjectsFlags::None);

	if (DataAssets.Num() == 0)
	{
		return;
	}

	DataAssets.Sort([](const UObject& A, const UObject& B)
	{
		return A.GetPathName() < B.GetPathName();
	});

	FFancySidecarExportOptions Options;
	Options.bExtractThumbnails = false;
	Options.bIncludeLayoutSummary = true;
	Options.bIncludeValidation = false;
	Options.bIncludeLocalStyleOverrides = true;

	const FString OutPath = FFancySidecarExporter::GetDefaultSavedSidecarPath(DataAssets[0]);
	FFancySidecarExportStats Stats;
	if (FFancySidecarExporter::ExportAssetsToFile(DataAssets, OutPath, Options, &Stats))
	{
		UE_LOG(LogFancyDetails, Verbose, TEXT("[FancyDetailsExport] 저장 훅 사이드카 갱신 | Assets=%d TimeMs=%.2f Out=%s"),
			Stats.ExportedAssetCount, Stats.ElapsedMilliseconds, *OutPath);
	}
}

void FFancyDetailsExportModule::RegisterConsoleCommands()
{
	IConsoleObject* ExportCmd = IConsoleManager::Get().RegisterConsoleCommand(
		TEXT("FancyDetails.ExportSidecar"),
		TEXT("Export UI metadata sidecar (*.ui.json) for asset(s) or folder(s). Usage: FancyDetails.ExportSidecar /Game/Path [...] [-Thumbnails] [-IncludeStyles]"),
		FConsoleCommandWithArgsDelegate::CreateRaw(this, &FFancyDetailsExportModule::HandleExportSidecarCommand),
		ECVF_Default);

	if (ExportCmd != nullptr)
	{
		RegisteredConsoleCommands.Add(ExportCmd);
	}
}

void FFancyDetailsExportModule::UnregisterConsoleCommands()
{
	for (IConsoleObject* Cmd : RegisteredConsoleCommands)
	{
		if (Cmd != nullptr)
		{
			IConsoleManager::Get().UnregisterConsoleObject(Cmd);
		}
	}
	RegisteredConsoleCommands.Empty();
}

void FFancyDetailsExportModule::HandleExportSidecarCommand(const TArray<FString>& Args)
{
	if (Args.Num() == 0)
	{
		UE_LOG(LogFancyDetails, Warning, TEXT("[FancyDetailsExport] 사용법: FancyDetails.ExportSidecar <에셋경로|폴더경로...> [-Thumbnails] [-IncludeStyles]"));
		return;
	}

	FFancySidecarExportOptions Options;
	TArray<FString> PathArgs;
	for (const FString& Arg : Args)
	{
		if (Arg.Equals(TEXT("-Thumbnails"), ESearchCase::IgnoreCase))
		{
			Options.bExtractThumbnails = true;
		}
		else if (Arg.Equals(TEXT("-IncludeStyles"), ESearchCase::IgnoreCase))
		{
			Options.bIncludeStyleAndThemeFiles = true;
		}
		else if (Arg.StartsWith(TEXT("-")) == false)
		{
			const FString Normalized = FancyDetailsExportModulePrivate::NormalizeInputPath(Arg);
			if (Normalized.IsEmpty() == false)
			{
				PathArgs.Add(Normalized);
			}
		}
	}

	TArray<const UObject*> Assets;
	IAssetRegistry& AssetRegistry = IAssetRegistry::GetChecked();

	for (const FString& PathStr : PathArgs)
	{
		FString NormalizedObjPath = PathStr;
		if (NormalizedObjPath.Contains(TEXT(".")) == false)
		{
			NormalizedObjPath = PathStr + TEXT(".") + FPackageName::GetShortName(PathStr);
		}

		// AssetRegistry 우선 조회로 폴더 경로 입력 시 불필요한 StaticLoadObject 경고를 막는다.
		const FAssetData DirectAsset = AssetRegistry.GetAssetByObjectPath(FSoftObjectPath(NormalizedObjPath));
		if (DirectAsset.IsValid())
		{
			if (UObject* Loaded = DirectAsset.GetAsset())
			{
				Assets.AddUnique(Loaded);
			}
			continue;
		}

		FARFilter Filter;
		Filter.ClassPaths.Add(UDataAsset::StaticClass()->GetClassPathName());
		Filter.bRecursiveClasses = true;
		Filter.PackagePaths.Add(FName(*PathStr));
		Filter.bRecursivePaths = true;

		TArray<FAssetData> FoundAssets;
		AssetRegistry.GetAssets(Filter, FoundAssets);
		for (const FAssetData& AssetData : FoundAssets)
		{
			if (UObject* Loaded = AssetData.GetAsset())
			{
				Assets.AddUnique(Loaded);
			}
		}
	}

	if (Assets.Num() == 0)
	{
		UE_LOG(LogFancyDetails, Warning, TEXT("[FancyDetailsExport] 내보낼 에셋이 없습니다."));
		return;
	}

	Assets.Sort([](const UObject& A, const UObject& B)
	{
		return A.GetPathName() < B.GetPathName();
	});

	const FString OutDir = FFancySidecarExporter::GetDefaultSavedExportDirectory() / TEXT("Manual");
	const FString OutFile = OutDir / TEXT("Sidecar.ui.json");
	Options.OutputDirectory = OutDir;

	FFancySidecarExportStats Stats;
	if (FFancySidecarExporter::ExportAssetsToFile(Assets, OutFile, Options, &Stats))
	{
		UE_LOG(LogFancyDetails, Log, TEXT("[FancyDetailsExport] 사이드카 Export 완료 | Assets=%d Types=%d Thumbs=%d SkippedHeadless=%d TimeMs=%.2f Out=%s"),
			Stats.ExportedAssetCount,
			Stats.UniqueTypeCount,
			Stats.ExtractedThumbnailCount,
			Stats.SkippedHeadlessThumbnailCount,
			Stats.ElapsedMilliseconds,
			*OutFile);
	}
	else
	{
		UE_LOG(LogFancyDetails, Error, TEXT("[FancyDetailsExport] 사이드카 Export 실패 | Out=%s"), *OutFile);
	}
}

IMPLEMENT_MODULE(FFancyDetailsExportModule, FancyDetailsExport)

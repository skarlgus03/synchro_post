#include "AssetRegistry/ARFilter.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Dom/JsonObject.h"
#include "Engine/Blueprint.h"
#include "Engine/Texture2D.h"
#include "FancyDetailsExportModule.h"
#include "FancyDetailsExportTestTypes.h"
#include "FancySidecarExporter.h"
#include "FancyThumbnailExtractor.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UObject/ObjectSaveContext.h"
#include "UObject/Package.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FFancyExportSidecarSchemaAndMetaTest,
	"FancyDetails.Export.SidecarSchemaAndMeta",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFancyExportSidecarSchemaAndMetaTest::RunTest(const FString& Parameters)
{
	UFancyExportTestDataAsset* Asset = NewObject<UFancyExportTestDataAsset>(GetTransientPackage(), NAME_None, RF_Transient);
	Asset->Wrapper.Label = TEXT("Slash");
	Asset->Wrapper.bEnableBonus = true;
	Asset->Wrapper.BonusValue = 25;

	// 미존재/미로드 SoftObjectPath를 넣어 강제 로드가 발생하지 않는지 검증한다.
	const FSoftObjectPath FakeIconPath(TEXT("/Game/FancyTestNonExistent/T_FakeIcon.T_FakeIcon"));
	Asset->MainIcon = TSoftObjectPtr<UTexture2D>(FakeIconPath);
	Asset->ReadOnlyIcon = TSoftObjectPtr<UTexture2D>(FakeIconPath);
	Asset->IconByKey.Add(TEXT("Stat.Attack"), TSoftObjectPtr<UTexture2D>(FakeIconPath));

	UFancyExportTestSubEffect* SubEffect = NewObject<UFancyExportTestSubEffect>(Asset, NAME_None, RF_Transient);
	SubEffect->EffectName = FName(TEXT("Burn"));
	SubEffect->SubIcon = TSoftObjectPtr<UTexture2D>(FakeIconPath);
	Asset->Effects.Add(SubEffect);

	// FInstancedStruct에 임의 구조체를 채워도 예외/크래시 없이 통과하고 댕글링 structType을 남기지 않아야 한다.
	Asset->DynamicPayload = FInstancedStruct::Make(FFancyExportTestInnerStruct());

	FFancySidecarExportOptions Options;
	Options.bExtractThumbnails = false;
	Options.bIncludeLayoutSummary = true;

	FFancySidecarExportStats Stats;
	const UObject* Assets[] = { Asset };
	TSharedPtr<FJsonObject> Root = FFancySidecarExporter::BuildSidecarJson(Assets, Options, &Stats);
	TestTrue(TEXT("BuildSidecarJson succeeds"), Root.IsValid());
	if (Root.IsValid() == false)
	{
		Asset->MarkAsGarbage();
		return false;
	}

	TestEqual(TEXT("Format version"), Root->GetStringField(TEXT("format")), FString(FFancySidecarExporter::FormatVersion));
	TestEqual(TEXT("SoftObject remains unloaded after sidecar export"), Asset->MainIcon.Get(), static_cast<UTexture2D*>(nullptr));

	const TSharedPtr<FJsonObject>& TypesObj = Root->GetObjectField(TEXT("types"));
	const FString AssetClassPath = UFancyExportTestDataAsset::StaticClass()->GetPathName();
	const FString InnerStructPath = FFancyExportTestInnerStruct::StaticStruct()->GetPathName();
	const FString SubEffectClassPath = UFancyExportTestSubEffect::StaticClass()->GetPathName();

	TestTrue(TEXT("types contains root DA class"), TypesObj->HasField(AssetClassPath));
	TestTrue(TEXT("types contains inner struct"), TypesObj->HasField(InnerStructPath));
	TestTrue(TEXT("types auto-collects Instanced $class"), TypesObj->HasField(SubEffectClassPath));

	const TSharedPtr<FJsonObject>& RootFields = TypesObj->GetObjectField(AssetClassPath)->GetObjectField(TEXT("fields"));
	TestTrue(TEXT("Wrapper has showOnlyInnerProperties=true"),
		RootFields->GetObjectField(TEXT("Wrapper"))->GetBoolField(TEXT("showOnlyInnerProperties")));
	TestTrue(TEXT("MainIcon has fancyPreview=true"),
		RootFields->GetObjectField(TEXT("MainIcon"))->GetBoolField(TEXT("fancyPreview")));
	TestTrue(TEXT("HiddenCode has fancyHide=true"),
		RootFields->GetObjectField(TEXT("HiddenCode"))->GetBoolField(TEXT("fancyHide")));
	TestEqual(TEXT("DynamicPayload classified as InstancedStruct"),
		RootFields->GetObjectField(TEXT("DynamicPayload"))->GetStringField(TEXT("propertyType")),
		FString(TEXT("InstancedStruct")));
	TestFalse(TEXT("DynamicPayload has no dangling structType key"),
		RootFields->GetObjectField(TEXT("DynamicPayload"))->HasField(TEXT("structType")));
	TestEqual(TEXT("FixedValues records arrayDim=3"),
		static_cast<int32>(RootFields->GetObjectField(TEXT("FixedValues"))->GetNumberField(TEXT("arrayDim"))),
		3);
	TestEqual(TEXT("WeakIcon classified as WeakObject"),
		RootFields->GetObjectField(TEXT("WeakIcon"))->GetStringField(TEXT("propertyType")),
		FString(TEXT("WeakObject")));
	TestFalse(TEXT("WeakIcon does not register previewKind"),
		RootFields->GetObjectField(TEXT("WeakIcon"))->HasField(TEXT("previewKind")));
	TestTrue(TEXT("ReadOnlyIcon schema records isReadOnly=true"),
		RootFields->GetObjectField(TEXT("ReadOnlyIcon"))->GetBoolField(TEXT("isReadOnly")));

	const TSharedPtr<FJsonObject>& InnerFields = TypesObj->GetObjectField(InnerStructPath)->GetObjectField(TEXT("fields"));
	TestEqual(TEXT("Label displayName preserved"),
		InnerFields->GetObjectField(TEXT("Label"))->GetStringField(TEXT("displayName")),
		FString(TEXT("Custom Label")));
	TestEqual(TEXT("BonusValue editCondition preserved"),
		InnerFields->GetObjectField(TEXT("BonusValue"))->GetStringField(TEXT("editCondition")),
		FString(TEXT("bEnableBonus")));
	TestTrue(TEXT("BonusValue editConditionHides preserved"),
		InnerFields->GetObjectField(TEXT("BonusValue"))->GetBoolField(TEXT("editConditionHides")));

	const TArray<TSharedPtr<FJsonValue>>& AssetsArr = Root->GetArrayField(TEXT("assets"));
	TestEqual(TEXT("assets count == 1"), AssetsArr.Num(), 1);
	const TSharedPtr<FJsonObject>& AssetEntry = AssetsArr[0]->AsObject();
	const TSharedPtr<FJsonObject>& InstancedClasses = AssetEntry->GetObjectField(TEXT("instancedClasses"));
	const TSharedPtr<FJsonObject>& Thumbnails = AssetEntry->GetObjectField(TEXT("thumbnails"));

	TestEqual(TEXT("Effects[0] $class path matches"),
		InstancedClasses->GetStringField(TEXT("Effects[0]")),
		SubEffectClassPath);
	TestTrue(TEXT("Root preview path MainIcon recorded"), Thumbnails->HasField(TEXT("MainIcon")));
	TestFalse(TEXT("CPF_EditConst ReadOnlyIcon excluded from instance thumbnails to match DataBridge export"),
		Thumbnails->HasField(TEXT("ReadOnlyIcon")));
	TestTrue(TEXT("Nested Instanced preview path Effects[0].SubIcon recorded"), Thumbnails->HasField(TEXT("Effects[0].SubIcon")));
	TestTrue(TEXT("Special dotted map key uses DataBridge quoting IconByKey[\"Stat.Attack\"]"),
		Thumbnails->HasField(TEXT("IconByKey[\"Stat.Attack\"]")));

	SubEffect->MarkAsGarbage();
	Asset->MarkAsGarbage();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FFancyExportSaveHookFilteringTest,
	"FancyDetails.Export.SaveHookFiltering",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFancyExportSaveHookFilteringTest::RunTest(const FString& Parameters)
{
	UPackage* ContentPkg = CreatePackage(TEXT("/Game/FancyDetailsExportTestTempPkg"));
	ContentPkg->SetFlags(RF_Transient);

	// 1. 일반 에디터 저장(성공) -> 허용
	{
		FObjectSaveContextData NormalData;
		NormalData.TargetPlatform = nullptr;
		NormalData.bProceduralSave = false;
		NormalData.SaveFlags = SAVE_None;
		NormalData.bSaveSucceeded = true;
		FObjectPostSaveContext NormalCtx(NormalData);
		TestTrue(TEXT("Normal succeeded content package save is allowed"),
			FFancyDetailsExportModule::ShouldAutoExportOnPackageSave(ContentPkg, NormalCtx, /*bAllowDuringAutomationTest*/ true));
	}

	// 2. 저장 실패 -> 차단
	{
		FObjectSaveContextData FailedData;
		FailedData.bSaveSucceeded = false;
		FObjectPostSaveContext FailedCtx(FailedData);
		TestFalse(TEXT("Failed save is filtered out"),
			FFancyDetailsExportModule::ShouldAutoExportOnPackageSave(ContentPkg, FailedCtx, true));
	}

	// 3. Cooking 저장 -> 차단
	{
		FObjectSaveContextData CookData;
		CookData.bSaveSucceeded = true;
		CookData.TargetPlatform = reinterpret_cast<const ITargetPlatform*>(0x1);
		FObjectPostSaveContext CookCtx(CookData);
		TestFalse(TEXT("Cooking save is filtered out"),
			FFancyDetailsExportModule::ShouldAutoExportOnPackageSave(ContentPkg, CookCtx, true));
	}

	// 4. ProceduralSave -> 차단
	{
		FObjectSaveContextData ProcData;
		ProcData.bSaveSucceeded = true;
		ProcData.bProceduralSave = true;
		FObjectPostSaveContext ProcCtx(ProcData);
		TestFalse(TEXT("Procedural save is filtered out"),
			FFancyDetailsExportModule::ShouldAutoExportOnPackageSave(ContentPkg, ProcCtx, true));
	}

	// 5. Autosave -> 차단
	{
		FObjectSaveContextData AutoData;
		AutoData.bSaveSucceeded = true;
		AutoData.SaveFlags = SAVE_FromAutosave;
		FObjectPostSaveContext AutoCtx(AutoData);
		TestFalse(TEXT("Autosave is filtered out"),
			FFancyDetailsExportModule::ShouldAutoExportOnPackageSave(ContentPkg, AutoCtx, true));
	}

	// 6. Transient / Temp 패키지 -> 차단
	{
		FObjectSaveContextData NormalData;
		NormalData.bSaveSucceeded = true;
		FObjectPostSaveContext NormalCtx(NormalData);
		TestFalse(TEXT("Transient package is filtered out"),
			FFancyDetailsExportModule::ShouldAutoExportOnPackageSave(GetTransientPackage(), NormalCtx, true));
	}

	ContentPkg->MarkAsGarbage();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FFancyExportPerformanceBudgetTest,
	"FancyDetails.Export.PerformanceBudget",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFancyExportPerformanceBudgetTest::RunTest(const FString& Parameters)
{
	constexpr int32 AssetCount = 20;
	TArray<TStrongObjectPtr<UFancyExportTestDataAsset>> OwnedAssets;
	TArray<const UObject*> AssetPtrs;
	OwnedAssets.Reserve(AssetCount);
	AssetPtrs.Reserve(AssetCount);

	for (int32 i = 0; i < AssetCount; ++i)
	{
		UFancyExportTestDataAsset* Asset = NewObject<UFancyExportTestDataAsset>(GetTransientPackage(), NAME_None, RF_Transient);
		Asset->Wrapper.Label = FString::Printf(TEXT("Item_%d"), i);
		for (int32 j = 0; j < 4; ++j)
		{
			UFancyExportTestSubEffect* Sub = NewObject<UFancyExportTestSubEffect>(Asset, NAME_None, RF_Transient);
			Sub->EffectName = FName(*FString::Printf(TEXT("Eff_%d"), j));
			Asset->Effects.Add(Sub);
		}
		OwnedAssets.Emplace(Asset);
		AssetPtrs.Add(Asset);
	}

	FFancySidecarExportOptions Options;
	Options.bExtractThumbnails = false;
	Options.bIncludeLayoutSummary = true;
	Options.bIncludeValidation = false;

	// 1. 단일 DA 저장 훅 경로 측정 (JSON 직렬화 + 디스크 쓰기 포함 <= 5ms)
	const FString SingleOutFile = FPaths::ProjectSavedDir() / TEXT("FancyDetailsExports") / TEXT("_TestPerf") / TEXT("single.ui.json");
	FFancySidecarExportStats SingleStats;
	const UObject* SingleArr[] = { AssetPtrs[0] };
	TestTrue(TEXT("Single DA ExportAssetsToFile succeeded"),
		FFancySidecarExporter::ExportAssetsToFile(SingleArr, SingleOutFile, Options, &SingleStats));
	AddInfo(FString::Printf(TEXT("Single DA end-to-end sidecar export: %.3f ms"), SingleStats.ElapsedMilliseconds));
	TestTrue(TEXT("Single DA end-to-end sidecar export <= 5.0ms"), SingleStats.ElapsedMilliseconds <= 5.0);

	// 2. 배치 20개 DA 평균 지연 측정 (직렬화 + 디스크 쓰기 포함 <= 5ms/DA)
	const FString BatchOutFile = FPaths::ProjectSavedDir() / TEXT("FancyDetailsExports") / TEXT("_TestPerf") / TEXT("perf.ui.json");
	FFancySidecarExportStats BatchStats;
	TestTrue(TEXT("Batch ExportAssetsToFile succeeded"),
		FFancySidecarExporter::ExportAssetsToFile(AssetPtrs, BatchOutFile, Options, &BatchStats));

	const double MsPerAsset = (BatchStats.ExportedAssetCount > 0)
		? (BatchStats.ElapsedMilliseconds / static_cast<double>(BatchStats.ExportedAssetCount))
		: 999.0;
	AddInfo(FString::Printf(TEXT("Sidecar export perf (incl. serialize+disk): %.3f ms total / %d assets = %.3f ms/DA"),
		BatchStats.ElapsedMilliseconds, BatchStats.ExportedAssetCount, MsPerAsset));
	TestTrue(TEXT("Average sidecar export time per DA <= 5.0ms"), MsPerAsset <= 5.0);

	IFileManager::Get().DeleteDirectory(*(FPaths::ProjectSavedDir() / TEXT("FancyDetailsExports") / TEXT("_TestPerf")), false, true);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FFancyExportThumbnailTwoStageHeadlessTest,
	"FancyDetails.Export.ThumbnailTwoStageHeadless",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFancyExportThumbnailTwoStageHeadlessTest::RunTest(const FString& Parameters)
{
	const FString TempThumbDir = FPaths::ProjectSavedDir() / TEXT("FancyDetailsExports") / TEXT("_TestThumbs");
	IFileManager::Get().MakeDirectory(*TempThumbDir, true);

	FFancyThumbnailExtractOptions Opts;
	Opts.OutputDirectory = TempThumbDir;
	Opts.RelativeSubDir = TEXT("thumbnails");
	Opts.bAllowRenderFallback = true;
	Opts.bWritePngToDisk = true;

	FFancyThumbnailExtractor Extractor;

	// 1. 미존재 에셋 -> Missing, 무크래시
	FFancyThumbnailExtractResult MissingResult;
	TestFalse(TEXT("Missing asset returns false"),
		Extractor.ExtractForAssetPath(FSoftObjectPath(TEXT("/Game/DoesNotExist_FancyDetailsTest/T_None.T_None")), Opts, MissingResult));
	TestEqual(TEXT("Missing asset status is Missing"), MissingResult.Status, EFancyThumbnailExtractStatus::Missing);

	// 2. 네이티브 C++ 클래스(/Script/...) -> 썸네일 대상 외 Missing 조기 반환
	FSoftObjectPath ResolvedNative;
	TestFalse(TEXT("Native /Script/ class rejected by ResolveThumbnailTargetPath"),
		FFancyThumbnailExtractor::ResolveThumbnailTargetPath(FSoftObjectPath(AActor::StaticClass()), ResolvedNative));
	FFancyThumbnailExtractResult NativeResult;
	TestFalse(TEXT("Native class thumbnail returns false"),
		Extractor.ExtractForAssetPath(FSoftObjectPath(AActor::StaticClass()), Opts, NativeResult));
	TestEqual(TEXT("Native class status is Missing"), NativeResult.Status, EFancyThumbnailExtractStatus::Missing);

	// 3. BP GeneratedClass("_C") -> UBlueprint 에셋 경로로 정규화 확인
	FSoftObjectPath ResolvedBP;
	TestTrue(TEXT("BP _C path resolved to UBlueprint path"),
		FFancyThumbnailExtractor::ResolveThumbnailTargetPath(
			FSoftObjectPath(TEXT("/Game/SynchroPost/BP_SampleActor.BP_SampleActor_C")),
			ResolvedBP));
	TestEqual(TEXT("Normalized BP path strips _C"),
		ResolvedBP.ToString(),
		FString(TEXT("/Game/SynchroPost/BP_SampleActor.BP_SampleActor")));

	// 4. 내장 썸네일이 없는 실존 메모리 객체 -> 헤드리스에서 SkippedHeadless (크래시 0)
	if (FFancyThumbnailExtractor::CanUseRenderFallback() == false)
	{
		UFancyExportTestDataAsset* NoThumbAsset = NewObject<UFancyExportTestDataAsset>(GetTransientPackage(), NAME_None, RF_Transient);
		FFancyThumbnailExtractResult SkippedRes;
		TestFalse(TEXT("In-memory object without cached thumbnail returns false in headless"),
			Extractor.ExtractForAssetPath(FSoftObjectPath(NoThumbAsset), Opts, SkippedRes));
		TestEqual(TEXT("Status is SkippedHeadless in -nullrhi"),
			SkippedRes.Status,
			EFancyThumbnailExtractStatus::SkippedHeadless);
		NoThumbAsset->MarkAsGarbage();
	}

	// 5. 인메모리 생성 FObjectThumbnail PNG 인코딩 검증 (BGRA8 -> PNG 시그니처 89 50 4E 47)
	FObjectThumbnail SyntheticThumb;
	SyntheticThumb.SetImageSize(4, 4);
	TArray<uint8>& RawData = SyntheticThumb.AccessImageData();
	RawData.SetNumUninitialized(4 * 4 * 4);
	for (int32 i = 0; i < 4 * 4 * 4; i += 4)
	{
		RawData[i + 0] = 64;
		RawData[i + 1] = 128;
		RawData[i + 2] = 255;
		RawData[i + 3] = 255;
	}

	TArray64<uint8> PngBytes;
	int32 OutW = 0;
	int32 OutH = 0;
	TestTrue(TEXT("EncodeThumbnailToPng succeeds for synthetic BGRA8 thumbnail"),
		FFancyThumbnailExtractor::EncodeThumbnailToPng(SyntheticThumb, PngBytes, OutW, OutH));
	TestEqual(TEXT("Encoded width == 4"), OutW, 4);
	TestEqual(TEXT("Encoded height == 4"), OutH, 4);
	TestTrue(TEXT("PNG signature matches"),
		PngBytes.Num() > 8 && PngBytes[0] == 0x89 && PngBytes[1] == 0x50 && PngBytes[2] == 0x4E && PngBytes[3] == 0x47);

	// 6. 프로젝트 Texture2D 내장 썸네일 1순위 추출 + 옵션 변경 시 캐시 분리 확인
	IAssetRegistry& AssetRegistry = IAssetRegistry::GetChecked();
	AssetRegistry.SearchAllAssets(true);

	FARFilter TexFilter;
	TexFilter.ClassPaths.Add(UTexture2D::StaticClass()->GetClassPathName());
	TexFilter.PackagePaths.Add(FName(TEXT("/Game")));
	TexFilter.bRecursivePaths = true;

	TArray<FAssetData> Textures;
	AssetRegistry.GetAssets(TexFilter, Textures);

	int32 ExtractedCount = 0;
	int32 CheckedCount = 0;
	for (const FAssetData& TexAsset : Textures)
	{
		if (CheckedCount >= 10)
		{
			break;
		}
		++CheckedCount;

		// 먼저 bWritePngToDisk=false로 점검 후 bWritePngToDisk=true로 호출해도 캐시가 디스크 기록을 스킵하지 않아야 한다.
		FFancyThumbnailExtractOptions DryOpts = Opts;
		DryOpts.bWritePngToDisk = false;
		FFancyThumbnailExtractResult DryRes;
		bool bDryCacheHit = false;
		if (Extractor.ExtractForAssetPath(TexAsset.GetSoftObjectPath(), DryOpts, DryRes, &bDryCacheHit))
		{
			TestFalse(TEXT("First check is not a cache hit"), bDryCacheHit);
			TestTrue(TEXT("Dry extract does not populate disk path"), DryRes.AbsoluteFilePath.IsEmpty());

			FFancyThumbnailExtractResult DiskRes;
			bool bDiskCacheHit = false;
			TestTrue(TEXT("Subsequent write-enabled extract succeeds"),
				Extractor.ExtractForAssetPath(TexAsset.GetSoftObjectPath(), Opts, DiskRes, &bDiskCacheHit));
			TestFalse(TEXT("Option change bypasses previous dry cache entry"), bDiskCacheHit);
			TestEqual(TEXT("Package thumbnail extracted without GPU"), DiskRes.Status, EFancyThumbnailExtractStatus::ExtractedFromPackage);
			TestTrue(TEXT("Extracted PNG file exists on disk"), FPaths::FileExists(DiskRes.AbsoluteFilePath));

			TArray<uint8> LoadedBytes;
			if (FFileHelper::LoadFileToArray(LoadedBytes, *DiskRes.AbsoluteFilePath))
			{
				TestTrue(TEXT("Disk file has valid PNG header"),
					LoadedBytes.Num() > 8 && LoadedBytes[0] == 0x89 && LoadedBytes[1] == 0x50 && LoadedBytes[2] == 0x4E && LoadedBytes[3] == 0x47);
			}

			// 동일 옵션 재호출 시 캐시 히트
			FFancyThumbnailExtractResult RepeatRes;
			bool bRepeatHit = false;
			TestTrue(TEXT("Repeated identical call succeeds"),
				Extractor.ExtractForAssetPath(TexAsset.GetSoftObjectPath(), Opts, RepeatRes, &bRepeatHit));
			TestTrue(TEXT("Repeated identical call hits cache"), bRepeatHit);

			++ExtractedCount;
			break;
		}
	}

	if (Textures.Num() > 0)
	{
		TestTrue(TEXT("At least one project Texture2D package thumbnail extracted in headless mode"), ExtractedCount > 0);
	}

	AddInfo(FString::Printf(TEXT("Checked %d project Texture2D assets in headless mode, extracted %d package thumbnails (CanUseRenderFallback=%s)"),
		CheckedCount, ExtractedCount, FFancyThumbnailExtractor::CanUseRenderFallback() ? TEXT("true") : TEXT("false")));

	IFileManager::Get().DeleteDirectory(*TempThumbDir, false, true);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

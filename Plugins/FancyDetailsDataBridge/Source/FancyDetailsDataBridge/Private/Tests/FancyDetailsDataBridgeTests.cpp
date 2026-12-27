#include "Core/FancyDetailsContext.h"
#include "DataBridgePipeline.h"
#include "DataBridgeRegistry.h"
#include "DataBridgeTypes.h"
#include "Dom/JsonObject.h"
#include "Editor.h"
#include "Engine/Blueprint.h"
#include "FancyDataBridgeDryRunSession.h"
#include "FancyDetailsDataBridgeModule.h"
#include "FancyDetailsDataBridgeTestTypes.h"
#include "FancyDetailsEditorModule.h"
#include "FancySidecarExporter.h"
#include "Interfaces/DataBridgeFormat.h"
#include "Misc/AutomationTest.h"
#include "ToolMenus.h"
#include "UObject/Package.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FFancyBridgePathContractParityTest,
	"FancyDetails.DataBridge.PathContractParity",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFancyBridgePathContractParityTest::RunTest(const FString& Parameters)
{
	UPackage* TestPkg = CreatePackage(TEXT("/Temp/FancyBridgeParityPkg"));
	TestPkg->SetFlags(RF_Transient);

	UFancyBridgeTestDataAsset* Asset = NewObject<UFancyBridgeTestDataAsset>(
		TestPkg, FName(TEXT("FancyBridgeParityPkg")), RF_Public | RF_Standalone | RF_Transient);
	Asset->Title = TEXT("FireSlash");
	Asset->Power = 75;

	const FSoftObjectPath FakeTexPath(TEXT("/Game/FancyBridgeFake/T_Icon.T_Icon"));
	const FSoftObjectPath FakeTexPathB(TEXT("/Game/FancyBridgeFake/T_IconB.T_IconB"));
	Asset->Wrapped.WrappedIcon = TSoftObjectPtr<UTexture2D>(FakeTexPath);
	Asset->FixedIcons[1] = TSoftObjectPtr<UTexture2D>(FakeTexPath);
	Asset->IconByKey.Add(TEXT("Stat.Attack"), TSoftObjectPtr<UTexture2D>(FakeTexPath));
	Asset->IconByEnum.Add(EFancyBridgeTestKeyEnum::Beta, TSoftObjectPtr<UTexture2D>(FakeTexPath));
	Asset->IconByInt.Add(7, TSoftObjectPtr<UTexture2D>(FakeTexPath));
	// SoftObjectPtr 맵에 null 키를 섞으면 DataBridgeExportWalker는 [Index].key/.value 배열 형식으로 내보낸다.
	Asset->IconBySoftKey.Add(TSoftObjectPtr<UTexture2D>(), TSoftObjectPtr<UTexture2D>(FakeTexPathB));
	Asset->IconSet.Add(TSoftObjectPtr<UTexture2D>(FakeTexPath));

	UFancyBridgeTestSubObject* Sub = NewObject<UFancyBridgeTestSubObject>(Asset, NAME_None, RF_Transient);
	Sub->Label = TEXT("Burn");
	Sub->SubIcon = TSoftObjectPtr<UTexture2D>(FakeTexPath);
	Asset->Effects.Add(Sub);

	// 1. DataBridge Export
	FDataBridgeContext ExportCtx;
	UObject* MutableAssets[] = { Asset };
	TSharedPtr<FDataBridgeObject> DbRoot = FDataBridgePipeline::Export(MutableAssets, ExportCtx);
	TestTrue(TEXT("DataBridge Export succeeds"), DbRoot.IsValid() && ExportCtx.HasErrors() == false);
	if (DbRoot.IsValid() == false)
	{
		Asset->MarkAsGarbage();
		return false;
	}

	// 2. FancyDetailsExport Sidecar
	FFancySidecarExportOptions SidecarOpts;
	SidecarOpts.bExtractThumbnails = false;
	const UObject* ConstAssets[] = { Asset };
	TSharedPtr<FJsonObject> UiRoot = FFancySidecarExporter::BuildSidecarJson(ConstAssets, SidecarOpts);
	TestTrue(TEXT("Sidecar BuildSidecarJson succeeds"), UiRoot.IsValid());
	if (UiRoot.IsValid() == false)
	{
		Asset->MarkAsGarbage();
		return false;
	}

	const TSharedPtr<FJsonObject>& DbAsset = DbRoot->GetArrayField(DataBridge::Keys::Assets)[0]->AsObject();
	const TSharedPtr<FJsonObject>& UiAsset = UiRoot->GetArrayField(TEXT("assets"))[0]->AsObject();

	// path / class 1:1 계약 일치
	TestEqual(TEXT("Asset path matches DataBridge"), UiAsset->GetStringField(TEXT("path")), DbAsset->GetStringField(DataBridge::Keys::Path));
	TestEqual(TEXT("Asset class matches DataBridge"), UiAsset->GetStringField(TEXT("class")), DbAsset->GetStringField(DataBridge::Keys::Class));

	const TSharedPtr<FJsonObject>& DbData = DbAsset->GetObjectField(DataBridge::Keys::Data);
	const TSharedPtr<FJsonObject>& DbEffect0 = DbData->GetArrayField(TEXT("Effects"))[0]->AsObject();
	const FString DbSubClass = DbEffect0->GetStringField(DataBridge::Keys::InstancedClass);
	const TSharedPtr<FJsonObject>& UiInstanced = UiAsset->GetObjectField(TEXT("instancedClasses"));
	const TSharedPtr<FJsonObject>& UiThumbs = UiAsset->GetObjectField(TEXT("thumbnails"));

	// Instanced $class 경로 1:1 계약
	TestEqual(TEXT("Effects[0] $class matches DataBridge"), UiInstanced->GetStringField(TEXT("Effects[0]")), DbSubClass);

	// ShowOnlyInnerProperties 래퍼 경로 (JSON은 실제 프로퍼티 경로 Wrapped.WrappedIcon 유지)
	TestTrue(TEXT("ShowOnlyInnerProperties wrapper path Wrapped.WrappedIcon matches DataBridge"),
		UiThumbs->HasField(TEXT("Wrapped.WrappedIcon")));
	TestEqual(TEXT("Wrapped.WrappedIcon assetPath matches DataBridge"),
		UiThumbs->GetObjectField(TEXT("Wrapped.WrappedIcon"))->GetStringField(TEXT("assetPath")),
		DbData->GetObjectField(TEXT("Wrapped"))->GetStringField(TEXT("WrappedIcon")));

	// C 고정 배열 ArrayDim > 1 경로
	TestTrue(TEXT("Fixed array path FixedIcons[1] matches DataBridge"), UiThumbs->HasField(TEXT("FixedIcons[1]")));

	// TSet 경로
	TestTrue(TEXT("TSet path IconSet[0] matches DataBridge"), UiThumbs->HasField(TEXT("IconSet[0]")));

	// 문자열 맵 특수문자 키(["Stat.Attack"]) 및 Enum 키(.Beta)
	TestEqual(TEXT("MakeKeySegment matches DataBridge::MakeKeySegment"),
		FFancySidecarExporter::MakeKeySegment(TEXT("Stat.Attack")),
		DataBridge::MakeKeySegment(TEXT("Stat.Attack")));
	TestTrue(TEXT("Dotted string map key path IconByKey[\"Stat.Attack\"]"), UiThumbs->HasField(TEXT("IconByKey[\"Stat.Attack\"]")));
	TestTrue(TEXT("Enum map key path IconByEnum.Beta"), UiThumbs->HasField(TEXT("IconByEnum.Beta")));

	// 비문자열 키 맵(int32) 및 null 포함 SoftObject 키 맵 -> [0].value 배열 경로 일치
	TestTrue(TEXT("Non-string int map path IconByInt[0].value matches DataBridge"),
		UiThumbs->HasField(TEXT("IconByInt[0].value")));
	TestEqual(TEXT("IconByInt[0].value matches DataBridge array entry"),
		UiThumbs->GetObjectField(TEXT("IconByInt[0].value"))->GetStringField(TEXT("assetPath")),
		DbData->GetArrayField(TEXT("IconByInt"))[0]->AsObject()->GetStringField(DataBridge::Keys::MapValue));

	TestTrue(TEXT("Map with null SoftObject key falls back to IconBySoftKey[0].value matching DataBridge"),
		UiThumbs->HasField(TEXT("IconBySoftKey[0].value")));
	TestEqual(TEXT("IconBySoftKey[0].value matches DataBridge array entry"),
		UiThumbs->GetObjectField(TEXT("IconBySoftKey[0].value"))->GetStringField(TEXT("assetPath")),
		DbData->GetArrayField(TEXT("IconBySoftKey"))[0]->AsObject()->GetStringField(DataBridge::Keys::MapValue));

	TestEqual(TEXT("Sidecar Instanced sub thumbnail assetPath matches DataBridge string"),
		UiThumbs->GetObjectField(TEXT("Effects[0].SubIcon"))->GetStringField(TEXT("assetPath")),
		DbEffect0->GetStringField(TEXT("SubIcon")));

	Sub->MarkAsGarbage();
	Asset->ClearFlags(RF_Public | RF_Standalone);
	Asset->Rename(nullptr, GetTransientPackage(), REN_DontCreateRedirectors | REN_NonTransactional | REN_DoNotDirty);
	Asset->MarkAsGarbage();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FFancyBridgeDryRunStaleGuardAndCommitUndoTest,
	"FancyDetails.DataBridge.DryRunStaleGuardAndCommitUndo",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFancyBridgeDryRunStaleGuardAndCommitUndoTest::RunTest(const FString& Parameters)
{
	const FString PkgName = TEXT("/Temp/FancyBridgeStaleTestAsset");
	const FString AssetName = TEXT("FancyBridgeStaleTestAsset");
	UPackage* TestPkg = CreatePackage(*PkgName);
	TestPkg->SetFlags(RF_Transient);

	if (UObject* OldObj = FindObject<UObject>(TestPkg, *AssetName))
	{
		OldObj->ClearFlags(RF_Public | RF_Standalone);
		OldObj->Rename(nullptr, GetTransientPackage(), REN_DontCreateRedirectors | REN_NonTransactional | REN_DoNotDirty);
		OldObj->MarkAsGarbage();
	}

	UFancyBridgeTestDataAsset* Asset = NewObject<UFancyBridgeTestDataAsset>(
		TestPkg, FName(*AssetName), RF_Public | RF_Standalone | RF_Transactional);
	Asset->Title = TEXT("InitialTitle");
	Asset->Power = 10;

	const FString PatchJson = FString::Printf(
		TEXT("{\"format\":\"databridge/1\",\"assets\":[{\"path\":\"%s\",\"class\":\"%s\",\"data\":{\"Title\":\"PatchedTitle\",\"Power\":99}}]}"),
		*PkgName,
		*UFancyBridgeTestDataAsset::StaticClass()->GetPathName());

	FFancyDataBridgeDryRunSession Session;
	TestTrue(TEXT("Initial Rehearse succeeds"), Session.RehearseFromJsonString(PatchJson, TEXT("test-patch")));
	TestTrue(TEXT("Session can commit after rehearse"), Session.CanCommit());
	TestTrue(TEXT("Changes list is populated"), Session.GetChanges().Num() >= 2);
	TestEqual(TEXT("Rehearse did not modify real asset"), Asset->Power, 10);

	// 1. Rehearse와 Commit 사이에 누군가 에셋을 수정 -> Stale 감지 및 Commit 차단
	Asset->Power = 42;
	TArray<FString> StaleReasons;
	TestTrue(TEXT("HasStaleTargets detects post-rehearse modification"), Session.HasStaleTargets(StaleReasons));
	TestTrue(TEXT("At least one stale reason reported"), StaleReasons.Num() > 0);

	FDataBridgeContext BlockedCtx;
	TestFalse(TEXT("TryCommit is blocked when target is stale"), Session.TryCommit(StaleReasons, BlockedCtx));
	TestEqual(TEXT("Stale-blocked Commit did not overwrite asset"), Asset->Power, 42);
	TestEqual(TEXT("Stale-blocked Commit kept original title"), Asset->Title, FString(TEXT("InitialTitle")));

	// 2. 실패 주입으로 Commit 롤백 시 세션이 Committed로 오표시되지 않고 원복되는지 검증
	TestTrue(TEXT("Fresh Rehearse succeeds before injected failure"), Session.RehearseFromJsonString(PatchJson, TEXT("test-patch-fail")));
	FDataBridgePipeline::bFailNextCommitForTest = true;
	FDataBridgeContext FailCommitCtx;
	StaleReasons.Reset();
	TestFalse(TEXT("Injected failure makes TryCommit return false"), Session.TryCommit(StaleReasons, FailCommitCtx));
	TestFalse(TEXT("Failed Commit does not mark session committed"), Session.GetIsCommitted());
	TestTrue(TEXT("Failed Commit leaves session re-committable or retryable"), Session.CanCommit());
	TestEqual(TEXT("Rolled back Power remains 42"), Asset->Power, 42);

	// 3. 정상 Commit 성공 + Undo 복원 확인
	FDataBridgeContext CommitCtx;
	StaleReasons.Reset();
	TestTrue(TEXT("Fresh TryCommit succeeds"), Session.TryCommit(StaleReasons, CommitCtx));
	TestEqual(TEXT("Committed Title applied"), Asset->Title, FString(TEXT("PatchedTitle")));
	TestEqual(TEXT("Committed Power applied"), Asset->Power, 99);
	TestFalse(TEXT("Duplicate commit is prevented after success"), Session.CanCommit());

	if (GEditor != nullptr && GEditor->Trans != nullptr)
	{
		const bool bUndone = GEditor->UndoTransaction(/*bCanRedo*/ false);
		TestTrue(TEXT("Undo after Commit succeeds"), bUndone);
		TestEqual(TEXT("Undo restored Power to 42"), Asset->Power, 42);
		TestEqual(TEXT("Undo restored Title to InitialTitle"), Asset->Title, FString(TEXT("InitialTitle")));
	}

	// 4. Create 항목 Stale 차단: Rehearse 이후 동일 패키지에 타 에셋이 생기면 Stale 차단
	const FString CreatePkgName = TEXT("/Temp/FancyBridgeCreateStalePkg");
	if (UPackage* OldCreatePkg = FindPackage(nullptr, *CreatePkgName))
	{
		if (UObject* OldCreateAsset = OldCreatePkg->FindAssetInPackage())
		{
			OldCreateAsset->ClearFlags(RF_Public | RF_Standalone);
			OldCreateAsset->Rename(nullptr, GetTransientPackage(), REN_DontCreateRedirectors | REN_NonTransactional | REN_DoNotDirty);
			OldCreateAsset->MarkAsGarbage();
		}
	}

	const FString CreateJson = FString::Printf(
		TEXT("{\"format\":\"databridge/1\",\"assets\":[{\"path\":\"%s\",\"class\":\"%s\",\"data\":{\"Title\":\"NewAsset\",\"Power\":5}}]}"),
		*CreatePkgName,
		*UFancyBridgeTestDataAsset::StaticClass()->GetPathName());

	FFancyDataBridgeDryRunSession CreateSession;
	TestTrue(TEXT("Create Rehearse succeeds"), CreateSession.RehearseFromJsonString(CreateJson, TEXT("create-patch")));
	UPackage* IntruderPkg = CreatePackage(*CreatePkgName);
	IntruderPkg->SetFlags(RF_Transient);
	UFancyBridgeTestDataAsset* Intruder = NewObject<UFancyBridgeTestDataAsset>(
		IntruderPkg, FName(TEXT("DifferentAssetName")), RF_Public | RF_Standalone);

	TArray<FString> CreateStaleReasons;
	TestTrue(TEXT("Create HasStaleTargets blocks package occupied by another in-memory asset"),
		CreateSession.HasStaleTargets(CreateStaleReasons));
	FDataBridgeContext CreateBlockedCtx;
	TestFalse(TEXT("Create TryCommit is blocked when target package became occupied"),
		CreateSession.TryCommit(CreateStaleReasons, CreateBlockedCtx));

	Intruder->ClearFlags(RF_Public | RF_Standalone);
	Intruder->Rename(nullptr, GetTransientPackage(), REN_DontCreateRedirectors | REN_NonTransactional | REN_DoNotDirty);
	Intruder->MarkAsGarbage();

	Asset->ClearFlags(RF_Public | RF_Standalone);
	Asset->Rename(nullptr, GetTransientPackage(), REN_DontCreateRedirectors | REN_NonTransactional | REN_DoNotDirty);
	Asset->MarkAsGarbage();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FFancyBridgeToolbarAndBPCDOGuardTest,
	"FancyDetails.DataBridge.ToolbarAndBPCDOGuard",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFancyBridgeToolbarAndBPCDOGuardTest::RunTest(const FString& Parameters)
{
	// 1. 일반 에셋 컨텍스트 -> Export 허용 (UObject::IsAsset()은 비-Transient 패키지 + RF_Public|RF_Standalone 필요)
	UPackage* AssetPkg = CreatePackage(TEXT("/Temp/FancyBridgeToolbarAssetPkg"));
	AssetPkg->ClearFlags(RF_Transient);
	if (UObject* OldObj = FindObject<UObject>(AssetPkg, TEXT("FancyBridgeToolbarAssetPkg")))
	{
		OldObj->ClearFlags(RF_Public | RF_Standalone);
		OldObj->Rename(nullptr, GetTransientPackage(), REN_DontCreateRedirectors | REN_NonTransactional | REN_DoNotDirty);
		OldObj->MarkAsGarbage();
	}
	UFancyBridgeTestDataAsset* Asset = NewObject<UFancyBridgeTestDataAsset>(
		AssetPkg, FName(TEXT("FancyBridgeToolbarAssetPkg")), RF_Public | RF_Standalone);

	TSharedRef<FFancyDetailsContext> AssetCtx = MakeShared<FFancyDetailsContext>();
	AssetCtx->SetTargetObject(Asset);
	TestTrue(TEXT("Content DataAsset allows DataBridge Export"),
		FFancyDetailsDataBridgeModule::CanExportContext(&AssetCtx.Get()));

	// 2. 비에셋(Transient, RF_Public|RF_Standalone 없음) -> Export 차단
	UFancyBridgeTestDataAsset* NonAsset = NewObject<UFancyBridgeTestDataAsset>(GetTransientPackage(), NAME_None, RF_Transient);
	TSharedRef<FFancyDetailsContext> NonAssetCtx = MakeShared<FFancyDetailsContext>();
	NonAssetCtx->SetTargetObject(NonAsset);
	FText NonAssetReason;
	TestFalse(TEXT("Non-asset object disables DataBridge Export"),
		FFancyDetailsDataBridgeModule::CanExportContext(&NonAssetCtx.Get(), &NonAssetReason));
	TestFalse(TEXT("Disabled reason is provided"), NonAssetReason.IsEmpty());

	// 3. Blueprint CDO 어댑터 활성 -> Export 차단 (DataBridge 제약)
	UBlueprint* FakeBP = NewObject<UBlueprint>(GetTransientPackage(), NAME_None, RF_Transient);
	FakeBP->ParentClass = UFancyBridgeTestDataAsset::StaticClass();
	FakeBP->GeneratedClass = UFancyBridgeTestDataAsset::StaticClass();

	TSharedRef<FFancyDetailsContext> BpCtx = MakeShared<FFancyDetailsContext>();
	BpCtx->SetTargetObject(FakeBP);
	TestTrue(TEXT("BP CDO adapter is active"), BpCtx->IsBlueprintCDOAdapterActive());
	FText BpDisabledReason;
	TestFalse(TEXT("BP CDO adapter disables DataBridge Export"),
		FFancyDetailsDataBridgeModule::CanExportContext(&BpCtx.Get(), &BpDisabledReason));
	TestFalse(TEXT("BP CDO disabled reason is provided"), BpDisabledReason.IsEmpty());
	TestTrue(TEXT("BP CDO still allows Describe"),
		FFancyDetailsDataBridgeModule::CanDescribeContext(&BpCtx.Get()));

	// 4. UToolMenus("FancyDetails.Toolbar")에 브릿지 확장이 등록되었는지 확인
	if (FFancyDetailsEditorModule::IsAvailable())
	{
		FFancyDetailsEditorModule::Get().EnsureToolbarMenuRegistered();
	}
	if (FFancyDetailsDataBridgeModule::IsAvailable())
	{
		FFancyDetailsDataBridgeModule::Get().RegisterToolbarExtensions();
	}

	if (UToolMenus* ToolMenus = UToolMenus::TryGet())
	{
		UToolMenu* Toolbar = ToolMenus->FindMenu(FFancyDetailsEditorModule::ToolbarMenuName);
		TestTrue(TEXT("FancyDetails.Toolbar exists"), Toolbar != nullptr);
		if (Toolbar != nullptr)
		{
			FToolMenuSection* ToolsSec = Toolbar->FindSection(TEXT("Tools"));
			TestTrue(TEXT("Tools section exists on FancyDetails.Toolbar"), ToolsSec != nullptr);
			if (ToolsSec != nullptr)
			{
				const bool bHasBridgeDynamic = ToolsSec->Blocks.ContainsByPredicate([](const FToolMenuEntry& Entry)
				{
					return Entry.Name == FName(TEXT("FancyDetailsDataBridgeActions"));
				});
				TestTrue(TEXT("FancyDetailsDataBridgeActions dynamic entry registered"), bHasBridgeDynamic);
			}
		}
	}

	Asset->ClearFlags(RF_Public | RF_Standalone);
	Asset->Rename(nullptr, GetTransientPackage(), REN_DontCreateRedirectors | REN_NonTransactional | REN_DoNotDirty);
	Asset->MarkAsGarbage();
	AssetPkg->SetFlags(RF_Transient);
	AssetPkg->MarkAsGarbage();
	NonAsset->MarkAsGarbage();
	FakeBP->MarkAsGarbage();
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

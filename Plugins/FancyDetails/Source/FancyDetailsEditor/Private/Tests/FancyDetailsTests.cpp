#include "AssetRegistry/AssetRegistryModule.h"
#include "Core/FancyDetailsContext.h"
#include "Core/FancyPanelRegistry.h"
#include "Core/FancyPropertyAnalyzer.h"
#include "Core/FancyTheme.h"
#include "DetailsViewStyleKey.h"
#include "Editor.h"
#include "Engine/Blueprint.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "FancyDetailsEditorModule.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "HotReload/FancyStyleHotReloadWatcher.h"
#include "IDetailsView.h"
#include "IDirectoryWatcher.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Modules/ModuleManager.h"
#include "Panels/SFancyDetailsWindow.h"
#include "Panels/SFancyMasterDetailPanel.h"
#include "Panels/SFancyPreview2DPanel.h"
#include "PropertyEditorModule.h"
#include "PropertyHandle.h"
#include "ScopedTransaction.h"
#include "Serialization/FancyStyleSheetSerializer.h"
#include "Style/FancyUIPrimitives.h"
#include "Tests/FancyDetailsTestTypes.h"
#include "UObject/Package.h"
#include "Widgets/Layout/SBox.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace FancyDetailsTestsPrivate
{
	UFancyTestWrapperAsset* CreateWrapperTestAsset()
	{
		UFancyTestWrapperAsset* Asset = NewObject<UFancyTestWrapperAsset>(
			GetTransientPackage(),
			NAME_None,
			RF_Transient | RF_Transactional);

		FFancyTestEntry First;
		First.DisplayName = TEXT("Alpha");
		First.Power = 10;
		First.bEnableBonus = true;
		First.BonusScale = 2.0f;
		First.ExtraPayload.InitializeAs<FFancyTestPayload>();
		First.SubObject = NewObject<UFancyTestSubObject>(Asset, NAME_None, RF_Transient | RF_Transactional);
		First.SubObject->TagName = FName(TEXT("Tag.Alpha"));
		First.SubObject->Multiplier = 1.25f;

		FFancyTestEntry Second;
		Second.DisplayName = TEXT("Beta");
		Second.Power = 20;
		Second.bEnableBonus = false;
		Second.BonusScale = 1.5f;

		Asset->Wrapper.Inner.Entries.Add(First);
		Asset->Wrapper.Inner.Entries.Add(Second);
		return Asset;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FFancyAnalyzerTest,
	"FancyDetails.Analyzer.ShowOnlyInnerPropertiesAndMeta",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFancyAnalyzerTest::RunTest(const FString& Parameters)
{
	const FFancyLayoutModel WrapperModel = FFancyPropertyAnalyzer::AnalyzeClass(UFancyTestWrapperAsset::StaticClass());
	TestEqual(TEXT("언랩 후 Master-Detail 승격 컨테이너는 Entries 1개여야 함"), WrapperModel.Containers.Num(), 1);
	if (WrapperModel.Containers.Num() == 1)
	{
		const FFancyContainerSpec& Spec = WrapperModel.Containers[0];
		TestEqual(TEXT("언랩 체인 경로 확인"), Spec.PropertyChain.ToPathString(), FString(TEXT("Wrapper.Inner.Entries")));
		TestEqual(TEXT("컨테이너 종류는 Array"), static_cast<uint8>(Spec.Kind), static_cast<uint8>(EFancyContainerKind::Array));
		TestEqual(TEXT("TitleProperty 추론 확인"), Spec.TitlePropertyName, FName(TEXT("DisplayName")));
		TestTrue(TEXT("값은 Struct"), Spec.bValueIsStruct);
	}

	const FFancyLayoutModel MapModel = FFancyPropertyAnalyzer::AnalyzeClass(UFancyTestMapAsset::StaticClass());
	TestEqual(TEXT("MapAsset 승격 컨테이너는 4개"), MapModel.Containers.Num(), 4);
	if (MapModel.Containers.Num() >= 2)
	{
		TestEqual(TEXT("첫 컨테이너는 EntryById Map"), MapModel.Containers[0].PropertyChain.ToPathString(), FString(TEXT("EntryById")));
		TestEqual(TEXT("첫 컨테이너 종류는 Map"), static_cast<uint8>(MapModel.Containers[0].Kind), static_cast<uint8>(EFancyContainerKind::Map));
		TestEqual(TEXT("둘째 컨테이너는 강제 승격된 ForcedNameList"), MapModel.Containers[1].PropertyChain.ToPathString(), FString(TEXT("ForcedNameList")));
		TestFalse(TEXT("ForcedNameList 값은 비-Struct"), MapModel.Containers[1].bValueIsStruct);
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FFancyMasterDetailArrayUndoTest,
	"FancyDetails.MasterDetail.ArrayEditUndoAndSync",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFancyMasterDetailArrayUndoTest::RunTest(const FString& Parameters)
{
	UFancyTestWrapperAsset* Asset = FancyDetailsTestsPrivate::CreateWrapperTestAsset();
	TestNotNull(TEXT("테스트 에셋 생성"), Asset);
	if (Asset == nullptr)
	{
		return false;
	}

	FPropertyEditorModule& PropertyEditorModule = FModuleManager::LoadModuleChecked<FPropertyEditorModule>(TEXT("PropertyEditor"));
	FDetailsViewArgs DefaultArgs;
	DefaultArgs.bUpdatesFromSelection = false;
	TSharedRef<IDetailsView> DefaultDetailsView = PropertyEditorModule.CreateDetailView(DefaultArgs);
	DefaultDetailsView->SetObject(Asset);

	TSharedRef<SFancyDetailsWindow> DetailsWindow = SNew(SFancyDetailsWindow)
		.TargetObject(Asset);

	TSharedPtr<SFancyMasterDetailPanel> Panel = DetailsWindow->GetMasterDetailPanel(0);
	TestTrue(TEXT("Master-Detail 패널 생성 확인"), Panel.IsValid());
	if (Panel.IsValid() == false)
	{
		return false;
	}

	TestEqual(TEXT("초기 항목 수 2"), Panel->GetElementCount(), 2);
	TestEqual(TEXT("초기 선택 인덱스 0"), Panel->GetSelectedIndex(), 0);
	TestTrue(TEXT("초기 라벨에 Alpha 포함"), Panel->GetDisplayLabelForIndex(0).Contains(TEXT("Alpha")));

	TSharedPtr<IPropertyHandle> FirstElement = Panel->GetSelectedElementHandle();
	TestTrue(TEXT("선택 요소 핸들 유효"), FirstElement.IsValid() && FirstElement->IsValidHandle());
	if (FirstElement.IsValid())
	{
		TSharedPtr<IPropertyHandle> ExtraPayloadHandle = FirstElement->GetChildHandle(FName(TEXT("ExtraPayload")));
		TSharedPtr<IPropertyHandle> SubObjectHandle = FirstElement->GetChildHandle(FName(TEXT("SubObject")));
		TSharedPtr<IPropertyHandle> BonusScaleHandle = FirstElement->GetChildHandle(FName(TEXT("BonusScale")));
		TestTrue(TEXT("FInstancedStruct 핸들 유효"), ExtraPayloadHandle.IsValid() && ExtraPayloadHandle->IsValidHandle());
		TestTrue(TEXT("Instanced UObject 핸들 유효"), SubObjectHandle.IsValid() && SubObjectHandle->IsValidHandle());
		TestTrue(TEXT("EditConditionHides 핸들 유효"), BonusScaleHandle.IsValid() && BonusScaleHandle->IsValidHandle());
	}

	const int32 InitialPower = Asset->Wrapper.Inner.Entries[0].Power;
	const int32 InitialCallbackCount = Asset->PostEditChangeChainCallCount;

	for (int32 Step = 1; Step <= 10; ++Step)
	{
		TSharedPtr<IPropertyHandle> ElemHandle = Panel->GetSelectedElementHandle();
		TSharedPtr<IPropertyHandle> PowerHandle = ElemHandle.IsValid() ? ElemHandle->GetChildHandle(FName(TEXT("Power"))) : nullptr;
		if (TestTrue(TEXT("Power 핸들 유효"), PowerHandle.IsValid() && PowerHandle->IsValidHandle()) == false)
		{
			return false;
		}

		FScopedTransaction Transaction(FText::FromString(FString::Printf(TEXT("FancyDetails Test Edit %d"), Step)));
		const FPropertyAccess::Result SetResult = PowerHandle->SetValue(InitialPower + Step * 10);
		TestEqual(TEXT("Power 값 설정 성공"), SetResult, FPropertyAccess::Success);
	}

	TestEqual(TEXT("10회 수정 후 최종 Power 값"), Asset->Wrapper.Inner.Entries[0].Power, InitialPower + 100);
	TestTrue(TEXT("PostEditChangeChainProperty 최소 10회 호출"), Asset->PostEditChangeChainCallCount >= InitialCallbackCount + 10);

	const TArray<TWeakObjectPtr<UObject>>& DefaultSelected = DefaultDetailsView->GetSelectedObjects();
	TestEqual(TEXT("기본 DetailsView 대상 유지"), DefaultSelected.Num(), 1);
	if (DefaultSelected.Num() == 1)
	{
		const UFancyTestWrapperAsset* SyncedAsset = Cast<UFancyTestWrapperAsset>(DefaultSelected[0].Get());
		TestNotNull(TEXT("기본 DetailsView 대상 캐스팅"), SyncedAsset);
		if (SyncedAsset != nullptr)
		{
			TestEqual(TEXT("기본 DetailsView와 동일 값 동기화"), SyncedAsset->Wrapper.Inner.Entries[0].Power, InitialPower + 100);
		}
	}

	if (GEditor != nullptr && GEditor->Trans != nullptr)
	{
		for (int32 UndoStep = 0; UndoStep < 10; ++UndoStep)
		{
			GEditor->UndoTransaction();
		}
		TestEqual(TEXT("Undo 10회 연속 후 원복 확인"), Asset->Wrapper.Inner.Entries[0].Power, InitialPower);

		for (int32 RedoStep = 0; RedoStep < 10; ++RedoStep)
		{
			GEditor->RedoTransaction();
		}
		TestEqual(TEXT("Redo 10회 연속 후 재적용 확인"), Asset->Wrapper.Inner.Entries[0].Power, InitialPower + 100);
	}

	Panel->SetSearchFilterText(TEXT("Beta"));
	TestEqual(TEXT("Beta 검색 시 필터 결과 1개"), Panel->GetFilteredItemCount(), 1);
	Panel->SetSearchFilterText(FString());
	TestEqual(TEXT("검색 해제 시 전체 2개"), Panel->GetFilteredItemCount(), 2);

	Panel->SelectIndex(1);
	TestEqual(TEXT("선택 인덱스 1 전환"), Panel->GetSelectedIndex(), 1);

	TestTrue(TEXT("배열 Add 성공"), Panel->AddElement());
	TestEqual(TEXT("Add 후 항목 3개"), Panel->GetElementCount(), 3);

	Panel->SelectIndex(0);
	TestTrue(TEXT("배열 Duplicate 성공"), Panel->DuplicateSelectedElement());
	TestEqual(TEXT("Duplicate 후 항목 4개"), Panel->GetElementCount(), 4);

	TestTrue(TEXT("배열 Move Down 성공"), Panel->MoveSelectedElement(1));
	TestTrue(TEXT("배열 Delete 성공"), Panel->DeleteSelectedElement());
	TestEqual(TEXT("Delete 후 항목 3개"), Panel->GetElementCount(), 3);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FFancyMasterDetailMapTest,
	"FancyDetails.MasterDetail.MapEditDuplicateAndDelete",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFancyMasterDetailMapTest::RunTest(const FString& Parameters)
{
	UFancyTestMapAsset* MapAsset = NewObject<UFancyTestMapAsset>(
		GetTransientPackage(),
		NAME_None,
		RF_Transient | RF_Transactional);

	FFancyTestEntry FireEntry;
	FireEntry.DisplayName = TEXT("Fire");
	FireEntry.Power = 50;
	MapAsset->EntryById.Add(FName(TEXT("Key_Fire")), FireEntry);

	FFancyTestEntry IceEntry;
	IceEntry.DisplayName = TEXT("Ice");
	IceEntry.Power = 30;
	MapAsset->EntryById.Add(FName(TEXT("Key_Ice")), IceEntry);

	MapAsset->EntryByInt.Add(10, FireEntry);
	MapAsset->EntryByEnum.Add(EFancyTestKeyEnum::Alpha, IceEntry);

	TSharedRef<SFancyDetailsWindow> DetailsWindow = SNew(SFancyDetailsWindow)
		.TargetObject(MapAsset);

	TSharedPtr<SFancyMasterDetailPanel> NameMapPanel = DetailsWindow->GetMasterDetailPanel(0);
	TestTrue(TEXT("FName Map 패널 생성 확인"), NameMapPanel.IsValid());
	if (NameMapPanel.IsValid() == false)
	{
		return false;
	}

	TestEqual(TEXT("Map 초기 항목 2개"), NameMapPanel->GetElementCount(), 2);
	TestTrue(TEXT("Map 라벨에 Key_Fire 표시"), NameMapPanel->GetDisplayLabelForIndex(0).Contains(TEXT("Key_Fire")));

	TSharedPtr<IPropertyHandle> SelectedElem = NameMapPanel->GetSelectedElementHandle();
	if (TestTrue(TEXT("Map 요소 핸들 유효"), SelectedElem.IsValid() && SelectedElem->IsValidHandle()))
	{
		TSharedPtr<IPropertyHandle> KeyHandle = SelectedElem->GetKeyHandle();
		if (TestTrue(TEXT("Map Key 핸들 유효"), KeyHandle.IsValid() && KeyHandle->IsValidHandle()))
		{
			{
				FScopedTransaction RenameTx(FText::FromString(TEXT("FancyDetails Map Key Rename")));
				TestEqual(TEXT("Map Key 변경 성공"), KeyHandle->SetValue(FName(TEXT("Key_Fire_Renamed"))), FPropertyAccess::Success);
			}
			TestTrue(TEXT("변경된 Map Key 존재"), MapAsset->EntryById.Contains(FName(TEXT("Key_Fire_Renamed"))));
			NameMapPanel->RefreshFromObject();
			TestTrue(TEXT("Master 리스트 라벨에 변경된 Key 반영"), NameMapPanel->GetDisplayLabelForIndex(0).Contains(TEXT("Key_Fire_Renamed")));

			if (GEditor != nullptr && GEditor->Trans != nullptr)
			{
				GEditor->UndoTransaction();
				TestTrue(TEXT("Undo 후 원래 Map Key 복원"), MapAsset->EntryById.Contains(FName(TEXT("Key_Fire"))));
			}
		}

		SelectedElem = NameMapPanel->GetSelectedElementHandle();
		TSharedPtr<IPropertyHandle> PowerHandle = SelectedElem.IsValid() ? SelectedElem->GetChildHandle(FName(TEXT("Power"))) : nullptr;
		if (TestTrue(TEXT("Map Value Power 핸들 유효"), PowerHandle.IsValid() && PowerHandle->IsValidHandle()))
		{
			FScopedTransaction Transaction(FText::FromString(TEXT("FancyDetails Map Edit")));
			PowerHandle->SetValue(99);
			TestEqual(TEXT("Map Value 수정 반영"), MapAsset->EntryById[FName(TEXT("Key_Fire"))].Power, 99);
			TestTrue(TEXT("Map 수정 시 PostEditChangeChainProperty 호출"), MapAsset->PostEditChangeChainCallCount > 0);
		}
	}

	// v0.1에서는 Instanced/템플릿 안전성 확보 전까지 TMap 복제를 비활성화한다.
	NameMapPanel->SelectIndex(0);
	const int32 CallbackBeforeDup = MapAsset->PostEditChangeChainCallCount;
	TestFalse(TEXT("v0.1에서 FName Map CanDuplicateSelected()==false"), NameMapPanel->CanDuplicateSelected());
	TestFalse(TEXT("v0.1에서 FName Map DuplicateSelectedElement()==false"), NameMapPanel->DuplicateSelectedElement());
	TestEqual(TEXT("Map Duplicate 차단 후 원본 2개 유지"), MapAsset->EntryById.Num(), 2);
	TestEqual(TEXT("Map Duplicate 차단 시 변경 알림 0회"), MapAsset->PostEditChangeChainCallCount, CallbackBeforeDup);

	TestTrue(TEXT("Map Add 성공"), NameMapPanel->AddElement());
	TestEqual(TEXT("Map Add 후 3개"), NameMapPanel->GetElementCount(), 3);
	TestTrue(TEXT("Map Delete 성공"), NameMapPanel->DeleteSelectedElement());
	TestEqual(TEXT("Map Delete 후 2개"), NameMapPanel->GetElementCount(), 2);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FFancyCategoryValidationActionTest,
	"FancyDetails.Core.CategorySplitValidationAndCallInEditor",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFancyCategoryValidationActionTest::RunTest(const FString& Parameters)
{
	UFancyTestRichAsset* RichAsset = NewObject<UFancyTestRichAsset>(
		GetTransientPackage(),
		NAME_None,
		RF_Transient | RF_Transactional);

	TSharedRef<SFancyDetailsWindow> Window = SNew(SFancyDetailsWindow)
		.TargetObject(RichAsset);

	const FFancyLayoutModel& Model = Window->GetLayoutModel();
	TestTrue(TEXT("FancyShowBrowser 메타 인식"), Model.bShowAssetBrowser);
	TestEqual(TEXT("카테고리 탭 4개 (CustomTab + Stats + Visual + Audio)"), Model.CategoryTabs.Num(), 4);
	TestEqual(TEXT("생성된 CategoryPanel 수 4개"), Window->GetCategoryPanelCount(), 4);
	TestEqual(TEXT("CallInEditor 액션 1개 수집"), Model.ActionFunctions.Num(), 1);

	TSharedRef<FFancyDetailsContext> Context = Window->GetContext();
	const FFancyValidationSummary& InitialSummary = Context->GetValidationSummary();
	TestEqual(TEXT("초기 검증 결과 Invalid"), static_cast<uint8>(InitialSummary.Result), static_cast<uint8>(EDataValidationResult::Invalid));
	TestEqual(TEXT("초기 에러 1개"), InitialSummary.Errors.Num(), 1);
	TestEqual(TEXT("초기 경고 1개"), InitialSummary.Warnings.Num(), 1);

	TestTrue(TEXT("FixDefaultValues 액션 실행 성공"), Context->InvokeActionFunction(FName(TEXT("FixDefaultValues"))));
	TestEqual(TEXT("액션 호출 횟수 1"), RichAsset->ActionCallCount, 1);
	TestEqual(TEXT("보정 후 BaseDamage=25"), RichAsset->BaseDamage, 25);

	const FFancyValidationSummary& FixedSummary = Context->GetValidationSummary();
	TestEqual(TEXT("보정 후 검증 결과 Valid"), static_cast<uint8>(FixedSummary.Result), static_cast<uint8>(EDataValidationResult::Valid));
	TestEqual(TEXT("보정 후 에러 0개"), FixedSummary.Errors.Num(), 0);
	TestEqual(TEXT("보정 후 경고 0개"), FixedSummary.Warnings.Num(), 0);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FFancyDataOnlyBlueprintCDOTest,
	"FancyDetails.Core.DataOnlyBlueprintCDOAdapter",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFancyDataOnlyBlueprintCDOTest::RunTest(const FString& Parameters)
{
	const FName UniqueBPName = MakeUniqueObjectName(GetTransientPackage(), UBlueprint::StaticClass(), FName(TEXT("BP_FancyTestDataOnly")));
	UBlueprint* DataBP = FKismetEditorUtilities::CreateBlueprint(
		UFancyTestRichAsset::StaticClass(),
		GetTransientPackage(),
		UniqueBPName,
		BPTYPE_Normal);

	TestNotNull(TEXT("Data-Only Blueprint 생성 성공"), DataBP);
	if (DataBP == nullptr || DataBP->GeneratedClass == nullptr)
	{
		return false;
	}

	TSharedRef<SFancyDetailsWindow> Window = SNew(SFancyDetailsWindow)
		.TargetObject(DataBP);

	TSharedRef<FFancyDetailsContext> Context = Window->GetContext();
	TestTrue(TEXT("BP CDO 어댑터 활성화"), Context->IsBlueprintCDOAdapterActive());
	TestEqual(TEXT("SourceBlueprint 일치"), Context->GetSourceBlueprint(), DataBP);
	TestEqual(TEXT("TargetObject가 GeneratedClass CDO로 언랩됨"), Context->GetTargetObject(), DataBP->GeneratedClass->GetDefaultObject());
	TestEqual(TEXT("DisplayObject는 원본 Blueprint"), static_cast<UObject*>(Context->GetDisplayObject()), static_cast<UObject*>(DataBP));

	// BP CDO의 Master-Detail 컨테이너(BlueprintEntries)에 항목 추가 시 BP 상태가 Modified로 동기화되는지 확인
	TSharedPtr<SFancyMasterDetailPanel> EntryPanel = Window->GetMasterDetailPanel(0);
	if (TestTrue(TEXT("BP CDO Master-Detail 패널 생성"), EntryPanel.IsValid()))
	{
		TestTrue(TEXT("BP CDO 배열 Add 성공"), EntryPanel->AddElement());
		TestEqual(TEXT("BP CDO 배열 항목 1개"), EntryPanel->GetElementCount(), 1);
		TestEqual(TEXT("원본 BP 상태가 BS_Dirty로 마킹됨"), static_cast<uint8>(DataBP->Status), static_cast<uint8>(BS_Dirty));
	}

	// BP 리컴파일 전 IsDataValid가 통과하도록 CallInEditor 액션으로 기본값을 보정한 뒤 리컴파일한다.
	TestTrue(TEXT("BP CDO에서 FixDefaultValues 액션 실행 성공"), Context->InvokeActionFunction(FName(TEXT("FixDefaultValues"))));

	// BP 리컴파일 후 CDO가 교체돼도 컨텍스트가 새 CDO를 자동 추적하는지 검증
	FKismetEditorUtilities::CompileBlueprint(DataBP);
	UObject* RecompiledCDO = DataBP->GeneratedClass ? DataBP->GeneratedClass->GetDefaultObject(false) : nullptr;
	TestNotNull(TEXT("리컴파일 후 새 CDO 유효"), RecompiledCDO);
	TestEqual(TEXT("컨텍스트가 리컴파일된 새 CDO를 추적"), Context->GetTargetObject(), RecompiledCDO);

	TSharedPtr<SFancyMasterDetailPanel> ReboundPanel = Window->GetMasterDetailPanel(0);
	if (TestTrue(TEXT("리컴파일 후 재바인딩된 Master-Detail 패널 유효"), ReboundPanel.IsValid()))
	{
		const int32 CountBefore = ReboundPanel->GetElementCount();
		TestTrue(TEXT("새 CDO 대상 배열 Add 성공"), ReboundPanel->AddElement());
		TestEqual(TEXT("새 CDO 배열 항목 1개 증가"), ReboundPanel->GetElementCount(), CountBefore + 1);
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FFancyPlainUObjectTest,
	"FancyDetails.Core.PlainUObjectGeneralization",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFancyPlainUObjectTest::RunTest(const FString& Parameters)
{
	UFancyTestPlainObject* PlainObj = NewObject<UFancyTestPlainObject>(
		GetTransientPackage(),
		NAME_None,
		RF_Transient | RF_Transactional);

	FFancyTestEntry Entry;
	Entry.DisplayName = TEXT("ComponentItem");
	Entry.Power = 77;
	PlainObj->Items.Add(Entry);

	TSharedRef<SFancyDetailsWindow> Window = SNew(SFancyDetailsWindow)
		.TargetObject(PlainObj);

	TestFalse(TEXT("일반 UObject는 IsTargetAsset()==false"), Window->GetContext()->IsTargetAsset());
	TestFalse(TEXT("비-에셋 대상은 에셋 브라우저 숨김"), Window->IsBrowserVisible());
	TestEqual(TEXT("일반 UObject의 Items 컨테이너 자동 승격"), Window->GetMasterDetailPanelCount(), 1);

	TSharedPtr<SFancyMasterDetailPanel> Panel = Window->GetMasterDetailPanel(0);
	if (TestTrue(TEXT("일반 UObject Master-Detail 패널 유효"), Panel.IsValid()))
	{
		TestEqual(TEXT("항목 1개"), Panel->GetElementCount(), 1);
		TestTrue(TEXT("라벨 ComponentItem 표시"), Panel->GetDisplayLabelForIndex(0).Contains(TEXT("ComponentItem")));
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FFancyStyleSheetAndThemeTest,
	"FancyDetails.Serialization.StyleSheetAndThemeRoundTrip",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFancyStyleSheetAndThemeTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("내장 컬러 테마 프리셋 4종"), FFancyThemeData::GetBuiltinThemes().Num(), 4);
	const FFancyThemeData Midnight = FFancyThemeData::FindBuiltinOrDefault(FName(TEXT("MidnightBlue")));
	const FString ThemeJson = Midnight.ToJsonString();

	FFancyThemeData ParsedTheme;
	TestTrue(TEXT("Theme JSON 역직렬화 성공"), FFancyThemeData::FromJsonString(ThemeJson, ParsedTheme));
	TestEqual(TEXT("Theme 이름 일치"), ParsedTheme.ThemeName, FName(TEXT("MidnightBlue")));
	TestTrue(TEXT("AccentColor 근사 일치"), ParsedTheme.AccentColor.Equals(Midnight.AccentColor, 0.02f));

	FFancyLayoutModel Analyzed = FFancyPropertyAnalyzer::AnalyzeClass(UFancyTestWrapperAsset::StaticClass());
	Analyzed.ThemeName = FName(TEXT("WarmCharcoal"));
	Analyzed.bUseCardStyle = true;
	Analyzed.bShowAssetBrowser = true;

	const FString StyleJson = FFancyStyleSheetSerializer::ExportToJsonString(Analyzed);
	FFancyLayoutModel Imported;
	TArray<FString> Warnings;
	TestTrue(TEXT("StyleSheet 왕복 Import 성공"), FFancyStyleSheetSerializer::ImportFromJsonString(
		StyleJson,
		UFancyTestWrapperAsset::StaticClass(),
		Analyzed,
		Imported,
		Warnings));
	TestEqual(TEXT("정상 왕복 시 경고 0개"), Warnings.Num(), 0);
	TestEqual(TEXT("테마 복원 WarmCharcoal"), Imported.ThemeName, FName(TEXT("WarmCharcoal")));
	TestTrue(TEXT("Card 밀도 복원"), Imported.bUseCardStyle);
	TestEqual(TEXT("컨테이너 1개 복원"), Imported.Containers.Num(), 1);

	const FString AliasJson = TEXT(R"({
		"schemaVersion": 1,
		"theme": "MidnightBlue",
		"masterDetailContainers": [
			{
				"property": "Wrapper.Inner.OldRenamedEntries",
				"aliases": ["Wrapper.Inner.Entries"],
				"displayName": "RecoveredEntries"
			}
		]
	})");
	FFancyLayoutModel AliasImported;
	TArray<FString> AliasWarnings;
	TestTrue(TEXT("Aliases Import 성공"), FFancyStyleSheetSerializer::ImportFromJsonString(
		AliasJson,
		UFancyTestWrapperAsset::StaticClass(),
		Analyzed,
		AliasImported,
		AliasWarnings));
	TestEqual(TEXT("Alias로 컨테이너 1개 복구"), AliasImported.Containers.Num(), 1);
	if (AliasImported.Containers.Num() == 1)
	{
		TestEqual(TEXT("Alias 복구 경로 확인"), AliasImported.Containers[0].PropertyChain.ToPathString(), FString(TEXT("Wrapper.Inner.Entries")));
		TestEqual(TEXT("커스텀 DisplayName 유지"), AliasImported.Containers[0].DisplayName.ToString(), FString(TEXT("RecoveredEntries")));
	}

	FFancyLayoutModel BrokenImported;
	TArray<FString> BrokenWarnings;
	TestFalse(TEXT("깨진 JSON은 false 반환"), FFancyStyleSheetSerializer::ImportFromJsonString(
		TEXT("{ broken json !!!"),
		UFancyTestWrapperAsset::StaticClass(),
		Analyzed,
		BrokenImported,
		BrokenWarnings));
	TestEqual(TEXT("깨진 JSON 시 Fallback 컨테이너 보존"), BrokenImported.Containers.Num(), Analyzed.Containers.Num());
	TestTrue(TEXT("깨진 JSON 시 경고 기록"), BrokenWarnings.Num() > 0);

	const FString FutureVersionJson = TEXT(R"({ "schemaVersion": 999 })");
	TArray<FString> VersionWarnings;
	FFancyLayoutModel VersionImported;
	TestFalse(TEXT("미지원 schemaVersion은 false 반환"), FFancyStyleSheetSerializer::ImportFromJsonString(
		FutureVersionJson,
		UFancyTestWrapperAsset::StaticClass(),
		Analyzed,
		VersionImported,
		VersionWarnings));
	TestEqual(TEXT("미지원 버전 시 Fallback 컨테이너 보존"), VersionImported.Containers.Num(), Analyzed.Containers.Num());

	const FString MissingFieldJson = TEXT(R"({
		"schemaVersion": 1,
		"masterDetailContainers": [
			{ "property": "NonExistent.FieldName" }
		]
	})");
	TArray<FString> MissingWarnings;
	FFancyLayoutModel MissingImported;
	TestTrue(TEXT("잘못된 필드 JSON도 크래시 없이 Import 완료"), FFancyStyleSheetSerializer::ImportFromJsonString(
		MissingFieldJson,
		UFancyTestWrapperAsset::StaticClass(),
		Analyzed,
		MissingImported,
		MissingWarnings));
	TestEqual(TEXT("전부 무효 시 Fallback 컨테이너 유지"), MissingImported.Containers.Num(), Analyzed.Containers.Num());
	TestTrue(TEXT("누락 필드 경고 기록"), MissingWarnings.Num() > 0);

	// targetClass 불일치 거부 검증
	const FString WrongClassJson = TEXT(R"({
		"schemaVersion": 1,
		"targetClass": "/Script/FancyDetailsEditor.UFancyTestMapAsset",
		"theme": "Light"
	})");
	TArray<FString> WrongClassWarnings;
	FFancyLayoutModel WrongClassImported;
	TestFalse(TEXT("targetClass 불일치 JSON은 거부"), FFancyStyleSheetSerializer::ImportFromJsonString(
		WrongClassJson,
		UFancyTestWrapperAsset::StaticClass(),
		Analyzed,
		WrongClassImported,
		WrongClassWarnings));
	TestTrue(TEXT("targetClass 불일치 경고 기록"), WrongClassWarnings.Num() > 0);

	// 오버레이 병합 검증: 1개 컨테이너만 적은 스타일을 로드해도 자동 분석된 나머지 C++ 컨테이너 3개가 보존돼야 함
	const FFancyLayoutModel MapAnalyzed = FFancyPropertyAnalyzer::AnalyzeClass(UFancyTestMapAsset::StaticClass());
	const FString PartialOverlayJson = TEXT(R"({
		"schemaVersion": 1,
		"masterDetailContainers": [
			{ "property": "EntryById", "displayName": "CustomIds" }
		]
	})");
	FFancyLayoutModel OverlayImported;
	TArray<FString> OverlayWarnings;
	TestTrue(TEXT("부분 오버레이 Import 성공"), FFancyStyleSheetSerializer::ImportFromJsonString(
		PartialOverlayJson,
		UFancyTestMapAsset::StaticClass(),
		MapAnalyzed,
		OverlayImported,
		OverlayWarnings));
	TestEqual(TEXT("오버레이 병합 후 자동 분석 컨테이너 4개 전부 유지"), OverlayImported.Containers.Num(), 4);
	if (OverlayImported.Containers.Num() >= 1)
	{
		TestEqual(TEXT("오버레이된 첫 컨테이너 표시명 반영"), OverlayImported.Containers[0].DisplayName.ToString(), FString(TEXT("CustomIds")));
	}

	// categoryTabs 왕복 + 오버레이 diff 검증
	FFancyLayoutModel RichAnalyzed = FFancyPropertyAnalyzer::AnalyzeClass(UFancyTestRichAsset::StaticClass());
	if (RichAnalyzed.CategoryTabs.Num() > 0)
	{
		RichAnalyzed.CategoryTabs[0].DisplayName = FText::FromString(TEXT("RenamedCustomTab"));
	}
	const FString RichJson = FFancyStyleSheetSerializer::ExportToJsonString(RichAnalyzed);
	// diff 내보내기 검증: 수정하지 않은 자동 분석 탭(Stats/Visual/Audio)은 JSON에 전체 덤프되지 않아야 함
	TestFalse(TEXT("수정 없는 자동 분석 탭(Stats)은 diff JSON에 포함되지 않음"), RichJson.Contains(TEXT("\"Stats\"")));

	FFancyLayoutModel RichFallback = FFancyPropertyAnalyzer::AnalyzeClass(UFancyTestRichAsset::StaticClass());
	// 저장 이후 C++에서 기존 CustomTab에 새 프로퍼티가 추가됐다고 시뮬레이션
	if (RichFallback.CategoryTabs.Num() > 0)
	{
		RichFallback.CategoryTabs[0].ExplicitPropertyPaths.Add(TEXT("NewlyAddedCppProp"));
	}
	FFancyLayoutModel RichImported;
	TArray<FString> RichWarnings;
	TestTrue(TEXT("categoryTabs 포함 StyleSheet 왕복 성공"), FFancyStyleSheetSerializer::ImportFromJsonString(
		RichJson,
		UFancyTestRichAsset::StaticClass(),
		RichFallback,
		RichImported,
		RichWarnings));
	TestEqual(TEXT("categoryTabs 개수 일치"), RichImported.CategoryTabs.Num(), RichAnalyzed.CategoryTabs.Num());
	if (RichImported.CategoryTabs.Num() > 0)
	{
		TestEqual(TEXT("categoryTabs 커스텀 DisplayName 복원"), RichImported.CategoryTabs[0].DisplayName.ToString(), FString(TEXT("RenamedCustomTab")));
		TestTrue(TEXT("오버레이 병합 시 새 C++ FancyTab 프로퍼티 보존"), RichImported.CategoryTabs[0].ExplicitPropertyPaths.Contains(TEXT("NewlyAddedCppProp")));
	}

	// 삭제된 C++ 카테고리가 구 스타일 시트에 남아 있어도 유령 탭으로 되살아나지 않아야 함
	const FString DeletedCatJson = TEXT(R"({
		"schemaVersion": 1,
		"categoryTabs": [
			{ "tabName": "ObsoleteCategory", "displayName": "Obsolete", "categories": ["NonExistentCategory"] }
		]
	})");
	FFancyLayoutModel DeletedCatImported;
	TArray<FString> DeletedCatWarnings;
	TestTrue(TEXT("삭제된 카테고리 JSON도 안전 Import"), FFancyStyleSheetSerializer::ImportFromJsonString(
		DeletedCatJson,
		UFancyTestRichAsset::StaticClass(),
		RichFallback,
		DeletedCatImported,
		DeletedCatWarnings));
	TestEqual(TEXT("삭제된 카테고리는 탭으로 부활하지 않음"), DeletedCatImported.CategoryTabs.Num(), RichFallback.CategoryTabs.Num());
	TestTrue(TEXT("삭제된 카테고리 경고 기록"), DeletedCatWarnings.Num() > 0);

	// disabledContainers Save -> Import 왕복 검증
	const FString DisabledJson = TEXT(R"({
		"schemaVersion": 1,
		"disabledContainers": ["EntryByInt"]
	})");
	FFancyLayoutModel DisabledImported;
	TArray<FString> DisabledWarnings;
	TestTrue(TEXT("disabledContainers 1차 Import 성공"), FFancyStyleSheetSerializer::ImportFromJsonString(
		DisabledJson,
		UFancyTestMapAsset::StaticClass(),
		MapAnalyzed,
		DisabledImported,
		DisabledWarnings));
	TestEqual(TEXT("disabledContainers 적용 후 컨테이너 3개"), DisabledImported.Containers.Num(), 3);
	TestTrue(TEXT("DisabledContainerPaths에 EntryByInt 보존"), DisabledImported.DisabledContainerPaths.Contains(TEXT("EntryByInt")));

	const FString ResavedDisabledJson = FFancyStyleSheetSerializer::ExportToJsonString(DisabledImported);
	TestTrue(TEXT("Save Style 재내보내기 JSON에 disabledContainers 유지"), ResavedDisabledJson.Contains(TEXT("disabledContainers")));

	FFancyLayoutModel ReloadedDisabled;
	TArray<FString> ReloadedDisabledWarnings;
	TestTrue(TEXT("disabledContainers 재저장 후 재로드 성공"), FFancyStyleSheetSerializer::ImportFromJsonString(
		ResavedDisabledJson,
		UFancyTestMapAsset::StaticClass(),
		MapAnalyzed,
		ReloadedDisabled,
		ReloadedDisabledWarnings));
	TestEqual(TEXT("재저장 후 재로드해도 숨긴 컨테이너가 다시 나타나지 않음(3개 유지)"), ReloadedDisabled.Containers.Num(), 3);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FFancyMasterDetailLarge200PerfTest,
	"FancyDetails.MasterDetail.LargeArray200Perf",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFancyMasterDetailLarge200PerfTest::RunTest(const FString& Parameters)
{
	UFancyTestLargeAsset* LargeAsset = NewObject<UFancyTestLargeAsset>(
		GetTransientPackage(),
		NAME_None,
		RF_Transient | RF_Transactional);

	LargeAsset->LargeEntries.Reserve(200);
	for (int32 Index = 0; Index < 200; ++Index)
	{
		FFancyTestEntry Entry;
		Entry.DisplayName = FString::Printf(TEXT("Item_%03d"), Index);
		Entry.Power = Index * 5;
		LargeAsset->LargeEntries.Add(MoveTemp(Entry));
	}

	const double ConstructStart = FPlatformTime::Seconds();
	TSharedRef<SFancyDetailsWindow> DetailsWindow = SNew(SFancyDetailsWindow)
		.TargetObject(LargeAsset);
	const double ConstructMs = (FPlatformTime::Seconds() - ConstructStart) * 1000.0;

	TSharedPtr<SFancyMasterDetailPanel> Panel = DetailsWindow->GetMasterDetailPanel(0);
	TestTrue(TEXT("대형 DA 패널 생성 확인"), Panel.IsValid());
	if (Panel.IsValid() == false)
	{
		return false;
	}

	TestEqual(TEXT("대형 배열 200개 로드 확인"), Panel->GetElementCount(), 200);

	const int32 SwitchCount = 20;
	const double SwitchStart = FPlatformTime::Seconds();
	for (int32 Step = 0; Step < SwitchCount; ++Step)
	{
		const int32 TargetIdx = (Step * 10 + 3) % 200;
		Panel->SelectIndex(TargetIdx);
	}
	const double TotalSwitchMs = (FPlatformTime::Seconds() - SwitchStart) * 1000.0;
	const double AvgSwitchMs = TotalSwitchMs / static_cast<double>(SwitchCount);

	AddInfo(FString::Printf(
		TEXT("LargeArray200 Perf | Construct=%.2fms | AvgSwitch(%d)=%.2fms"),
		ConstructMs,
		SwitchCount,
		AvgSwitchMs));

	TestTrue(TEXT("200개 배열 항목 전환 평균 100ms 이하"), AvgSwitchMs < 100.0);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FFancyInstancedObjectAndHierarchyTest,
	"FancyDetails.MasterDetail.InstancedObjectArrayAndHierarchyCategory",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFancyInstancedObjectAndHierarchyTest::RunTest(const FString& Parameters)
{
	UFancyTestSkillLikeAsset* SkillAsset = NewObject<UFancyTestSkillLikeAsset>(
		GetTransientPackage(),
		NAME_None,
		RF_Transient | RF_Transactional);

	UFancyTestSubObject* Effect0 = NewObject<UFancyTestSubObject>(SkillAsset, NAME_None, RF_Transient | RF_Transactional);
	Effect0->TagName = FName(TEXT("Effect.Damage"));
	SkillAsset->Effects.Add(Effect0);

	SkillAsset->Presentation = NewObject<UFancyTestPresentationObject>(SkillAsset, NAME_None, RF_Transient | RF_Transactional);
	UFancyTestStepObject* Step0 = NewObject<UFancyTestStepObject>(SkillAsset->Presentation, NAME_None, RF_Transient | RF_Transactional);
	Step0->Duration = 0.25f;
	UFancyTestStepObject* Step1 = NewObject<UFancyTestStepObject>(SkillAsset->Presentation, NAME_None, RF_Transient | RF_Transactional);
	Step1->Duration = 0.75f;
	SkillAsset->Presentation->Steps.Add(Step0);
	SkillAsset->Presentation->Steps.Add(Step1);

	TSharedRef<SFancyDetailsWindow> Window = SNew(SFancyDetailsWindow)
		.TargetObject(SkillAsset);

	const FFancyLayoutModel& Model = Window->GetLayoutModel();

	// 1) 계층 카테고리(Skill|Data, Skill|Presentation) 2단계 자동 분할 확인
	TestEqual(TEXT("Skill|* 공통 접두사 언랩 후 카테고리 탭 2개(Data, Presentation)"), Model.CategoryTabs.Num(), 2);

	// 2) Effects(Instanced UObject 배열) + Presentation.Steps(단일 Instanced UObject 내부 배열) 모두 승격 확인
	TestEqual(TEXT("Master-Detail 승격 컨테이너 2개(Effects, Presentation.Steps)"), Model.Containers.Num(), 2);
	if (Model.Containers.Num() == 2)
	{
		TestEqual(TEXT("첫 컨테이너 경로 Effects"), Model.Containers[0].PropertyChain.ToPathString(), FString(TEXT("Effects")));
		TestTrue(TEXT("Effects는 Instanced UObject 배열"), Model.Containers[0].bValueIsInstancedObject);

		TestEqual(TEXT("둘째 컨테이너 경로 Presentation.Steps"), Model.Containers[1].PropertyChain.ToPathString(), FString(TEXT("Presentation.Steps")));
		TestTrue(TEXT("Presentation.Steps는 Instanced UObject 배열"), Model.Containers[1].bValueIsInstancedObject);
	}

	// 3) Effects 패널: 항목 1개 + 클래스 표시명 라벨 + Add 확인
	TSharedPtr<SFancyMasterDetailPanel> EffectsPanel = Window->GetMasterDetailPanel(0);
	if (TestTrue(TEXT("Effects Master-Detail 패널 유효"), EffectsPanel.IsValid()))
	{
		TestEqual(TEXT("Effects 초기 항목 1개"), EffectsPanel->GetElementCount(), 1);
		TestTrue(TEXT("Effects 라벨에 클래스명 포함"), EffectsPanel->GetDisplayLabelForIndex(0).Contains(TEXT("Fancy Test Sub Object")));
		TestTrue(TEXT("Effects 배열 Add 성공"), EffectsPanel->AddElement());
		TestEqual(TEXT("Effects Add 후 2개"), EffectsPanel->GetElementCount(), 2);
	}

	// 4) Presentation.Steps 패널: 단일 Instanced UObject 내부 배열 핸들 해석 + 항목 2개 + 클래스 DisplayName("Test Step") 라벨 확인
	TSharedPtr<SFancyMasterDetailPanel> StepsPanel = Window->GetMasterDetailPanel(1);
	if (TestTrue(TEXT("Presentation.Steps Master-Detail 패널 유효"), StepsPanel.IsValid()))
	{
		TestEqual(TEXT("Steps 초기 항목 2개"), StepsPanel->GetElementCount(), 2);
		TestTrue(TEXT("Steps 라벨에 DisplayName 'Test Step' 포함"), StepsPanel->GetDisplayLabelForIndex(0).Contains(TEXT("Test Step")));
		TestTrue(TEXT("Steps Add 성공"), StepsPanel->AddElement());
		TestEqual(TEXT("Steps Add 후 3개"), StepsPanel->GetElementCount(), 3);
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FFancyConstrainedContainersSafetyTest,
	"FancyDetails.Safety.ReadOnlyAndEditFixedSizeContainers",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFancyConstrainedContainersSafetyTest::RunTest(const FString& Parameters)
{
	UFancyTestConstrainedAsset* Asset = NewObject<UFancyTestConstrainedAsset>(
		GetTransientPackage(),
		NAME_None,
		RF_Transient | RF_Transactional);

	FFancyTestEntry First;
	First.DisplayName = TEXT("First");
	First.Power = 10;

	FFancyTestEntry Second;
	Second.DisplayName = TEXT("Second");
	Second.Power = 20;

	Asset->ReadOnlyMap.Add(FName(TEXT("RO_A")), First);
	Asset->ReadOnlyArray.Add(First);
	Asset->ReadOnlyArray.Add(Second);
	Asset->FixedSizeArray.Add(First);
	Asset->FixedSizeArray.Add(Second);
	Asset->FixedSizeMap.Add(FName(TEXT("FS_A")), First);

	TSharedRef<SFancyDetailsWindow> Window = SNew(SFancyDetailsWindow)
		.TargetObject(Asset);

	TestEqual(TEXT("제약 컨테이너 4개 승격 확인"), Window->GetMasterDetailPanelCount(), 4);

	// 1) VisibleAnywhere (CPF_EditConst) Map: Add/Dup/Del 전부 차단 + 원본 불변 + 알림 0회
	TSharedPtr<SFancyMasterDetailPanel> ReadOnlyMapPanel = Window->GetMasterDetailPanel(0);
	if (TestTrue(TEXT("ReadOnlyMap 패널 유효"), ReadOnlyMapPanel.IsValid()))
	{
		TestFalse(TEXT("ReadOnlyMap Add 차단"), ReadOnlyMapPanel->AddElement());
		TestFalse(TEXT("ReadOnlyMap Dup 차단"), ReadOnlyMapPanel->DuplicateSelectedElement());
		TestFalse(TEXT("ReadOnlyMap Del 차단"), ReadOnlyMapPanel->DeleteSelectedElement());
		TestEqual(TEXT("ReadOnlyMap 원본 1개 불변"), Asset->ReadOnlyMap.Num(), 1);
	}

	// 2) VisibleAnywhere (CPF_EditConst) Array: Add/Dup/Del/Move 전부 차단
	TSharedPtr<SFancyMasterDetailPanel> ReadOnlyArrayPanel = Window->GetMasterDetailPanel(1);
	if (TestTrue(TEXT("ReadOnlyArray 패널 유효"), ReadOnlyArrayPanel.IsValid()))
	{
		TestFalse(TEXT("ReadOnlyArray Add 차단"), ReadOnlyArrayPanel->AddElement());
		TestFalse(TEXT("ReadOnlyArray Dup 차단"), ReadOnlyArrayPanel->DuplicateSelectedElement());
		TestFalse(TEXT("ReadOnlyArray Del 차단"), ReadOnlyArrayPanel->DeleteSelectedElement());
		TestFalse(TEXT("ReadOnlyArray Move 차단"), ReadOnlyArrayPanel->MoveSelectedElement(1));
		TestEqual(TEXT("ReadOnlyArray 원본 2개 불변"), Asset->ReadOnlyArray.Num(), 2);
		TestEqual(TEXT("ReadOnlyArray 순서 불변"), Asset->ReadOnlyArray[0].DisplayName, FString(TEXT("First")));
	}

	// 3) EditFixedSize Array: Add/Dup/Del 차단 + 원본 불변
	TSharedPtr<SFancyMasterDetailPanel> FixedArrayPanel = Window->GetMasterDetailPanel(2);
	if (TestTrue(TEXT("FixedSizeArray 패널 유효"), FixedArrayPanel.IsValid()))
	{
		TestFalse(TEXT("FixedSizeArray Add 차단"), FixedArrayPanel->AddElement());
		TestFalse(TEXT("FixedSizeArray Dup 차단"), FixedArrayPanel->DuplicateSelectedElement());
		TestFalse(TEXT("FixedSizeArray Del 차단"), FixedArrayPanel->DeleteSelectedElement());
		TestEqual(TEXT("FixedSizeArray 원본 2개 불변"), Asset->FixedSizeArray.Num(), 2);
	}

	// 4) EditFixedSize Map: Add/Dup/Del 차단 + 원본 불변
	TSharedPtr<SFancyMasterDetailPanel> FixedMapPanel = Window->GetMasterDetailPanel(3);
	if (TestTrue(TEXT("FixedSizeMap 패널 유효"), FixedMapPanel.IsValid()))
	{
		TestFalse(TEXT("FixedSizeMap Add 차단"), FixedMapPanel->AddElement());
		TestFalse(TEXT("FixedSizeMap Dup 차단"), FixedMapPanel->DuplicateSelectedElement());
		TestFalse(TEXT("FixedSizeMap Del 차단"), FixedMapPanel->DeleteSelectedElement());
		TestEqual(TEXT("FixedSizeMap 원본 1개 불변"), Asset->FixedSizeMap.Num(), 1);
	}

	TestEqual(TEXT("차단된 조작 전체에서 PostEditChangeChainProperty 0회"), Asset->PostEditChangeChainCallCount, 0);

	// EditFixedSize 편집 가능 배열의 Move는 허용되는지 확인
	if (FixedArrayPanel.IsValid())
	{
		TestTrue(TEXT("FixedSizeArray 편집 가능 Move 허용"), FixedArrayPanel->MoveSelectedElement(1));
		TestEqual(TEXT("FixedSizeArray Move 후 0번이 Second"), Asset->FixedSizeArray[0].DisplayName, FString(TEXT("Second")));
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FFancySelectionAndRegistrySafetyTest,
	"FancyDetails.Core.SelectionContentChangeAndPanelRegistrySafety",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFancySelectionAndRegistrySafetyTest::RunTest(const FString& Parameters)
{
	UFancyTestWrapperAsset* Asset = FancyDetailsTestsPrivate::CreateWrapperTestAsset();
	TestNotNull(TEXT("선택 회귀 테스트 에셋 생성"), Asset);
	if (Asset == nullptr)
	{
		return false;
	}

	TSharedRef<SFancyDetailsWindow> Window = SNew(SFancyDetailsWindow)
		.TargetObject(Asset);

	TSharedRef<FFancyDetailsContext> Context = Window->GetContext();
	TestEqual(TEXT("초기 선택 컨테이너 설정됨"), Context->GetSelectedContainerPath(), FName(TEXT("Wrapper.Inner.Entries")));
	TestEqual(TEXT("초기 선택 인덱스 0"), Context->GetSelectedElementIndex(), 0);

	int32 SelectionEventCount = 0;
	FName LastContainerPath = NAME_None;
	int32 LastIndex = INDEX_NONE;
	const FDelegateHandle SelectionHandle = Context->OnSelectionChangedEvent.AddLambda(
		[&SelectionEventCount, &LastContainerPath, &LastIndex](FName Path, int32 Idx)
		{
			++SelectionEventCount;
			LastContainerPath = Path;
			LastIndex = Idx;
		});

	TSharedPtr<SFancyMasterDetailPanel> Panel = Window->GetMasterDetailPanel(0);
	if (TestTrue(TEXT("패널 유효"), Panel.IsValid()))
	{
		// [Alpha, Beta]에서 0번 Alpha 삭제 → 인덱스는 여전히 0이지만 내용이 Beta로 바뀜 → 이벤트 발행 필수
		TestTrue(TEXT("0번 Alpha 삭제 성공"), Panel->DeleteSelectedElement());
		TestTrue(TEXT("삭제 후 선택/내용 변경 이벤트 발행"), SelectionEventCount > 0);
		TestEqual(TEXT("삭제 후 선택 인덱스 0 유지"), LastIndex, 0);
		TestTrue(TEXT("삭제 후 0번 라벨이 Beta"), Panel->GetDisplayLabelForIndex(0).Contains(TEXT("Beta")));

		// Undo → 0번이 다시 Alpha로 복원 → 이벤트 재발행 필수
		if (GEditor != nullptr && GEditor->Trans != nullptr)
		{
			const int32 CountBeforeUndo = SelectionEventCount;
			GEditor->UndoTransaction();
			TestTrue(TEXT("Undo 후 선택/내용 변경 이벤트 재발행"), SelectionEventCount > CountBeforeUndo);
			TestEqual(TEXT("Undo 후 0번 인덱스 유지"), LastIndex, 0);
			TestTrue(TEXT("Undo 후 0번 라벨이 Alpha 복원"), Panel->GetDisplayLabelForIndex(0).Contains(TEXT("Alpha")));
		}
	}

	Context->OnSelectionChangedEvent.Remove(SelectionHandle);

	// 다중 컨테이너(UFancyTestMapAsset, 4개 컨테이너)에서 비활성 탭이 Add/Undo/All탭 편집 시 선택 상태를 덮어쓰지 않는지 회귀 검증
	UFancyTestMapAsset* MultiAsset = NewObject<UFancyTestMapAsset>(
		GetTransientPackage(),
		NAME_None,
		RF_Transient | RF_Transactional);
	FFancyTestEntry InitEntry;
	InitEntry.DisplayName = TEXT("Init");
	MultiAsset->EntryById.Add(FName(TEXT("Key0")), InitEntry);
	MultiAsset->ForcedNameList.Add(FName(TEXT("Name0")));

	TSharedRef<SFancyDetailsWindow> MultiWindow = SNew(SFancyDetailsWindow)
		.TargetObject(MultiAsset);
	TSharedRef<FFancyDetailsContext> MultiCtx = MultiWindow->GetContext();

	// 기본 활성 탭은 첫 컨테이너(EntryById)여야 하며, 뒤 컨테이너들(ForcedNameList/EntryByInt/EntryByEnum)이 덮어쓰지 않아야 함
	TestEqual(TEXT("다중 컨테이너 초기 선택은 활성 탭 EntryById"), MultiCtx->GetSelectedContainerPath(), FName(TEXT("EntryById")));

	if (TSharedPtr<SFancyMasterDetailPanel> FirstMapPanel = MultiWindow->GetMasterDetailPanel(0))
	{
		TestTrue(TEXT("활성 탭 Add 성공"), FirstMapPanel->AddElement());
		TestEqual(TEXT("Add 후에도 선택 컨테이너는 EntryById 유지"), MultiCtx->GetSelectedContainerPath(), FName(TEXT("EntryById")));

		if (GEditor != nullptr && GEditor->Trans != nullptr)
		{
			GEditor->UndoTransaction();
			TestEqual(TEXT("Undo 후에도 비활성 탭이 덮어쓰지 않고 EntryById 유지"), MultiCtx->GetSelectedContainerPath(), FName(TEXT("EntryById")));
		}
	}

	// All 탭(0번)으로 전환한 뒤 외부/컨텍스트 편집이 발생해도 비활성 Master-Detail 탭이 선택을 덮어쓰지 않아야 함
	MultiWindow->SetActiveTabIndex(0);
	TestEqual(TEXT("All 탭 전환 시 선택 컨테이너는 NAME_None"), MultiCtx->GetSelectedContainerPath(), NAME_None);
	MultiCtx->NotifyTargetEdited();
	TestEqual(TEXT("All 탭 편집 후에도 비활성 탭이 선택을 덮어쓰지 않음"), MultiCtx->GetSelectedContainerPath(), NAME_None);

	// PanelRegistry에 임의의 SBox를 등록해도 SFancyDetailsWindow가 안전하게(크래시/잘못된 캐스트 없이) 처리하는지 확인
	FFancyPanelRegistry& Registry = FFancyPanelRegistry::Get();
	const FName MasterTypeName(TEXT("MasterDetail"));
	Registry.RegisterPanelFactory(MasterTypeName, FOnCreateFancyPanel::CreateLambda([](const FFancyPanelBuildArgs&) -> TSharedPtr<SWidget>
	{
		return SNew(SBox);
	}));

	TSharedRef<SFancyDetailsWindow> CustomWidgetWindow = SNew(SFancyDetailsWindow)
		.TargetObject(Asset);
	TestEqual(TEXT("커스텀 MasterDetail 위젯도 슬롯 1개 생성"), CustomWidgetWindow->GetMasterDetailPanelCount(), 1);
	TestFalse(TEXT("커스텀 위젯일 때 GetMasterDetailPanel은 안전하게 nullptr 반환"), CustomWidgetWindow->GetMasterDetailPanel(0).IsValid());

	// 기본 팩토리 복원
	Registry.RegisterPanelFactory(MasterTypeName, FOnCreateFancyPanel::CreateLambda([](const FFancyPanelBuildArgs& Args) -> TSharedPtr<SWidget>
	{
		if (Args.Context.IsValid() == false)
		{
			return nullptr;
		}
		const FFancyLayoutModel& Model = Args.Context->GetLayoutModel();
		if (Model.Containers.IsValidIndex(Args.ItemIndex) == false)
		{
			return nullptr;
		}
		return SNew(SFancyMasterDetailPanel)
			.TargetObject(Args.Context->GetTargetObject())
			.ContainerSpec(Model.Containers[Args.ItemIndex])
			.Context(Args.Context);
	}));

	return true;
}

namespace FancyDetailsTestsPrivate
{
	struct FScopedTempFileCleanup
	{
		TArray<FString> FilePaths;

		~FScopedTempFileCleanup()
		{
			for (const FString& Path : FilePaths)
			{
				if (Path.IsEmpty() == false && FPaths::FileExists(Path))
				{
					IFileManager::Get().Delete(*Path, /*RequireExists*/ false, /*EvenReadOnly*/ true, /*Quiet*/ true);
				}
			}
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FFancyPreview2DAutoDetectAndSelectionTest,
	"FancyDetails.Preview2D.AutoDetectGalleryAndSelectionSync",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFancyPreview2DAutoDetectAndSelectionTest::RunTest(const FString& Parameters)
{
	// 1) 2D 리소스가 0개인 에셋은 프리뷰 패널 자동 숨김
	UFancyTestWrapperAsset* ZeroPreviewAsset = FancyDetailsTestsPrivate::CreateWrapperTestAsset();
	TSharedRef<SFancyDetailsWindow> ZeroWindow = SNew(SFancyDetailsWindow)
		.TargetObject(ZeroPreviewAsset);
	TestEqual(TEXT("2D 리소스 0개 분석"), ZeroWindow->GetLayoutModel().Preview2DFields.Num(), 0);
	TestFalse(TEXT("2D 리소스 0개 시 프리뷰 패널 자동 숨김"), ZeroWindow->IsPreviewPanelVisible());

	// 2) 다수 2D 리소스 + FancyPreview 우선순위 + Master-Detail 선택 연동
	UFancyTestPreview2DAsset* PreviewAsset = NewObject<UFancyTestPreview2DAsset>(
		GetTransientPackage(),
		NAME_None,
		RF_Transient | RF_Transactional);

	UTexture2D* PrimaryTex = UTexture2D::CreateTransient(64, 32, PF_B8G8R8A8, FName(TEXT("T_FancyPrimary")));
	UTexture2D* SecondaryTex = UTexture2D::CreateTransient(128, 128, PF_B8G8R8A8, FName(TEXT("T_FancySecondary")));
	UTexture2D* Item0Tex = UTexture2D::CreateTransient(32, 32, PF_B8G8R8A8, FName(TEXT("T_FancyItem0")));
	UTexture2D* Item1Tex = UTexture2D::CreateTransient(48, 48, PF_B8G8R8A8, FName(TEXT("T_FancyItem1")));

	PreviewAsset->SecondaryIcon = SecondaryTex;
	PreviewAsset->PrimaryIcon = PrimaryTex;
	PreviewAsset->BadgeBrush.SetResourceObject(SecondaryTex);
	PreviewAsset->BadgeBrush.ImageSize = FVector2D(40.0, 40.0);

	FFancyTestPreviewItem Entry0;
	Entry0.DisplayName = TEXT("EntryZero");
	Entry0.ItemIcon = Item0Tex;
	FFancyTestPreviewItem Entry1;
	Entry1.DisplayName = TEXT("EntryOne");
	Entry1.ItemIcon = Item1Tex;
	PreviewAsset->VisualEntries.Add(Entry0);
	PreviewAsset->VisualEntries.Add(Entry1);

	TSharedRef<SFancyDetailsWindow> PreviewWindow = SNew(SFancyDetailsWindow)
		.TargetObject(PreviewAsset);

	const FFancyLayoutModel& Model = PreviewWindow->GetLayoutModel();
	TestEqual(TEXT("루트 2D 프리뷰 필드 4개 감지"), Model.Preview2DFields.Num(), 4);
	if (Model.Preview2DFields.Num() >= 1)
	{
		TestEqual(TEXT("FancyPreview 메타 필드(PrimaryIcon)가 루트 0번 최우선"), Model.Preview2DFields[0].PropertyChain.ToPathString(), FString(TEXT("PrimaryIcon")));
		TestTrue(TEXT("PrimaryIcon bIsPrimary==true"), Model.Preview2DFields[0].bIsPrimary);
	}

	TestTrue(TEXT("2D 리소스 보유 시 프리뷰 패널 자동 표시"), PreviewWindow->IsPreviewPanelVisible());
	TSharedPtr<SFancyPreview2DPanel> PreviewPanel = PreviewWindow->GetPreview2DPanel();
	if (TestTrue(TEXT("SFancyPreview2DPanel 유효"), PreviewPanel.IsValid()) == false)
	{
		return false;
	}

	TestTrue(TEXT("2개 이상 리소스 시 갤러리 모드"), PreviewPanel->IsGalleryMode());
	TestTrue(TEXT("초기 표시 상태 bIsPanelShown==true"), PreviewPanel->IsPanelShown());

	// 기본 활성 탭은 Master-Detail(VisualEntries) 0번 항목이므로 Item0Tex가 최상단(0번)에 표시돼야 함
	if (const FFancyResolvedPreview2DItem* TopItem = PreviewPanel->GetPreviewItem(0))
	{
		TestTrue(TEXT("Master-Detail 선택 항목 리소스가 최상단 우선"), TopItem->Spec.bFromSelectedContainerItem);
		TestEqual(TEXT("초기 선택 항목 0번 텍스처 일치"), TopItem->LoadedAsset.Get(), static_cast<UObject*>(Item0Tex));
	}

	// Master-Detail 선택을 1번으로 전환하면 프리뷰 0번도 Item1Tex로 실시간 연동
	if (TSharedPtr<SFancyMasterDetailPanel> MasterPanel = PreviewWindow->GetMasterDetailPanel(0))
	{
		MasterPanel->SelectIndex(1);
		if (const FFancyResolvedPreview2DItem* SwitchedItem = PreviewPanel->GetPreviewItem(0))
		{
			TestEqual(TEXT("선택 전환 후 1번 항목 텍스처로 즉시 연동"), SwitchedItem->LoadedAsset.Get(), static_cast<UObject*>(Item1Tex));
		}
	}

	// All 탭으로 전환하면 Master-Detail 선택이 해제되고 루트 FancyPreview(PrimaryIcon)가 0번으로 올라옴
	PreviewWindow->SetActiveTabIndex(0);
	TestEqual(TEXT("All 탭에서는 루트 2D 필드 4개만 표시"), PreviewPanel->GetPreviewItemCount(), 4);
	if (const FFancyResolvedPreview2DItem* RootTopItem = PreviewPanel->GetPreviewItem(0))
	{
		TestFalse(TEXT("All 탭 0번은 루트 필드"), RootTopItem->Spec.bFromSelectedContainerItem);
		TestEqual(TEXT("루트 0번은 PrimaryIcon"), RootTopItem->LoadedAsset.Get(), static_cast<UObject*>(PrimaryTex));

		const FString MetaStr = SFancyPreview2DPanel::BuildMetadataText(*RootTopItem);
		TestTrue(TEXT("메타 텍스트에 해상도 64x32 포함"), MetaStr.Contains(TEXT("64x32")));
		TestTrue(TEXT("메타 텍스트에 Alpha 정보 포함"), MetaStr.Contains(TEXT("Alpha:")));
	}

	// 프리뷰 토글 오프 시 숨김 상태 및 패널 Shown 플래그 동기화 확인
	const int32 RebuildsBeforeCardSwitch = PreviewPanel->GetFullRebuildCount();
	PreviewPanel->SelectPreviewItem(1);
	TestEqual(TEXT("이미 로드된 카드 전환 시 갤러리 전체 재구성 0회(스크롤 보존)"), PreviewPanel->GetFullRebuildCount(), RebuildsBeforeCardSwitch);

	// Interactive 드래그 이벤트는 프리뷰를 재구성하지 않아야 함
	FPropertyChangedEvent InteractiveEvt(nullptr, EPropertyChangeType::Interactive);
	FCoreUObjectDelegates::OnObjectPropertyChanged.Broadcast(PreviewAsset, InteractiveEvt);
	TestEqual(TEXT("Interactive 드래그 중 프리뷰 전체 재구성 0회"), PreviewPanel->GetFullRebuildCount(), RebuildsBeforeCardSwitch);

	// 빈 FSlateBrush는 기본 DrawAs=Image여도 bHasReference==false로 취급해야 함
	PreviewAsset->BadgeBrush = FSlateBrush();
	PreviewPanel->RefreshItems();
	bool bFoundEmptyBrush = false;
	for (int32 Idx = 0; Idx < PreviewPanel->GetPreviewItemCount(); ++Idx)
	{
		if (const FFancyResolvedPreview2DItem* Item = PreviewPanel->GetPreviewItem(Idx))
		{
			if (Item->Spec.PropertyChain.ToPathString().Equals(TEXT("BadgeBrush"), ESearchCase::IgnoreCase))
			{
				bFoundEmptyBrush = true;
				TestFalse(TEXT("빈 FSlateBrush bHasReference==false"), Item->bHasReference);
				TestFalse(TEXT("빈 FSlateBrush IsLoaded()==false"), Item->IsLoaded());
				TestTrue(TEXT("빈 FSlateBrush 메타에 Empty 포함"), SFancyPreview2DPanel::BuildMetadataText(*Item).Contains(TEXT("Empty")));
			}
		}
	}
	TestTrue(TEXT("BadgeBrush 항목 조회 성공"), bFoundEmptyBrush);

	// hiddenProperties에 지정된 2D 필드는 프리뷰에서도 제외돼야 함
	FFancyLayoutModel HiddenModel = PreviewWindow->GetLayoutModel();
	HiddenModel.HiddenPropertyPaths.AddUnique(TEXT("SecondaryIcon"));
	PreviewWindow->GetContext()->ApplyLayoutModel(HiddenModel);
	bool bHasHiddenSecondary = false;
	for (int32 Idx = 0; Idx < PreviewPanel->GetPreviewItemCount(); ++Idx)
	{
		if (const FFancyResolvedPreview2DItem* Item = PreviewPanel->GetPreviewItem(Idx))
		{
			if (Item->Spec.PropertyChain.ToPathString().Equals(TEXT("SecondaryIcon"), ESearchCase::IgnoreCase))
			{
				bHasHiddenSecondary = true;
			}
		}
	}
	TestFalse(TEXT("hiddenProperties 지정 필드는 2D 프리뷰에서 제외"), bHasHiddenSecondary);

	// 프리뷰 토글 오프 시 숨김 상태·지연 재구성 확인
	PreviewWindow->SetPreviewExpanded(false);
	TestFalse(TEXT("토글 오프 시 프리뷰 패널 숨김"), PreviewWindow->IsPreviewPanelVisible());
	TestFalse(TEXT("토글 오프 시 PanelShown==false"), PreviewPanel->IsPanelShown());
	const int32 RebuildsWhileHidden = PreviewPanel->GetFullRebuildCount();
	PreviewPanel->RefreshItems();
	TestEqual(TEXT("프리뷰 숨김 상태에서 RefreshItems 시 위젯 재구성 지연"), PreviewPanel->GetFullRebuildCount(), RebuildsWhileHidden);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FFancyPreview2DSoftOnDemandLoadTest,
	"FancyDetails.Preview2D.SoftObjectOnDemandLoad",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFancyPreview2DSoftOnDemandLoadTest::RunTest(const FString& Parameters)
{
	FancyDetailsTestsPrivate::FScopedTempFileCleanup Cleanup;

	// AssetRegistry에서 현재 메모리에 아직 로드되지 않은 실제 UTexture2D 에셋 2개를 찾는다.
	FAssetRegistryModule& AssetRegistryModule = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry"));
	IAssetRegistry& AssetRegistry = AssetRegistryModule.Get();

	TArray<FAssetData> TextureAssets;
	AssetRegistry.GetAssetsByClass(UTexture2D::StaticClass()->GetClassPathName(), TextureAssets, /*bSearchSubClasses*/ false);

	TArray<FSoftObjectPath> UnloadedPaths;
	for (const FAssetData& AssetData : TextureAssets)
	{
		if (AssetData.FastGetAsset(false) == nullptr)
		{
			UnloadedPaths.Add(AssetData.GetSoftObjectPath());
			if (UnloadedPaths.Num() >= 2)
			{
				break;
			}
		}
	}

	UFancyTestSoftPreviewAsset* SoftAsset = NewObject<UFancyTestSoftPreviewAsset>(
		GetTransientPackage(),
		NAME_None,
		RF_Transient | RF_Transactional);

	const bool bHasRealUnloadedTextures = (UnloadedPaths.Num() >= 2);
	if (bHasRealUnloadedTextures)
	{
		SoftAsset->FirstSoftTex = TSoftObjectPtr<UTexture2D>(UnloadedPaths[0]);
		SoftAsset->SecondSoftTex = TSoftObjectPtr<UTexture2D>(UnloadedPaths[1]);
	}
	else
	{
		SoftAsset->FirstSoftTex = TSoftObjectPtr<UTexture2D>(FSoftObjectPath(TEXT("/Game/__FancyNonExistent__/T_Fake1.T_Fake1")));
		SoftAsset->SecondSoftTex = TSoftObjectPtr<UTexture2D>(FSoftObjectPath(TEXT("/Game/__FancyNonExistent__/T_Fake2.T_Fake2")));
	}

	// 1) 분석 + 값 해석 단계에서는 TSoftObjectPtr를 절대 로드하지 않아야 함
	const FFancyLayoutModel Analyzed = FFancyPropertyAnalyzer::AnalyzeObject(SoftAsset);
	TArray<FFancyResolvedPreview2DItem> ResolvedItems;
	FFancyPropertyAnalyzer::ResolvePreview2DItems(SoftAsset, Analyzed, NAME_None, INDEX_NONE, ResolvedItems);
	TestEqual(TEXT("Soft 2D 필드 2개 감지"), ResolvedItems.Num(), 2);
	TestTrue(TEXT("분석 직후 FirstSoftTex 미로드 유지"), SoftAsset->FirstSoftTex.Get() == nullptr);
	TestTrue(TEXT("분석 직후 SecondSoftTex 미로드 유지"), SoftAsset->SecondSoftTex.Get() == nullptr);
	if (ResolvedItems.Num() == 2)
	{
		TestTrue(TEXT("0번 항목 IsUnloadedSoftAsset()==true"), ResolvedItems[0].IsUnloadedSoftAsset());
		TestTrue(TEXT("1번 항목 IsUnloadedSoftAsset()==true"), ResolvedItems[1].IsUnloadedSoftAsset());
	}

	// 2) showPreviewPanel: false 스타일로 창을 열면 패널이 숨겨진 상태이므로 둘 다 미로드 유지돼야 함
	const FString StylePath = FFancyStyleSheetSerializer::GetLocalOverrideStyleFilePath(UFancyTestSoftPreviewAsset::StaticClass());
	Cleanup.FilePaths.Add(StylePath);
	const FString HiddenPreviewStyleJson = TEXT(R"({
		"schemaVersion": 1,
		"showPreviewPanel": false
	})");
	TestTrue(TEXT("테스트용 숨김 프리뷰 스타일 저장"), FFileHelper::SaveStringToFile(HiddenPreviewStyleJson, *StylePath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));

	TSharedRef<SFancyDetailsWindow> Window = SNew(SFancyDetailsWindow)
		.TargetObject(SoftAsset);
	TSharedPtr<SFancyPreview2DPanel> PreviewPanel = Window->GetPreview2DPanel();
	if (TestTrue(TEXT("PreviewPanel 유효"), PreviewPanel.IsValid()) == false)
	{
		return false;
	}

	TestFalse(TEXT("스타일 showPreviewPanel=false 시 프리뷰 숨김"), Window->IsPreviewPanelVisible());
	TestTrue(TEXT("프리뷰 숨김 상태에서 FirstSoftTex 미로드 유지"), SoftAsset->FirstSoftTex.Get() == nullptr);
	TestTrue(TEXT("프리뷰 숨김 상태에서 SecondSoftTex 미로드 유지"), SoftAsset->SecondSoftTex.Get() == nullptr);

	// 3) 프리뷰를 펼치면 확대 선택된 0번(FirstSoftTex)만 온디맨드 로드, 비선택 1번(SecondSoftTex)은 미로드 유지
	Window->SetPreviewExpanded(true);
	TestTrue(TEXT("프리뷰 펼침 후 IsPreviewPanelVisible()==true"), Window->IsPreviewPanelVisible());
	TestTrue(TEXT("비선택 갤러리 카드 SecondSoftTex는 여전히 미로드 유지"), SoftAsset->SecondSoftTex.Get() == nullptr);

	if (bHasRealUnloadedTextures)
	{
		TestTrue(TEXT("프리뷰 표시 후 선택된 FirstSoftTex 온디맨드 로드됨"), SoftAsset->FirstSoftTex.Get() != nullptr);

		// 4) 1번 카드를 클릭 선택하면 그때 비로소 SecondSoftTex가 온디맨드 로드됨
		PreviewPanel->SelectPreviewItem(1);
		TestTrue(TEXT("1번 카드 선택 후 SecondSoftTex 온디맨드 로드됨"), SoftAsset->SecondSoftTex.Get() != nullptr);
	}
	else
	{
		AddInfo(TEXT("환경에 미로드 UTexture2D 에셋이 2개 미만이어서 가짜 SoftObjectPath로 미로드 유지 계약만 검증함."));
	}

	// 4) 프리뷰를 꺼 둔 상태에서 다른 Soft 에셋으로 전환해도 프리뷰가 다시 켜지거나 Soft 에셋이 로드되지 않아야 함
	Window->SetPreviewExpanded(false);
	TestFalse(TEXT("프리뷰 오프 상태 확인"), Window->IsPreviewPanelVisible());

	if (bHasRealUnloadedTextures && TextureAssets.Num() >= 3)
	{
		FSoftObjectPath ThirdUnloadedPath;
		for (const FAssetData& AssetData : TextureAssets)
		{
			const FSoftObjectPath CandidatePath = AssetData.GetSoftObjectPath();
			if (AssetData.FastGetAsset(false) == nullptr && UnloadedPaths.Contains(CandidatePath) == false)
			{
				ThirdUnloadedPath = CandidatePath;
				break;
			}
		}

		if (ThirdUnloadedPath.IsNull() == false)
		{
			UFancyTestSoftPreviewAsset* SecondSoftAsset = NewObject<UFancyTestSoftPreviewAsset>(
				GetTransientPackage(),
				NAME_None,
				RF_Transient | RF_Transactional);
			SecondSoftAsset->FirstSoftTex = TSoftObjectPtr<UTexture2D>(ThirdUnloadedPath);

			// 스타일 파일을 지워 기본값(showPreviewPanel=true)이더라도 사용자 오프 상태가 유지돼야 함
			IFileManager::Get().Delete(*StylePath, false, true, true);
			Window->GetContext()->SetTargetObject(SecondSoftAsset);
			TestFalse(TEXT("에셋 전환 후에도 사용자 Preview Off 유지"), Window->IsPreviewPanelVisible());
			TestTrue(TEXT("Preview Off 유지 상태에서 새 에셋의 Soft 텍스처 미로드 유지"), SecondSoftAsset->FirstSoftTex.Get() == nullptr);
		}
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FFancyHotReloadStyleAndThemeTest,
	"FancyDetails.HotReload.StyleThemeLiveReloadAndFallback",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFancyHotReloadStyleAndThemeTest::RunTest(const FString& Parameters)
{
	FancyDetailsTestsPrivate::FScopedTempFileCleanup Cleanup;

	const FName TestThemeName(TEXT("FancyHotReloadTestTheme"));
	const FString ThemePath = FFancyThemeData::GetLocalOverrideThemeFilePath(TestThemeName);
	const FString StylePath = FFancyStyleSheetSerializer::GetLocalOverrideStyleFilePath(UFancyTestPlainObject::StaticClass());
	Cleanup.FilePaths.Add(ThemePath);
	Cleanup.FilePaths.Add(StylePath);

	// 사전 잔여 파일 정리
	IFileManager::Get().Delete(*ThemePath, false, true, true);
	IFileManager::Get().Delete(*StylePath, false, true, true);

	UFancyTestPlainObject* PlainObj = NewObject<UFancyTestPlainObject>(
		GetTransientPackage(),
		NAME_None,
		RF_Transient | RF_Transactional);

	TSharedRef<SFancyDetailsWindow> Window = SNew(SFancyDetailsWindow)
		.TargetObject(PlainObj);
	TSharedRef<FFancyDetailsContext> Context = Window->GetContext();

	TestEqual(TEXT("초기 테마 DefaultDark"), Context->GetTheme().ThemeName, FName(TEXT("DefaultDark")));
	TestTrue(TEXT("초기 스타일 Card(bUseCardStyle==true)"), Context->GetUseCardStyle());

	TSharedPtr<FFancyStyleHotReloadWatcher> Watcher = FFancyDetailsEditorModule::Get().GetHotReloadWatcher();
	if (TestTrue(TEXT("HotReloadWatcher 인스턴스 유효"), Watcher.IsValid()) == false)
	{
		return false;
	}

	// 1) 커스텀 .fancytheme.json + .fancystyle.json 생성 후 Hot Reload 트리거 → 열린 창 즉시 반영
	FFancyThemeData CustomTheme = FFancyThemeData::MakeDefaultDark();
	CustomTheme.ThemeName = TestThemeName;
	CustomTheme.DisplayName = FText::FromString(TEXT("Hot Reload Test Theme"));
	CustomTheme.AccentColor = FLinearColor(FColor::FromHex(TEXT("FF11CC55")));
	TestTrue(TEXT("커스텀 테마 파일 저장"), CustomTheme.SaveLocalOverrideTheme());

	const FString StyleV1Json = TEXT(R"({
		"schemaVersion": 1,
		"useCardStyle": false,
		"theme": "FancyHotReloadTestTheme"
	})");
	TestTrue(TEXT("스타일 파일 v1 저장"), FFileHelper::SaveStringToFile(StyleV1Json, *StylePath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));

	TArray<FFileChangeData> StyleChanges;
	StyleChanges.Emplace(StylePath, FFileChangeData::FCA_Modified);
	Watcher->ProcessFileChanges(StyleChanges, /*bDoFlushImmediately*/ true);

	TestFalse(TEXT("Hot Reload 후 Classic 스타일 즉시 반영"), Context->GetUseCardStyle());
	TestEqual(TEXT("Hot Reload 후 커스텀 테마 이름 즉시 반영"), Context->GetTheme().ThemeName, TestThemeName);
	TestTrue(TEXT("Hot Reload 후 커스텀 테마 AccentColor 반영"), Context->GetTheme().AccentColor.Equals(CustomTheme.AccentColor, 0.02f));

	// 2) .fancytheme.json 컬러 수정 후 Hot Reload 트리거 → 열린 창 테마 즉시 갱신
	CustomTheme.AccentColor = FLinearColor(FColor::FromHex(TEXT("FFDD3322")));
	TestTrue(TEXT("커스텀 테마 파일 v2 덮어쓰기"), CustomTheme.SaveLocalOverrideTheme());

	TArray<FFileChangeData> ThemeChanges;
	ThemeChanges.Emplace(ThemePath, FFileChangeData::FCA_Modified);
	Watcher->ProcessFileChanges(ThemeChanges, /*bDoFlushImmediately*/ true);

	TestTrue(TEXT("테마 파일 수정 후 새 AccentColor 즉시 반영"), Context->GetTheme().AccentColor.Equals(CustomTheme.AccentColor, 0.02f));

	// 2-b) 깨진 테마 JSON → DefaultDark 폴백(단 LayoutModel.ThemeName은 요청 이름 유지) → 복구 시 자동 재반영
	TestTrue(TEXT("깨진 테마 JSON 덮어쓰기"), FFileHelper::SaveStringToFile(TEXT("{ broken theme json !!!"), *ThemePath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));
	Watcher->ProcessFileChanges(ThemeChanges, /*bDoFlushImmediately*/ true);
	TestEqual(TEXT("깨진 테마 JSON 시 CurrentTheme은 DefaultDark로 폴백"), Context->GetTheme().ThemeName, FName(TEXT("DefaultDark")));
	TestEqual(TEXT("깨진 테마 JSON 시에도 LayoutModel.ThemeName은 요청 이름 유지"), Context->GetLayoutModel().ThemeName, TestThemeName);

	CustomTheme.AccentColor = FLinearColor(FColor::FromHex(TEXT("FF3399FF")));
	TestTrue(TEXT("테마 JSON 정상 복구 저장"), CustomTheme.SaveLocalOverrideTheme());
	Watcher->ProcessFileChanges(ThemeChanges, /*bDoFlushImmediately*/ true);
	TestEqual(TEXT("테마 파일 복구 후 커스텀 테마 자동 재반영"), Context->GetTheme().ThemeName, TestThemeName);
	TestTrue(TEXT("테마 파일 복구 후 복구된 AccentColor 즉시 반영"), Context->GetTheme().AccentColor.Equals(CustomTheme.AccentColor, 0.02f));

	// 2-c) 테마 파일명과 JSON themeName 불일치·누락 시 파일명 기준으로 확정되고 DefaultDark를 덮어쓰지 않아야 함
	const FName CanonThemeName(TEXT("FancyCanonFilenameTheme"));
	const FString CanonThemePath = FFancyThemeData::GetLocalOverrideThemeFilePath(CanonThemeName);
	Cleanup.FilePaths.Add(CanonThemePath);

	const FString MissingNameThemeJson = TEXT(R"({
		"schemaVersion": 1,
		"colors": { "accent": "FFAA44EE" }
	})");
	TestTrue(TEXT("themeName 누락 테마 파일 저장"), FFileHelper::SaveStringToFile(MissingNameThemeJson, *CanonThemePath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));
	const FFancyThemeData LoadedMissingName = FFancyThemeData::LoadThemeOrBuiltin(CanonThemeName);
	TestEqual(TEXT("themeName 누락 시 파일명을 정식 ThemeName으로 확정"), LoadedMissingName.ThemeName, CanonThemeName);

	const TArray<FFancyThemeData> AvailableThemes = FFancyThemeData::GetAvailableThemes();
	const FFancyThemeData* BuiltinDefaultInMenu = AvailableThemes.FindByPredicate([](const FFancyThemeData& T)
	{
		return T.ThemeName == FName(TEXT("DefaultDark"));
	});
	TestNotNull(TEXT("내장 DefaultDark 메뉴 항목 존재"), BuiltinDefaultInMenu);
	if (BuiltinDefaultInMenu != nullptr)
	{
		TestTrue(TEXT("themeName 누락 파일이 내장 DefaultDark 색상을 덮어쓰지 않음"),
			BuiltinDefaultInMenu->AccentColor.Equals(FFancyThemeData::MakeDefaultDark().AccentColor, 0.02f));
	}

	const FString MismatchedNameThemeJson = TEXT(R"({
		"schemaVersion": 1,
		"themeName": "TotallyDifferentInnerName",
		"colors": { "accent": "FF22BB88" }
	})");
	TestTrue(TEXT("themeName 불일치 테마 파일 저장"), FFileHelper::SaveStringToFile(MismatchedNameThemeJson, *CanonThemePath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));
	TArray<FString> MismatchWarnings;
	const FFancyThemeData LoadedMismatched = FFancyThemeData::LoadThemeOrBuiltin(CanonThemeName, &MismatchWarnings);
	TestEqual(TEXT("themeName 불일치 시 파일명으로 확정"), LoadedMismatched.ThemeName, CanonThemeName);
	TestTrue(TEXT("themeName 불일치 경고 기록"), MismatchWarnings.Num() > 0);

	// 2-d) Save Style / 외부 스타일 수정 시 현재 활성 탭과 Master-Detail 선택 인덱스 유지 확인
	FFancyTestEntry ExtraEntry0;
	ExtraEntry0.DisplayName = TEXT("Stay0");
	FFancyTestEntry ExtraEntry1;
	ExtraEntry1.DisplayName = TEXT("Stay1");
	PlainObj->Items.Add(ExtraEntry0);
	PlainObj->Items.Add(ExtraEntry1);
	if (TSharedPtr<SFancyMasterDetailPanel> MasterPanel = Window->GetMasterDetailPanel(0))
	{
		MasterPanel->RefreshFromObject();
		const int32 MasterTabIdx = Window->GetActiveTabIndex();
		MasterPanel->SelectIndex(1);
		TestEqual(TEXT("리로드 전 선택 인덱스 1"), MasterPanel->GetSelectedIndex(), 1);

		const FString StyleToggleCardJson = TEXT(R"({
			"schemaVersion": 1,
			"useCardStyle": true,
			"theme": "FancyHotReloadTestTheme"
		})");
		TestTrue(TEXT("스타일 변경 파일 저장"), FFileHelper::SaveStringToFile(StyleToggleCardJson, *StylePath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));
		Watcher->ProcessFileChanges(StyleChanges, /*bDoFlushImmediately*/ true);

		TestEqual(TEXT("스타일 Hot Reload 후 활성 탭 인덱스 유지"), Window->GetActiveTabIndex(), MasterTabIdx);
		if (TSharedPtr<SFancyMasterDetailPanel> RebuiltMasterPanel = Window->GetMasterDetailPanel(0))
		{
			TestEqual(TEXT("스타일 Hot Reload 후 선택 인덱스 1 복원"), RebuiltMasterPanel->GetSelectedIndex(), 1);
		}
	}

	// 3) 깨진 .fancystyle.json 저장 후 Hot Reload 트리거 → 크래시 없이 자동 분석 레이아웃으로 안전 폴백
	TestTrue(TEXT("깨진 스타일 JSON 덮어쓰기"), FFileHelper::SaveStringToFile(TEXT("{ broken style json !!!"), *StylePath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));
	Watcher->ProcessFileChanges(StyleChanges, /*bDoFlushImmediately*/ true);

	TestTrue(TEXT("깨진 스타일 JSON 시 기본 Card 스타일로 폴백"), Context->GetUseCardStyle());
	TestEqual(TEXT("깨진 스타일 JSON 시 기본 테마 DefaultDark로 폴백"), Context->GetTheme().ThemeName, FName(TEXT("DefaultDark")));
	TestEqual(TEXT("깨진 스타일 JSON 시 자동 분석 컨테이너(Items) 보존"), Context->GetLayoutModel().Containers.Num(), 1);

	// 4) 깨진 .fancytheme.json 직접 로드 시 경고 기록 + DefaultDark 안전 폴백
	TestTrue(TEXT("깨진 테마 JSON 덮어쓰기"), FFileHelper::SaveStringToFile(TEXT("{ broken theme json !!!"), *ThemePath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));
	TArray<FString> BrokenThemeWarnings;
	const FFancyThemeData FallbackTheme = FFancyThemeData::LoadThemeOrBuiltin(TestThemeName, &BrokenThemeWarnings);
	TestEqual(TEXT("깨진 테마 JSON 시 DefaultDark 폴백"), FallbackTheme.ThemeName, FName(TEXT("DefaultDark")));
	TestTrue(TEXT("깨진 테마 JSON 시 경고 기록"), BrokenThemeWarnings.Num() > 0);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FFancyPreviewMixed2D3DCoexistenceTest,
	"FancyDetails.Preview.Mixed2DAnd3DWindowCoexistence",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFancyPreviewMixed2D3DCoexistenceTest::RunTest(const FString& Parameters)
{
	// 1) FancyDetailsPreview3D 모듈이 탈착된 상태에서도 3D 필드를 가진 에셋 창이 크래시 없이 열리는지 검증
	const FName Preview3DTypeName(TEXT("Preview3D"));
	const bool bHasPreview3DModule = (FModuleManager::Get().LoadModule(TEXT("FancyDetailsPreview3D")) != nullptr)
		&& FFancyPanelRegistry::Get().HasPanelFactory(Preview3DTypeName);

	UFancyTestMixed2D3DAsset* MixedAsset = NewObject<UFancyTestMixed2D3DAsset>(
		GetTransientPackage(),
		NAME_None,
		RF_Transient | RF_Transactional);
	MixedAsset->IconTexture = UTexture2D::CreateTransient(32, 32, PF_B8G8R8A8, FName(TEXT("T_MixedIcon")));
	MixedAsset->PrimaryModel = NewObject<UStaticMesh>(GetTransientPackage(), NAME_None, RF_Transient);

	if (bHasPreview3DModule == false)
	{
		// 3D 모듈이 없는 빌드에서는 2D 단독으로 안전하게 동작해야 한다.
		TSharedRef<SFancyDetailsWindow> DetachedWindow = SNew(SFancyDetailsWindow)
			.TargetObject(MixedAsset);
		TestFalse(TEXT("3D 모듈 미탑재 시 Preview3DControl==nullptr"), DetachedWindow->GetPreview3DControl().IsValid());
		TestTrue(TEXT("3D 모듈 미탑재 시 2D 프리뷰만 정상 표시"), DetachedWindow->IsPreviewPanelVisible());
		AddWarning(TEXT("FancyDetailsPreview3D 모듈이 없어 2D/3D 공존 스위처 검증을 건너뛰고 탈착 안전성만 확인했습니다."));
		return true;
	}

	TSharedRef<SFancyDetailsWindow> Window = SNew(SFancyDetailsWindow)
		.TargetObject(MixedAsset);

	TSharedPtr<SFancyPreview2DPanel> Preview2D = Window->GetPreview2DPanel();
	TSharedPtr<IFancyPreviewPanelControl> Preview3D = Window->GetPreview3DControl();

	if (TestTrue(TEXT("Preview2D 패널 유효"), Preview2D.IsValid()) == false
		|| TestTrue(TEXT("Preview3D 제어 인터페이스 유효"), Preview3D.IsValid()) == false)
	{
		return false;
	}

	TestEqual(TEXT("2D 항목 1개"), Preview2D->GetPreviewItemCount(), 1);
	TestEqual(TEXT("3D 항목 1개"), Preview3D->GetPreviewItemCount(), 1);
	TestTrue(TEXT("공존 에셋 프리뷰 패널 표시"), Window->IsPreviewPanelVisible());

	// PrimaryModel(3D)에 FancyPreview 메타가 붙었으므로 초기 활성 모드는 3D(1)여야 함
	TestEqual(TEXT("FancyPreview가 3D일 때 초기 모드=3D(1)"), Window->GetActivePreviewModeIndex(), 1);
	TestTrue(TEXT("3D 활성 시 Preview3D IsPanelShown==true"), Preview3D->IsPanelShown());
	TestFalse(TEXT("3D 활성 시 비활성 Preview2D IsPanelShown==false"), Preview2D->IsPanelShown());

	// 대상 전환 회귀(1번): 3D를 보고 있는 상태에서 [2D + 미로드 Soft 3D(FancyPreview 없음)] 에셋으로 전환 시
	// 최종 활성 모드는 2D(0)가 되며, 비활성 3D 패널이 SoftModel을 선행 로드하지 않아야 함.
	FAssetRegistryModule& AssetRegistryModule = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry"));
	TArray<FAssetData> MeshAssets;
	AssetRegistryModule.Get().GetAssetsByClass(UStaticMesh::StaticClass()->GetClassPathName(), MeshAssets, /*bSearchSubClasses*/ false);
	FSoftObjectPath UnloadedMeshPath;
	for (const FAssetData& MeshData : MeshAssets)
	{
		if (MeshData.FastGetAsset(false) == nullptr)
		{
			UnloadedMeshPath = MeshData.GetSoftObjectPath();
			break;
		}
	}
	if (UnloadedMeshPath.IsNull() == false)
	{
		UFancyTestMixed2DSoft3DAsset* SwitchTarget = NewObject<UFancyTestMixed2DSoft3DAsset>(
			GetTransientPackage(),
			NAME_None,
			RF_Transient | RF_Transactional);
		SwitchTarget->IconTexture = MixedAsset->IconTexture;
		SwitchTarget->SoftModel = TSoftObjectPtr<UStaticMesh>(UnloadedMeshPath);

		Window->GetContext()->SetTargetObject(SwitchTarget);
		TestEqual(TEXT("전환 후 FancyPreview 없으므로 2D(0) 모드 선택"), Window->GetActivePreviewModeIndex(), 0);
		TestTrue(TEXT("전환 후 Preview2D 활성"), Preview2D->IsPanelShown());
		TestFalse(TEXT("전환 후 Preview3D 비활성"), Preview3D->IsPanelShown());
		TestTrue(TEXT("3D→2D 대상 전환 시 비활성 3D SoftModel 미로드 유지"), SwitchTarget->SoftModel.Get() == nullptr);

		// A 회귀: 루트 프리뷰 0개 + 배열 항목에 [2D + 미로드 Soft 3D(FancyPreview 없음)]이 있을 때
		// 창 초기 열기와 빈 항목→해당 항목 Master-Detail 선택 전환 모두에서 비활성 3D Soft가 로드되지 않아야 함.
		UFancyTestContainerMixed2DSoft3DAsset* ContainerSwitchAsset = NewObject<UFancyTestContainerMixed2DSoft3DAsset>(
			GetTransientPackage(),
			NAME_None,
			RF_Transient | RF_Transactional);
		FFancyTestMixed2DSoft3DEntry EmptyEntry;
		EmptyEntry.DisplayName = TEXT("EmptyFirst");
		FFancyTestMixed2DSoft3DEntry PopulatedEntry;
		PopulatedEntry.DisplayName = TEXT("MixedSecond");
		PopulatedEntry.EntryIcon = MixedAsset->IconTexture;
		PopulatedEntry.EntrySoftMesh = TSoftObjectPtr<UStaticMesh>(UnloadedMeshPath);
		ContainerSwitchAsset->Entries.Add(EmptyEntry);
		ContainerSwitchAsset->Entries.Add(PopulatedEntry);

		TSharedRef<SFancyDetailsWindow> ContainerWindow = SNew(SFancyDetailsWindow)
			.TargetObject(ContainerSwitchAsset);
		if (TSharedPtr<SFancyMasterDetailPanel> MasterPanel = ContainerWindow->GetMasterDetailPanel(0))
		{
			MasterPanel->SelectIndex(1);
			TestEqual(TEXT("Master-Detail 선택 전환 후 2D(0) 모드 확정"), ContainerWindow->GetActivePreviewModeIndex(), 0);
			TestTrue(TEXT("Master-Detail 선택 전환 시 비활성 3D EntrySoftMesh 미로드 유지"), ContainerSwitchAsset->Entries[1].EntrySoftMesh.Get() == nullptr);
		}

		// 초기 0번 항목부터 [2D + Soft 3D]가 들어 있는 새 창 오픈에서도 3D Soft 미로드 유지
		ContainerSwitchAsset->Entries[0] = PopulatedEntry;
		TSharedRef<SFancyDetailsWindow> InitialContainerWindow = SNew(SFancyDetailsWindow)
			.TargetObject(ContainerSwitchAsset);
		TestEqual(TEXT("초기 0번 항목 2D+Soft3D 창 열기 시 2D(0) 모드"), InitialContainerWindow->GetActivePreviewModeIndex(), 0);
		TestTrue(TEXT("초기 0번 항목 창 열기 시 비활성 3D EntrySoftMesh 미로드 유지"), ContainerSwitchAsset->Entries[0].EntrySoftMesh.Get() == nullptr);

		// 다시 MixedAsset으로 복구
		Window->GetContext()->SetTargetObject(MixedAsset);
	}
	else
	{
		AddWarning(TEXT("미로드 UStaticMesh를 찾지 못해 3D→2D 대상·선택 전환 시 Soft 미로드 회귀 검증을 건너뛰었습니다."));
	}

	// F 탈착 계약 테스트: 3D 모듈이 활성화된 현재 구성에서도 Preview3D 팩토리를 일시 해제해 탈착 안전성을 항상 검증한다.
	{
		FFancyPanelRegistry& Registry = FFancyPanelRegistry::Get();
		const FOnCreateFancyPanel* ExistingFactoryPtr = Registry.FindPanelFactory(Preview3DTypeName);
		if (TestTrue(TEXT("Preview3D 팩토리 백업 조회 성공"), ExistingFactoryPtr != nullptr))
		{
			const FOnCreateFancyPanel SavedFactory = *ExistingFactoryPtr;
			Registry.UnregisterPanelFactory(Preview3DTypeName);

			TSharedRef<SFancyDetailsWindow> DetachedWindow = SNew(SFancyDetailsWindow)
				.TargetObject(MixedAsset);
			TestFalse(TEXT("3D 팩토리 해제 상태에서 Preview3DControl==nullptr"), DetachedWindow->GetPreview3DControl().IsValid());
			TestTrue(TEXT("3D 팩토리 해제 상태에서도 2D 프리뷰 정상 표시"), DetachedWindow->IsPreviewPanelVisible());

			Registry.RegisterPanelFactory(Preview3DTypeName, SavedFactory);
			TestTrue(TEXT("Preview3D 팩토리 복원 완료"), Registry.HasPanelFactory(Preview3DTypeName));
		}
	}

	// 2D(0) 모드로 전환 시 활성·비활성 상태가 정확히 뒤바뀌어야 함
	Window->SetActivePreviewModeIndex(0);
	TestEqual(TEXT("2D 모드 전환 완료"), Window->GetActivePreviewModeIndex(), 0);
	TestTrue(TEXT("2D 활성 시 Preview2D IsPanelShown==true"), Preview2D->IsPanelShown());
	TestFalse(TEXT("2D 활성 시 비활성 Preview3D IsPanelShown==false"), Preview3D->IsPanelShown());

	// 프리뷰 토글 오프 시 2D·3D 모두 숨김 상태여야 함
	Window->SetPreviewExpanded(false);
	TestFalse(TEXT("토글 오프 시 Preview2D IsPanelShown==false"), Preview2D->IsPanelShown());
	TestFalse(TEXT("토글 오프 시 Preview3D IsPanelShown==false"), Preview3D->IsPanelShown());

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FFancyWindowUMGOverridesAndDetachedFallbackTest,
	"FancyDetails.Window.UMGOverridesAndDetachedFallback",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFancyWindowUMGOverridesAndDetachedFallbackTest::RunTest(const FString& Parameters)
{
	FFancyPanelRegistry& Registry = FFancyPanelRegistry::Get();
	const FName UMGSlotType(TEXT("UMGSlot"));
	const FName UMGExtraTabType(TEXT("UMGExtraTab"));
	const FName UMGFullCustomType(TEXT("UMGFullCustom"));

	if (Registry.HasPanelFactory(UMGSlotType) == false)
	{
		AddInfo(TEXT("FancyDetailsUMG 모듈이 로드되지 않은 환경이므로 UMG 통합 검증은 건너뜁니다."));
		return true;
	}

	UFancyTestPreview2DAsset* Target = NewObject<UFancyTestPreview2DAsset>(
		GetTransientPackage(),
		NAME_None,
		RF_Transient | RF_Transactional);
	Target->PrimaryIcon = UTexture2D::CreateTransient(16, 16, PF_B8G8R8A8);

	const FString ValidWidgetPath(TEXT("/Script/FancyDetailsUMG.FancyTestPreviewWidget"));
	FFancyClassUIOverrideSpec OverrideSpec;
	OverrideSpec.PreviewWidgetClassPath = ValidWidgetPath;
	OverrideSpec.FullOverrideWidgetClassPath = ValidWidgetPath;
	FFancyExtraTabSpec ExtraTab;
	ExtraTab.TabName = FName(TEXT("CustomUMGTab"));
	ExtraTab.DisplayName = FText::FromString(TEXT("Custom UMG"));
	ExtraTab.WidgetClassPath = ValidWidgetPath;
	OverrideSpec.ExtraTabs.Add(ExtraTab);

	Registry.RegisterClassUIOverride(UFancyTestPreview2DAsset::StaticClass(), OverrideSpec);

	// 1) FancyDetailsUMG 활성 상태: FullCustom 활성 → Auto View 전환 시 PreviewUMG(2) 우선 + ExtraTab 1개
	{
		TSharedRef<SFancyDetailsWindow> Window = SNew(SFancyDetailsWindow)
			.TargetObject(Target);

		TestTrue(TEXT("FullCustom 오버라이드 사용 가능"), Window->HasFullOverrideAvailable());
		TestTrue(TEXT("FullCustom 기본 활성"), Window->IsFullOverrideActive());
		TestEqual(TEXT("ExtraTab 패널 1개 생성"), Window->GetExtraTabPanelCount(), 1);
		TestTrue(TEXT("FullCustom 활성 중 우측 프리뷰 패널 비표시"), Window->IsPreviewPanelVisible() == false);
		TestTrue(TEXT("FullCustomControl 유효 및 표시 상태"), Window->GetFullCustomControl().IsValid() && Window->GetFullCustomControl()->IsPanelShown());
		TestTrue(TEXT("ExtraTabControl(0) 유효"), Window->GetExtraTabControl(0).IsValid());

		// Auto View로 전환하면 우측 프리뷰 패널이 표시되고 FullCustom은 비표시 상태가 되어야 함
		Window->SetFullOverrideActive(false);
		TestFalse(TEXT("Auto View 전환 완료"), Window->IsFullOverrideActive());
		TestFalse(TEXT("Auto View 전환 후 FullCustomControl IsPanelShown==false"), Window->GetFullCustomControl()->IsPanelShown());
		TestTrue(TEXT("Auto View에서 프리뷰 패널 표시"), Window->IsPreviewPanelVisible());
		TestEqual(TEXT("UMG Preview Slot이 2D보다 우선 선택(모드 2)"), Window->GetActivePreviewModeIndex(), 2);

		TSharedPtr<IFancyPreviewPanelControl> UMGControl = Window->GetPreviewUMGControl();
		TSharedPtr<SFancyPreview2DPanel> Preview2D = Window->GetPreview2DPanel();
		if (TestTrue(TEXT("UMG Preview 컨트롤 유효"), UMGControl.IsValid()) && TestTrue(TEXT("2D Preview 패널 유효"), Preview2D.IsValid()))
		{
			TestTrue(TEXT("UMG 모드 활성 시 UMG IsPanelShown==true"), UMGControl->IsPanelShown());
			TestFalse(TEXT("UMG 모드 활성 시 2D IsPanelShown==false"), Preview2D->IsPanelShown());

			Window->SetActivePreviewModeIndex(0);
			TestEqual(TEXT("2D 모드로 수동 전환"), Window->GetActivePreviewModeIndex(), 0);
			TestTrue(TEXT("2D 모드 전환 후 2D IsPanelShown==true"), Preview2D->IsPanelShown());
			TestFalse(TEXT("2D 모드 전환 후 UMG IsPanelShown==false"), UMGControl->IsPanelShown());
		}
	}

	// 2) 탈착 계약 테스트: UMG 팩토리 3종을 일시 해제해도 크래시 없이 자동 뷰 + 2D 프리뷰로 안전 폴백
	{
		const FOnCreateFancyPanel* SavedSlotPtr = Registry.FindPanelFactory(UMGSlotType);
		const FOnCreateFancyPanel* SavedExtraPtr = Registry.FindPanelFactory(UMGExtraTabType);
		const FOnCreateFancyPanel* SavedFullPtr = Registry.FindPanelFactory(UMGFullCustomType);

		if (TestTrue(TEXT("UMG 팩토리 3종 백업 성공"), SavedSlotPtr != nullptr && SavedExtraPtr != nullptr && SavedFullPtr != nullptr))
		{
			const FOnCreateFancyPanel SavedSlot = *SavedSlotPtr;
			const FOnCreateFancyPanel SavedExtra = *SavedExtraPtr;
			const FOnCreateFancyPanel SavedFull = *SavedFullPtr;

			Registry.UnregisterPanelFactory(UMGSlotType);
			Registry.UnregisterPanelFactory(UMGExtraTabType);
			Registry.UnregisterPanelFactory(UMGFullCustomType);

			TSharedRef<SFancyDetailsWindow> DetachedWindow = SNew(SFancyDetailsWindow)
				.TargetObject(Target);
			TestFalse(TEXT("UMG 탈착 시 FullOverride 미사용"), DetachedWindow->HasFullOverrideAvailable());
			TestEqual(TEXT("UMG 탈착 시 ExtraTab 0개"), DetachedWindow->GetExtraTabPanelCount(), 0);
			TestFalse(TEXT("UMG 탈착 시 PreviewUMGControl==nullptr"), DetachedWindow->GetPreviewUMGControl().IsValid());
			TestTrue(TEXT("UMG 탈착 시에도 2D 프리뷰 정상 폴백"), DetachedWindow->IsPreviewPanelVisible());
			TestEqual(TEXT("UMG 탈착 시 활성 프리뷰 모드 2D(0)"), DetachedWindow->GetActivePreviewModeIndex(), 0);

			Registry.RegisterPanelFactory(UMGSlotType, SavedSlot);
			Registry.RegisterPanelFactory(UMGExtraTabType, SavedExtra);
			Registry.RegisterPanelFactory(UMGFullCustomType, SavedFull);
		}
	}

	Registry.UnregisterClassUIOverride(UFancyTestPreview2DAsset::StaticClass());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FFancyUIPolishDesignHarnessAndSplitterTest,
	"FancyDetails.UI.PolishDesignHarnessAndSplitter",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFancyUIPolishDesignHarnessAndSplitterTest::RunTest(const FString& Parameters)
{
	// 1) DESIGN.md 파생 컬러 토큰(다크/라이트 휘도 분기) 및 FFancyUIThemeBrushes in-place 갱신 확인
	const FFancyThemeData DarkTheme = FFancyThemeData::MakeDefaultDark();
	const FFancyThemeData LightTheme = FFancyThemeData::MakeLight();
	TestFalse(TEXT("DefaultDark는 다크 테마"), DarkTheme.IsLightTheme());
	TestTrue(TEXT("Light는 라이트 테마"), LightTheme.IsLightTheme());
	TestTrue(TEXT("다크 Track은 Shell보다 어둡다"), DarkTheme.GetTrackBackgroundColor().GetLuminance() <= DarkTheme.ShellBackgroundColor.GetLuminance());
	TestTrue(TEXT("다크 Elevated는 Panel보다 밝다"), DarkTheme.GetElevatedBackgroundColor().GetLuminance() >= DarkTheme.PanelBackgroundColor.GetLuminance());
	TestTrue(TEXT("라이트 보더는 어두운 계열"), LightTheme.GetBorderStrongColor().R < 0.2f);
	TestTrue(TEXT("다크 보더는 밝은 계열"), DarkTheme.GetBorderStrongColor().R > 0.8f);

	TSharedRef<FFancyUIThemeBrushes> Brushes = MakeShared<FFancyUIThemeBrushes>(DarkTheme);
	const FSlateBrush* CardBrushPtrBefore = &Brushes->CardBrush;
	Brushes->UpdateFromTheme(LightTheme);
	TestTrue(TEXT("테마 갱신 후 브러시 주소 보존(in-place)"), &Brushes->CardBrush == CardBrushPtrBefore);
	TestEqual(TEXT("테마 갱신 후 CachedTheme 동기화"), Brushes->CachedTheme.ThemeName, LightTheme.ThemeName);

	// 2) Card 기본값 및 3단 SSplitter 드로어 토글 + 폭 비율 기억 확인
	UPackage* TempPkg = CreatePackage(TEXT("/Temp/FancyUIPolishSplitterTestPkg"));
	TempPkg->ClearFlags(RF_Transient);
	if (UObject* Existing = FindObject<UObject>(TempPkg, TEXT("FancyUIPolishSplitterAsset")))
	{
		Existing->ClearFlags(RF_Public | RF_Standalone);
		Existing->Rename(nullptr, GetTransientPackage(), REN_DontCreateRedirectors | REN_NonTransactional | REN_DoNotDirty);
		Existing->MarkAsGarbage();
	}
	UFancyTestPreview2DAsset* Target = NewObject<UFancyTestPreview2DAsset>(
		TempPkg,
		FName(TEXT("FancyUIPolishSplitterTestPkg")),
		RF_Public | RF_Standalone | RF_Transactional);
	// 테스트용 UCLASS(Transient) 플래그로 자동 부여된 RF_Transient를 제거해 실제 에셋 경로(IsAsset()==true)를 검증한다.
	Target->ClearFlags(RF_Transient);
	Target->PrimaryIcon = NewObject<UTexture2D>(GetTransientPackage(), NAME_None, RF_Transient);

	TSharedRef<SFancyDetailsWindow> Window = SNew(SFancyDetailsWindow)
		.TargetObject(Target);

	TestTrue(TEXT("대상은 에셋 판정(IsTargetAsset)"), Window->GetContext()->IsTargetAsset());
	TestTrue(TEXT("기본 밀도 스타일은 Card(true)"), Window->GetContext()->GetUseCardStyle());
	if (TestTrue(TEXT("AllDetailsView 유효"), Window->GetAllDetailsView().IsValid()))
	{
		TestTrue(TEXT("Card 모드에서 실제 IDetailsView::GetStyleKey()==Card"), Window->GetAllDetailsView()->GetStyleKey() == FDetailsViewStyleKeys::Card());
	}
	Window->GetContext()->SetUseCardStyle(false);
	if (TestTrue(TEXT("Classic 전환 후 AllDetailsView 유효"), Window->GetAllDetailsView().IsValid()))
	{
		TestTrue(TEXT("Classic 모드에서 실제 IDetailsView::GetStyleKey()==Classic"), Window->GetAllDetailsView()->GetStyleKey() == FDetailsViewStyleKeys::Classic());
	}
	Window->GetContext()->SetUseCardStyle(true);
	TestEqual(TEXT("초기(브라우저 꺼짐 + 2D 프리뷰 켜짐) 스플리터 슬롯 2개"), Window->GetMainSplitterSlotCount(), 2);

	Window->SetSavedBrowserFraction(0.24f);
	Window->SetSavedPreviewFraction(0.31f);
	Window->SetBrowserExpanded(true);
	TestEqual(TEXT("브라우저 펼침 후 스플리터 슬롯 3개"), Window->GetMainSplitterSlotCount(), 3);
	TestTrue(TEXT("브라우저 폭 비율 유지"), FMath::IsNearlyEqual(Window->GetSavedBrowserFraction(), 0.24f, 0.001f));

	Window->SetPreviewExpanded(false);
	TestEqual(TEXT("프리뷰 접힘 후 스플리터 슬롯 2개"), Window->GetMainSplitterSlotCount(), 2);

	Window->SetPreviewExpanded(true);
	TestEqual(TEXT("프리뷰 재펼침 후 스플리터 슬롯 3개"), Window->GetMainSplitterSlotCount(), 3);
	TestTrue(TEXT("프리뷰 폭 비율 복원"), FMath::IsNearlyEqual(Window->GetSavedPreviewFraction(), 0.31f, 0.001f));

	// 3) UI Scale, FontSizeOffset, FontPath 직렬화 및 클램프 확인
	Window->GetContext()->SetUIScale(1.25f);
	TestTrue(TEXT("UIScale 반영"), FMath::IsNearlyEqual(Window->GetContext()->GetUIScale(), 1.25f, 0.001f));
	Window->GetContext()->SetUIScale(3.0f);
	TestTrue(TEXT("UIScale 상한 1.35 클램프"), FMath::IsNearlyEqual(Window->GetContext()->GetUIScale(), 1.35f, 0.001f));

	const FString StyleScaleJson = FFancyStyleSheetSerializer::ExportToJsonString(Window->GetContext()->GetLayoutModel());
	FFancyLayoutModel ParsedScaleModel;
	TArray<FString> ScaleWarnings;
	TestTrue(TEXT("UIScale 포함 StyleSheet 왕복"), FFancyStyleSheetSerializer::ImportFromJsonString(
		StyleScaleJson,
		Target->GetClass(),
		Window->GetContext()->GetLayoutModel(),
		ParsedScaleModel,
		ScaleWarnings));
	TestTrue(TEXT("UIScale 역직렬화 복원"), FMath::IsNearlyEqual(ParsedScaleModel.UIScale, 1.35f, 0.001f));

	FFancyThemeData FontTheme = FFancyThemeData::MakeDefaultDark();
	FontTheme.FontPath = TEXT("NonExistentCustomFont.ttf");
	FontTheme.FontSizeOffset = 2.0f;
	const FString FontThemeJson = FontTheme.ToJsonString();
	FFancyThemeData ParsedFontTheme;
	TestTrue(TEXT("Font 필드 포함 Theme 왕복"), FFancyThemeData::FromJsonString(FontThemeJson, ParsedFontTheme));
	TestEqual(TEXT("FontPath 복원"), ParsedFontTheme.FontPath, FString(TEXT("NonExistentCustomFont.ttf")));
	TestTrue(TEXT("FontSizeOffset 복원"), FMath::IsNearlyEqual(ParsedFontTheme.FontSizeOffset, 2.0f, 0.01f));
	TestTrue(TEXT("존재하지 않는 FontPath는 빈 경로로 안전 폴백"), ParsedFontTheme.ResolveFontFilePath().IsEmpty());

	// 4) 단축키 동작 검증 (Master-Detail: Ctrl+D 복제, Alt+Up 이동, Delete 삭제 / Window: F5 재검증)
	UFancyTestPlainObject* ShortcutObj = NewObject<UFancyTestPlainObject>(
		GetTransientPackage(),
		NAME_None,
		RF_Transient | RF_Transactional);
	FFancyTestEntry E0;
	E0.DisplayName = TEXT("First");
	ShortcutObj->Items.Add(E0);

	TSharedRef<SFancyDetailsWindow> ShortcutWindow = SNew(SFancyDetailsWindow)
		.TargetObject(ShortcutObj);
	TSharedPtr<SFancyMasterDetailPanel> ShortcutMaster = ShortcutWindow->GetMasterDetailPanel(0);
	if (TestTrue(TEXT("단축키 테스트 Master-Detail 유효"), ShortcutMaster.IsValid()))
	{
		ShortcutMaster->SelectIndex(0);
		TestEqual(TEXT("초기 항목 1개"), ShortcutMaster->GetElementCount(), 1);

		const FModifierKeysState CtrlOnly(false, false, true, false, false, false, false, false, false);
		const FModifierKeysState AltOnly(false, false, false, false, true, false, false, false, false);
		const FModifierKeysState NoMods;

		const FKeyEvent CtrlDEvent(EKeys::D, CtrlOnly, 0, false, 0, 0);
		TestTrue(TEXT("Ctrl+D 복제 단축키 처리"), ShortcutMaster->HandleShortcutKey(CtrlDEvent));
		TestEqual(TEXT("Ctrl+D 후 항목 2개"), ShortcutMaster->GetElementCount(), 2);
		TestEqual(TEXT("Ctrl+D 후 선택 인덱스 1"), ShortcutMaster->GetSelectedIndex(), 1);

		const FKeyEvent AltUpEvent(EKeys::Up, AltOnly, 0, false, 0, 0);
		TestTrue(TEXT("Alt+Up 이동 단축키 처리"), ShortcutMaster->HandleShortcutKey(AltUpEvent));
		TestEqual(TEXT("Alt+Up 후 선택 인덱스 0"), ShortcutMaster->GetSelectedIndex(), 0);

		const FKeyEvent DelEvent(EKeys::Delete, NoMods, 0, false, 0, 0);
		TestTrue(TEXT("Delete 삭제 단축키 처리"), ShortcutMaster->HandleShortcutKey(DelEvent));
		TestEqual(TEXT("Delete 후 항목 1개"), ShortcutMaster->GetElementCount(), 1);
	}

	const FKeyEvent F5Event(EKeys::F5, FModifierKeysState(), 0, false, 0, 0);
	TestTrue(TEXT("F5 재검증 단축키 처리"), ShortcutWindow->OnKeyDown(FGeometry(), F5Event).IsEventHandled());

	// 5) SameClass 대상 전환(SetTargetObject) 및 테마 변경 시 사용자 UI Scale / FontSizeOffset 유지 검증
	UFancyTestPreview2DAsset* SecondTarget = NewObject<UFancyTestPreview2DAsset>(
		GetTransientPackage(),
		NAME_None,
		RF_Transient | RF_Transactional);
	Window->GetContext()->SetUIScale(1.20f);
	Window->GetContext()->SetFontSizeOffset(1.5f);
	Window->GetContext()->SetTargetObject(SecondTarget);
	TestTrue(TEXT("대상 전환 후 UIScale 1.20 유지"), FMath::IsNearlyEqual(Window->GetContext()->GetUIScale(), 1.20f, 0.001f));
	TestTrue(TEXT("대상 전환 후 FontSizeOffset 1.5 유지"), FMath::IsNearlyEqual(Window->GetContext()->GetTheme().FontSizeOffset, 1.5f, 0.001f));
	Window->GetContext()->SetThemeByName(TEXT("Light"));
	TestTrue(TEXT("테마 변경 후에도 사용자 FontSizeOffset 1.5 유지"), FMath::IsNearlyEqual(Window->GetContext()->GetTheme().FontSizeOffset, 1.5f, 0.001f));

	// 6) Master-Detail TArray 드래그 앤 드롭 재정렬(MoveElementToIndex) 검증
	UFancyTestPlainObject* ReorderObj = NewObject<UFancyTestPlainObject>(
		GetTransientPackage(),
		NAME_None,
		RF_Transient | RF_Transactional);
	FFancyTestEntry R0;
	R0.DisplayName = TEXT("Alpha");
	FFancyTestEntry R1;
	R1.DisplayName = TEXT("Beta");
	FFancyTestEntry R2;
	R2.DisplayName = TEXT("Gamma");
	ReorderObj->Items.Add(R0);
	ReorderObj->Items.Add(R1);
	ReorderObj->Items.Add(R2);

	TSharedRef<SFancyDetailsWindow> ReorderWindow = SNew(SFancyDetailsWindow)
		.TargetObject(ReorderObj);
	if (TSharedPtr<SFancyMasterDetailPanel> ReorderMaster = ReorderWindow->GetMasterDetailPanel(0))
	{
		TestTrue(TEXT("TArray 재정렬 가능"), ReorderMaster->CanReorderElements());
		TestTrue(TEXT("0 -> 2 이동 성공"), ReorderMaster->MoveElementToIndex(0, 2));
		TestEqual(TEXT("0 -> 2 이동 후 선택 인덱스 2"), ReorderMaster->GetSelectedIndex(), 2);
		TestEqual(TEXT("0 -> 2 후 [0]==Beta"), ReorderObj->Items[0].DisplayName, FString(TEXT("Beta")));
		TestEqual(TEXT("0 -> 2 후 [1]==Gamma"), ReorderObj->Items[1].DisplayName, FString(TEXT("Gamma")));
		TestEqual(TEXT("0 -> 2 후 [2]==Alpha"), ReorderObj->Items[2].DisplayName, FString(TEXT("Alpha")));

		TestTrue(TEXT("2 -> 0 이동 성공"), ReorderMaster->MoveElementToIndex(2, 0));
		TestEqual(TEXT("2 -> 0 이동 후 선택 인덱스 0"), ReorderMaster->GetSelectedIndex(), 0);
		TestEqual(TEXT("2 -> 0 후 [0]==Alpha"), ReorderObj->Items[0].DisplayName, FString(TEXT("Alpha")));
		TestEqual(TEXT("2 -> 0 후 [1]==Beta"), ReorderObj->Items[1].DisplayName, FString(TEXT("Beta")));
		TestEqual(TEXT("2 -> 0 후 [2]==Gamma"), ReorderObj->Items[2].DisplayName, FString(TEXT("Gamma")));

		TestFalse(TEXT("동일 인덱스 이동 거부"), ReorderMaster->MoveElementToIndex(1, 1));
	}

	// 7) Instanced UObject* TArray 직접 언래핑(전용 IDetailsView) 및 nullptr 폴백 검증
	UFancyTestSkillLikeAsset* InstancedAsset = NewObject<UFancyTestSkillLikeAsset>(
		GetTransientPackage(),
		NAME_None,
		RF_Transient | RF_Transactional);
	UFancyTestSubObject* Effect0 = NewObject<UFancyTestSubObject>(InstancedAsset, NAME_None, RF_Transactional);
	Effect0->TagName = FName(TEXT("Effect.Damage"));
	Effect0->Multiplier = 2.0f;
	InstancedAsset->Effects.Add(Effect0);
	InstancedAsset->Effects.Add(nullptr);

	TSharedRef<SFancyDetailsWindow> InstancedWindow = SNew(SFancyDetailsWindow)
		.TargetObject(InstancedAsset);
	if (TSharedPtr<SFancyMasterDetailPanel> EffectsMaster = InstancedWindow->GetMasterDetailPanel(0))
	{
		EffectsMaster->SelectIndex(0);
		TestTrue(TEXT("유효한 Instanced UObject* 선택 시 직접 언래핑 뷰 활성"), EffectsMaster->IsUsingInstancedObjectView());
		TestTrue(TEXT("직접 언래핑 대상 == Effect0"), EffectsMaster->GetBoundInstancedObject() == Effect0);

		EffectsMaster->SelectIndex(1);
		TestFalse(TEXT("nullptr Instanced 항목 선택 시 폴백 뷰 복귀"), EffectsMaster->IsUsingInstancedObjectView());
		TestTrue(TEXT("nullptr 선택 시 바인딩 해제"), EffectsMaster->GetBoundInstancedObject() == nullptr);

		EffectsMaster->SelectIndex(0);
		TestTrue(TEXT("다시 유효 항목 선택 시 직접 언래핑 복귀"), EffectsMaster->IsUsingInstancedObjectView());
		TestTrue(TEXT("다시 Effect0 바인딩"), EffectsMaster->GetBoundInstancedObject() == Effect0);
	}

	// 8) 중첩 Struct 1단계 자동 펼침 필터(인라인 엔진 구조체 제외) 검증
	const FProperty* ColorProp = UFancyTestRichAsset::StaticClass()->FindPropertyByName(GET_MEMBER_NAME_CHECKED(UFancyTestRichAsset, TintColor));
	const FProperty* PayloadProp = UFancyTestWrapperAsset::StaticClass()->FindPropertyByName(GET_MEMBER_NAME_CHECKED(UFancyTestWrapperAsset, Wrapper));
	TestFalse(TEXT("FLinearColor는 인라인 위젯이므로 자동 펼침 제외"), FancyUI::ShouldAutoExpandStructProperty(ColorProp));
	TestTrue(TEXT("일반 중첩 게임플레이 구조체는 자동 펼침 대상"), FancyUI::ShouldAutoExpandStructProperty(PayloadProp));

	Target->ClearFlags(RF_Public | RF_Standalone);
	TempPkg->SetFlags(RF_Transient);
	Target->MarkAsGarbage();
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

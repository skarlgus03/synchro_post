#include "Core/FancyDetailsContext.h"
#include "Core/FancyPropertyAnalyzer.h"
#include "Core/FancyTheme.h"
#include "Editor.h"
#include "Engine/Blueprint.h"
#include "HAL/PlatformTime.h"
#include "IDetailsView.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/AutomationTest.h"
#include "Modules/ModuleManager.h"
#include "Panels/SFancyDetailsWindow.h"
#include "Panels/SFancyMasterDetailPanel.h"
#include "PropertyEditorModule.h"
#include "PropertyHandle.h"
#include "ScopedTransaction.h"
#include "Serialization/FancyStyleSheetSerializer.h"
#include "Tests/FancyDetailsTestTypes.h"
#include "UObject/Package.h"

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

	NameMapPanel->SelectIndex(0);
	const int32 CallbackBeforeDup = MapAsset->PostEditChangeChainCallCount;
	TestTrue(TEXT("FName Map Duplicate 성공"), NameMapPanel->DuplicateSelectedElement());
	TestEqual(TEXT("FName Map Duplicate 후 3개"), NameMapPanel->GetElementCount(), 3);
	TestTrue(TEXT("유일 키 Key_Fire_Copy 생성"), MapAsset->EntryById.Contains(FName(TEXT("Key_Fire_Copy"))));
	if (const FFancyTestEntry* Copied = MapAsset->EntryById.Find(FName(TEXT("Key_Fire_Copy"))))
	{
		TestEqual(TEXT("복제된 Map 값 Power=99 일치"), Copied->Power, 99);
		TestEqual(TEXT("복제된 Map 값 DisplayName 일치"), Copied->DisplayName, FString(TEXT("Fire")));
	}
	TestTrue(TEXT("Map 복제 시 PostEditChangeChainProperty 호출"), MapAsset->PostEditChangeChainCallCount > CallbackBeforeDup);

	if (GEditor != nullptr && GEditor->Trans != nullptr)
	{
		GEditor->UndoTransaction();
		TestEqual(TEXT("Map Duplicate Undo 후 2개 복원"), MapAsset->EntryById.Num(), 2);
		TestFalse(TEXT("Map Duplicate Undo 후 Key_Fire_Copy 제거"), MapAsset->EntryById.Contains(FName(TEXT("Key_Fire_Copy"))));
	}

	TSharedPtr<SFancyMasterDetailPanel> IntMapPanel = DetailsWindow->GetMasterDetailPanel(2);
	if (TestTrue(TEXT("int32 Map 패널 생성 확인"), IntMapPanel.IsValid()))
	{
		TestTrue(TEXT("int32 Map Duplicate 성공"), IntMapPanel->DuplicateSelectedElement());
		TestTrue(TEXT("int32 Map 유일 키 11 생성"), MapAsset->EntryByInt.Contains(11));
		if (const FFancyTestEntry* CopiedInt = MapAsset->EntryByInt.Find(11))
		{
			TestEqual(TEXT("int32 Map 복제 값 Power=50"), CopiedInt->Power, 50);
		}
	}

	TSharedPtr<SFancyMasterDetailPanel> EnumMapPanel = DetailsWindow->GetMasterDetailPanel(3);
	if (TestTrue(TEXT("UEnum Map 패널 생성 확인"), EnumMapPanel.IsValid()))
	{
		TestTrue(TEXT("UEnum Map Duplicate 성공"), EnumMapPanel->DuplicateSelectedElement());
		TestTrue(TEXT("UEnum Map 유일 키 Beta 생성"), MapAsset->EntryByEnum.Contains(EFancyTestKeyEnum::Beta));
		if (const FFancyTestEntry* CopiedEnum = MapAsset->EntryByEnum.Find(EFancyTestKeyEnum::Beta))
		{
			TestEqual(TEXT("UEnum Map 복제 값 Power=30"), CopiedEnum->Power, 30);
		}
	}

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

#endif // WITH_DEV_AUTOMATION_TESTS

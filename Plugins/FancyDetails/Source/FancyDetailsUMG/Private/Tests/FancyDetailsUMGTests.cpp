#include "CoreMinimal.h"

#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetBlueprintGeneratedClass.h"
#include "Blueprint/WidgetTree.h"
#include "Components/PanelSlot.h"
#include "Components/TextBlock.h"
#include "Core/FancyDetailsContext.h"
#include "Core/FancyPanelRegistry.h"
#include "Core/FancyPropertyAnalyzer.h"
#include "Editor.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "FancyDetailsUMGModule.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/AutomationTest.h"
#include "Panels/SFancyUMGHostPanel.h"
#include "PropertyEditorDelegates.h"
#include "Serialization/FancyStyleSheetSerializer.h"
#include "Subsystem/FancyUMGHostSubsystem.h"
#include "Tests/FancyDetailsUMGTestTypes.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/UObjectGlobals.h"
#include "WidgetBlueprint.h"
#include "Widgets/FancyAssetListView.h"
#include "Widgets/FancyCategoryDetailsView.h"
#include "Widgets/FancyMasterDetailView.h"
#include "Widgets/FancyPreviewViewport.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace FancyDetailsUMGTestsPrivate
{
	class FFancyTestCategoryDetailsProbe : public UFancyCategoryDetailsView
	{
	public:
		bool ProbeRowVisible(FName RowName, FName ParentName) const
		{
			return GetIsRowVisible(RowName, ParentName);
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FFancyUMGContractEnforcementTest,
	"FancyDetails.UMG.ContractEnforcement",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFancyUMGContractEnforcementTest::RunTest(const FString& Parameters)
{
	UFancyUMGHostSubsystem* Subsystem = UFancyUMGHostSubsystem::Get();
	if (TestNotNull(TEXT("UFancyUMGHostSubsystem 유효"), Subsystem) == false)
	{
		return false;
	}

	// 1) IFancyPreviewWidget 미구현 런타임 게임 WBP는 경로 해석·생성 모두 거부되어야 함
	FString RejectReason;
	UClass* InvalidClass = UFancyUMGHostSubsystem::ResolvePreviewWidgetClassFromPath(
		UFancyTestRuntimeOnlyWidget::StaticClass()->GetPathName(),
		RejectReason);
	TestNull(TEXT("IFancyPreviewWidget 미구현 클래스 경로 해석 거부"), InvalidClass);
	TestFalse(TEXT("거부 사유 문자열 기록"), RejectReason.IsEmpty());

	FString CreateRejectReason;
	UUserWidget* RejectedWidget = Subsystem->CreateHostedWidget(UFancyTestRuntimeOnlyWidget::StaticClass(), CreateRejectReason);
	TestNull(TEXT("IFancyPreviewWidget 미구현 위젯 생성 거부"), RejectedWidget);
	TestFalse(TEXT("위젯 생성 거부 사유 기록"), CreateRejectReason.IsEmpty());

	// 2) IFancyPreviewWidget 구현 클래스는 정상 허용
	FString ValidRejectReason;
	UClass* ValidClass = UFancyUMGHostSubsystem::ResolvePreviewWidgetClassFromPath(
		UFancyTestPreviewWidget::StaticClass()->GetPathName(),
		ValidRejectReason);
	TestEqual(TEXT("계약 준수 클래스 경로 해석 성공"), ValidClass, UFancyTestPreviewWidget::StaticClass());
	TestTrue(TEXT("계약 준수 시 거부 사유 비어 있음"), ValidRejectReason.IsEmpty());

	// 3) SFancyUMGHostPanel에서 거부된 경로 지정 시 크래시 없이 RejectReason을 보관하고 위젯 미생성
	TSharedRef<FFancyDetailsContext> Context = MakeShared<FFancyDetailsContext>();
	UFancyTestUMGTargetAsset* Target = NewObject<UFancyTestUMGTargetAsset>(GetTransientPackage(), NAME_None, RF_Transient | RF_Transactional);
	Context->SetTargetObject(Target);

	TSharedRef<SFancyUMGHostPanel> RejectedHost = SNew(SFancyUMGHostPanel)
		.Context(Context)
		.HostMode(EFancyUMGHostMode::ExtraTab)
		.FixedWidgetClassPath(UFancyTestRuntimeOnlyWidget::StaticClass()->GetPathName());

	TestNull(TEXT("계약 위반 호스트 패널은 위젯 미생성"), RejectedHost->GetHostedWidget());
	TestFalse(TEXT("계약 위반 호스트 패널에 RejectReason 보관"), RejectedHost->GetLastRejectReason().IsEmpty());

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FFancyUMGTransientAndLevelNotDirtyTest,
	"FancyDetails.UMG.TransientAndLevelNotDirty",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFancyUMGTransientAndLevelNotDirtyTest::RunTest(const FString& Parameters)
{
	UWorld* EditorWorld = UFancyUMGHostSubsystem::GetSafeEditorWorld();
	if (TestNotNull(TEXT("에디터 월드 유효"), EditorWorld) == false)
	{
		return false;
	}

	UPackage* WorldPackage = EditorWorld->GetOutermost();
	const bool bWasDirtyBefore = (WorldPackage != nullptr) ? WorldPackage->IsDirty() : false;
	if (WorldPackage != nullptr)
	{
		WorldPackage->SetDirtyFlag(false);
	}

	UFancyTestUMGTargetAsset* Target = NewObject<UFancyTestUMGTargetAsset>(GetTransientPackage(), NAME_None, RF_Transient | RF_Transactional);
	TSharedRef<FFancyDetailsContext> Context = MakeShared<FFancyDetailsContext>();
	Context->SetTargetObject(Target);

	TSharedRef<SFancyUMGHostPanel> HostPanel = SNew(SFancyUMGHostPanel)
		.Context(Context)
		.HostMode(EFancyUMGHostMode::PreviewSlot);
	HostPanel->SetPanelShown(true);

	UFancyTestPreviewWidget* HostedWidget = Cast<UFancyTestPreviewWidget>(HostPanel->GetHostedWidget());
	if (TestNotNull(TEXT("PreviewSlot 위젯 정상 생성"), HostedWidget) == false)
	{
		return false;
	}

	// 루트, WidgetTree, 일반 UWidget, UPanelSlot, 중첩 UUserWidget과 그 내부 자식까지 모두 RF_Transient 확인
	TestTrue(TEXT("루트 UUserWidget RF_Transient"), HostedWidget->HasAnyFlags(RF_Transient));
	if (TestNotNull(TEXT("루트 WidgetTree 존재"), HostedWidget->WidgetTree.Get()))
	{
		TestTrue(TEXT("루트 WidgetTree RF_Transient"), HostedWidget->WidgetTree->HasAnyFlags(RF_Transient));
	}

	UTextBlock* InnerText = HostedWidget->GetInnerTextBlock();
	if (TestNotNull(TEXT("내부 일반 UTextBlock 존재"), InnerText))
	{
		TestTrue(TEXT("일반 UTextBlock RF_Transient"), InnerText->HasAnyFlags(RF_Transient));
		if (TestNotNull(TEXT("일반 UTextBlock UPanelSlot 존재"), InnerText->Slot.Get()))
		{
			TestTrue(TEXT("일반 UPanelSlot RF_Transient"), InnerText->Slot->HasAnyFlags(RF_Transient));
		}
		InnerText->Modify();
	}

	UTextBlock* DynamicChild = HostedWidget->GetDynamicChildText();
	if (TestNotNull(TEXT("SetPreviewData 내부 동적 생성 UTextBlock 존재"), DynamicChild))
	{
		TestTrue(TEXT("SetPreviewData 동적 자식 UTextBlock RF_Transient"), DynamicChild->HasAnyFlags(RF_Transient));
		if (TestNotNull(TEXT("SetPreviewData 동적 자식 UPanelSlot 존재"), DynamicChild->Slot.Get()))
		{
			TestTrue(TEXT("SetPreviewData 동적 자식 UPanelSlot RF_Transient"), DynamicChild->Slot->HasAnyFlags(RF_Transient));
		}
		DynamicChild->Modify();
	}

	UFancyTestNestedChildWidget* NestedChild = HostedWidget->GetNestedChildWidget();
	if (TestNotNull(TEXT("중첩 UUserWidget 존재"), NestedChild))
	{
		TestTrue(TEXT("중첩 UUserWidget RF_Transient"), NestedChild->HasAnyFlags(RF_Transient));
		if (TestNotNull(TEXT("중첩 UUserWidget WidgetTree 존재"), NestedChild->WidgetTree.Get()))
		{
			TestTrue(TEXT("중첩 WidgetTree RF_Transient"), NestedChild->WidgetTree->HasAnyFlags(RF_Transient));
			TArray<UWidget*> NestedWidgets;
			NestedChild->WidgetTree->GetAllWidgets(NestedWidgets);
			TestTrue(TEXT("중첩 WidgetTree 내부 위젯 1개 이상"), NestedWidgets.Num() > 0);
			for (UWidget* Child : NestedWidgets)
			{
				TestTrue(TEXT("중첩 내부 일반 UWidget RF_Transient"), Child->HasAnyFlags(RF_Transient));
			}
		}
	}

	HostedWidget->Modify();

	if (WorldPackage != nullptr)
	{
		TestFalse(TEXT("UMG 위젯 생성·Modify 후에도 레벨 패키지 Dirty=false"), WorldPackage->IsDirty());
		WorldPackage->SetDirtyFlag(bWasDirtyBefore);
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FFancyUMGMapChangeAndWorldGCLeakZeroTest,
	"FancyDetails.UMG.MapChangeAndWorldGCLeakZero",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFancyUMGMapChangeAndWorldGCLeakZeroTest::RunTest(const FString& Parameters)
{
	UFancyUMGHostSubsystem* Subsystem = UFancyUMGHostSubsystem::Get();
	if (TestNotNull(TEXT("UFancyUMGHostSubsystem 유효"), Subsystem) == false || TestNotNull(TEXT("GEditor 유효"), GEditor) == false)
	{
		return false;
	}

	const int32 BaseHostedCount = Subsystem->GetHostedWidgetCount();

	TStrongObjectPtr<UFancyTestUMGTargetAsset> Target(NewObject<UFancyTestUMGTargetAsset>(
		GetTransientPackage(),
		NAME_None,
		RF_Transient | RF_Transactional));
	TSharedRef<FFancyDetailsContext> Context = MakeShared<FFancyDetailsContext>();
	Context->SetTargetObject(Target.Get());

	{
		TSharedRef<SFancyUMGHostPanel> HostPanel = SNew(SFancyUMGHostPanel)
			.Context(Context)
			.HostMode(EFancyUMGHostMode::PreviewSlot);
		HostPanel->SetPanelShown(true);

		if (TestNotNull(TEXT("초기 위젯 생성 성공"), HostPanel->GetHostedWidget()) == false)
		{
			return false;
		}
		TestEqual(TEXT("서브시스템 강참조 1 증가"), Subsystem->GetHostedWidgetCount(), BaseHostedCount + 1);

		// 맵 5회 연속 전환: 이전 UWorld가 GC Leak 없이 회수되고, 새 월드에서 위젯이 자동 재생성되어야 함
		for (int32 Iter = 0; Iter < 5; ++Iter)
		{
			TWeakObjectPtr<UWorld> PrevWorld = UFancyUMGHostSubsystem::GetSafeEditorWorld();
			const int32 PrevCreationCount = HostPanel->GetWidgetCreationCount();

			GEditor->NewMap();
			CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);

			UWorld* NewWorld = UFancyUMGHostSubsystem::GetSafeEditorWorld();
			TestNotNull(TEXT("맵 전환 후 새 에디터 월드 유효"), NewWorld);
			TestFalse(
				FString::Printf(TEXT("맵 전환 #%d 후 이전 UWorld GC 수거 완료(World GC Leak 0)"), Iter + 1),
				PrevWorld.IsValid());

			UFancyTestPreviewWidget* RebuiltWidget = Cast<UFancyTestPreviewWidget>(HostPanel->GetHostedWidget());
			TestNotNull(FString::Printf(TEXT("맵 전환 #%d 후 위젯 자동 재생성"), Iter + 1), RebuiltWidget);
			if (RebuiltWidget != nullptr)
			{
				TestEqual(
					FString::Printf(TEXT("맵 전환 #%d 후 위젯 월드가 새 에디터 월드와 일치"), Iter + 1),
					RebuiltWidget->GetWorld(),
					NewWorld);
				TestEqual(
					FString::Printf(TEXT("맵 전환 #%d 후 대상 데이터 자동 재주입"), Iter + 1),
					RebuiltWidget->LastReceivedTarget.Get(),
					static_cast<UObject*>(Target.Get()));
			}
			TestTrue(
				FString::Printf(TEXT("맵 전환 #%d 후 생성 카운트 증가"), Iter + 1),
				HostPanel->GetWidgetCreationCount() > PrevCreationCount);
		}

		// PIE 진입/종료 상태 전환: 크래시 없이 에디터 월드 위젯 유지 및 복구
		UWorld* WorldBeforePIE = UFancyUMGHostSubsystem::GetSafeEditorWorld();
		Subsystem->NotifyPIEStateChanged(/*bIsStartingPIE*/ true);
		TestTrue(TEXT("PreBeginPIE 후 Subsystem GetIsInPIE==true"), Subsystem->GetIsInPIE());
		Subsystem->NotifyPIEStateChanged(/*bIsStartingPIE*/ false);
		TestFalse(TEXT("EndPIE 후 Subsystem GetIsInPIE==false"), Subsystem->GetIsInPIE());

		UFancyTestPreviewWidget* WidgetAfterPIE = Cast<UFancyTestPreviewWidget>(HostPanel->GetHostedWidget());
		TestNotNull(TEXT("PIE 왕복 후 위젯 유효"), WidgetAfterPIE);
		if (WidgetAfterPIE != nullptr)
		{
			TestEqual(TEXT("PIE 왕복 후에도 에디터 월드 유지"), WidgetAfterPIE->GetWorld(), WorldBeforePIE);
		}
	}

	// 호스트 소멸 후 서브시스템 강참조 원복 확인
	TestEqual(TEXT("호스트 소멸 후 HostedWidgets 카운트 원복"), Subsystem->GetHostedWidgetCount(), BaseHostedCount);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FFancyUMGBlueprintRecompileLiveReloadTest,
	"FancyDetails.UMG.BlueprintRecompileLiveReload",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFancyUMGBlueprintRecompileLiveReloadTest::RunTest(const FString& Parameters)
{
	// Transient 패키지에 UFancyTestPreviewWidget 파생 WBP 동적 생성 후 컴파일
	UBlueprint* CreatedBP = FKismetEditorUtilities::CreateBlueprint(
		UFancyTestPreviewWidget::StaticClass(),
		GetTransientPackage(),
		MakeUniqueObjectName(GetTransientPackage(), UWidgetBlueprint::StaticClass(), TEXT("WBP_FancyLiveReloadTest")),
		BPTYPE_Normal,
		UWidgetBlueprint::StaticClass(),
		UWidgetBlueprintGeneratedClass::StaticClass());

	TStrongObjectPtr<UWidgetBlueprint> TestWBP(Cast<UWidgetBlueprint>(CreatedBP));
	if (TestNotNull(TEXT("테스트 UWidgetBlueprint 생성 성공"), TestWBP.Get()) == false)
	{
		return false;
	}
	TestWBP->SetFlags(RF_Transient);
	FKismetEditorUtilities::CompileBlueprint(TestWBP.Get());

	if (TestNotNull(TEXT("초기 컴파일 후 GeneratedClass 유효"), TestWBP->GeneratedClass.Get()) == false)
	{
		return false;
	}

	TStrongObjectPtr<UFancyTestUMGTargetAsset> Target(NewObject<UFancyTestUMGTargetAsset>(
		GetTransientPackage(),
		NAME_None,
		RF_Transient | RF_Transactional));
	TSharedRef<FFancyDetailsContext> Context = MakeShared<FFancyDetailsContext>();
	Context->SetTargetObject(Target.Get());

	// Blueprint 에셋 경로 자체를 전달해 GeneratedClass 자동 해석까지 검증
	TSharedRef<SFancyUMGHostPanel> HostPanel = SNew(SFancyUMGHostPanel)
		.Context(Context)
		.HostMode(EFancyUMGHostMode::ExtraTab)
		.FixedWidgetClassPath(TestWBP->GetPathName());

	TWeakObjectPtr<UUserWidget> InitialWidget = HostPanel->GetHostedWidget();
	if (TestTrue(TEXT("WBP 에셋 경로 호스팅 성공"), InitialWidget.IsValid()) == false)
	{
		return false;
	}
	const int32 CountBeforeRecompile = HostPanel->GetWidgetCreationCount();

	// 리컴파일 트리거 → OnCompiled() 경유 라이브 리로드 확인
	FKismetEditorUtilities::CompileBlueprint(TestWBP.Get());

	UFancyTestPreviewWidget* ReloadedWidget = Cast<UFancyTestPreviewWidget>(HostPanel->GetHostedWidget());
	TestNotNull(TEXT("WBP 리컴파일 후 새 위젯 자동 재생성"), ReloadedWidget);
	TestTrue(TEXT("리컴파일 후 생성 카운트 증가"), HostPanel->GetWidgetCreationCount() > CountBeforeRecompile);
	if (ReloadedWidget != nullptr)
	{
		TestNotEqual(TEXT("리컴파일 후 이전 위젯 인스턴스와 다른 새 인스턴스"), static_cast<UUserWidget*>(ReloadedWidget), InitialWidget.Get());
		TestEqual(TEXT("새 위젯 클래스가 최신 GeneratedClass와 일치"), ReloadedWidget->GetClass(), TestWBP->GeneratedClass.Get());
		TestEqual(TEXT("리컴파일 후 대상 데이터 자동 재주입"), ReloadedWidget->LastReceivedTarget.Get(), static_cast<UObject*>(Target.Get()));
		TestTrue(TEXT("리컴파일 후 새 위젯도 RF_Transient 마킹"), ReloadedWidget->HasAnyFlags(RF_Transient));
	}

	// 숨김 상태(bIsPanelShown==false)에서 WBP 리컴파일 시 Reinstanced 고아 위젯 즉시 파기 + 재표시 시 최신 클래스로 지연 생성
	HostPanel->SetPanelShown(false);
	const int32 CountBeforeHiddenRecompile = HostPanel->GetWidgetCreationCount();
	FKismetEditorUtilities::CompileBlueprint(TestWBP.Get());
	TestNull(TEXT("숨김 상태 리컴파일 후 Reinstanced 옛 위젯 즉시 파기"), HostPanel->GetHostedWidget());
	TestEqual(TEXT("숨김 상태 리컴파일에서는 즉시 재생성하지 않음"), HostPanel->GetWidgetCreationCount(), CountBeforeHiddenRecompile);

	HostPanel->SetPanelShown(true);
	UFancyTestPreviewWidget* ReshownWidget = Cast<UFancyTestPreviewWidget>(HostPanel->GetHostedWidget());
	TestNotNull(TEXT("재표시 시 최신 GeneratedClass로 지연 생성"), ReshownWidget);
	if (ReshownWidget != nullptr)
	{
		TestEqual(TEXT("재표시 위젯 클래스가 최신 GeneratedClass와 일치"), ReshownWidget->GetClass(), TestWBP->GeneratedClass.Get());
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FFancyUMGStyleSheetAndThreeTierOverridesTest,
	"FancyDetails.UMG.StyleSheetAndThreeTierOverrides",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFancyUMGStyleSheetAndThreeTierOverridesTest::RunTest(const FString& Parameters)
{
	UFancyTestUMGTargetAsset* Target = NewObject<UFancyTestUMGTargetAsset>(GetTransientPackage(), NAME_None, RF_Transient | RF_Transactional);
	FFancyTestUMGEntry Entry0;
	Entry0.DisplayName = TEXT("Alpha");
	FFancyTestUMGEntry Entry1;
	Entry1.DisplayName = TEXT("Beta");
	Target->Entries.Add(Entry0);
	Target->Entries.Add(Entry1);

	// 1) UCLASS(meta=(FancyPreviewWidget=...)) 자동 분석 확인
	const FFancyLayoutModel AutoModel = FFancyPropertyAnalyzer::AnalyzeObject(Target);
	TestEqual(
		TEXT("UCLASS FancyPreviewWidget 메타 분석"),
		AutoModel.PreviewWidgetClassPath,
		UFancyTestPreviewWidget::StaticClass()->GetPathName());

	// 2) StyleSheet(.fancystyle.json) 왕복 직렬화 (previewWidgetClass / extraTabs / fullOverrideWidgetClass)
	FFancyLayoutModel CustomModel = AutoModel;
	CustomModel.FullOverrideWidgetClassPath = UFancyTestPreviewWidget::StaticClass()->GetPathName();
	FFancyExtraTabSpec ExtraTab;
	ExtraTab.TabName = FName(TEXT("BalanceSim"));
	ExtraTab.DisplayName = FText::FromString(TEXT("Balance Sim"));
	ExtraTab.WidgetClassPath = UFancyTestPreviewWidget::StaticClass()->GetPathName();
	CustomModel.ExtraTabs.Add(ExtraTab);

	const FString ExportedJson = FFancyStyleSheetSerializer::ExportToJsonString(CustomModel);
	FFancyLayoutModel ReimportedModel;
	TArray<FString> Warnings;
	const bool bImported = FFancyStyleSheetSerializer::ImportFromJsonString(
		ExportedJson,
		UFancyTestUMGTargetAsset::StaticClass(),
		AutoModel,
		ReimportedModel,
		Warnings);

	TestTrue(TEXT("UMG 오버라이드 포함 StyleSheet JSON 왕복 성공"), bImported);
	TestEqual(TEXT("FullOverrideWidgetClassPath 왕복 일치"), ReimportedModel.FullOverrideWidgetClassPath, CustomModel.FullOverrideWidgetClassPath);
	TestEqual(TEXT("ExtraTabs 개수 왕복 일치"), ReimportedModel.ExtraTabs.Num(), 1);
	if (ReimportedModel.ExtraTabs.Num() == 1)
	{
		TestEqual(TEXT("ExtraTab TabName 일치"), ReimportedModel.ExtraTabs[0].TabName, FName(TEXT("BalanceSim")));
		TestEqual(TEXT("ExtraTab WidgetClassPath 일치"), ReimportedModel.ExtraTabs[0].WidgetClassPath, CustomModel.ExtraTabs[0].WidgetClassPath);
	}

	// 빈 문자열 오버레이로 UCLASS 메타 PreviewWidget 해제 왕복 검증
	FFancyLayoutModel ClearedModel = AutoModel;
	ClearedModel.PreviewWidgetClassPath.Reset();
	const FString ClearedJson = FFancyStyleSheetSerializer::ExportToJsonString(ClearedModel);
	FFancyLayoutModel ReimportedCleared;
	Warnings.Reset();
	TestTrue(TEXT("빈 문자열 PreviewWidget 해제 JSON 임포트"), FFancyStyleSheetSerializer::ImportFromJsonString(
		ClearedJson,
		UFancyTestUMGTargetAsset::StaticClass(),
		AutoModel,
		ReimportedCleared,
		Warnings));
	TestTrue(TEXT("빈 문자열 오버레이로 PreviewWidget 해제 반영"), ReimportedCleared.PreviewWidgetClassPath.IsEmpty());

	// 3) Master-Detail 선택 연동(SubContext) 및 데이터 편집 알림
	TSharedRef<FFancyDetailsContext> Context = MakeShared<FFancyDetailsContext>();
	Context->SetTargetObject(Target);

	TSharedRef<SFancyUMGHostPanel> HostPanel = SNew(SFancyUMGHostPanel)
		.Context(Context)
		.HostMode(EFancyUMGHostMode::PreviewSlot);
	HostPanel->SetPanelShown(true);

	UFancyTestPreviewWidget* PreviewWidget = Cast<UFancyTestPreviewWidget>(HostPanel->GetHostedWidget());
	if (TestNotNull(TEXT("PreviewSlot 위젯 유효"), PreviewWidget) == false)
	{
		return false;
	}

	Context->NotifyContainerSelection(FName(TEXT("Entries")), 1);
	TestEqual(TEXT("Master-Detail 선택 시 SubContext == Entries[1]"), PreviewWidget->LastReceivedSubContext, FName(TEXT("Entries[1]")));
	TestEqual(TEXT("UFancyDetailsWidgetBase SelectedContainerPath == Entries"), PreviewWidget->GetSelectedContainerPath(), FName(TEXT("Entries")));
	TestEqual(TEXT("UFancyDetailsWidgetBase SelectedElementIndex == 1"), PreviewWidget->GetSelectedElementIndex(), 1);

	const int32 CallsBeforeEdit = PreviewWidget->PreviewDataCallCount;
	Context->NotifyTargetEdited();
	TestTrue(TEXT("NotifyTargetEdited 시 Preview 위젯 갱신 호출"), PreviewWidget->PreviewDataCallCount > CallsBeforeEdit);

	// 4) 클래스 상속 계층 UI 오버라이드 병합(부모 PreviewWidget + 자식 ExtraTab) 및 독립 해제 검증
	FFancyDetailsUMGModule& UMGModule = FFancyDetailsUMGModule::Get();
	UMGModule.RegisterPreviewWidgetOverride(UFancyTestUMGTargetAsset::StaticClass(), UFancyTestPreviewWidget::StaticClass());
	UMGModule.RegisterExtraTabOverride(
		UFancyTestUMGChildTargetAsset::StaticClass(),
		FName(TEXT("ChildOnlyTab")),
		FText::FromString(TEXT("Child Tab")),
		UFancyTestPreviewWidget::StaticClass());

	FFancyClassUIOverrideSpec MergedChildSpec;
	TestTrue(
		TEXT("자식 클래스 조회 시 부모 Preview + 자식 ExtraTab 병합"),
		FFancyPanelRegistry::Get().FindClassUIOverride(UFancyTestUMGChildTargetAsset::StaticClass(), MergedChildSpec));
	TestEqual(TEXT("부모 PreviewWidget 상속 확인"), MergedChildSpec.PreviewWidgetClassPath, UFancyTestPreviewWidget::StaticClass()->GetPathName());
	TestEqual(TEXT("자식 ExtraTab 보유 확인"), MergedChildSpec.ExtraTabs.Num(), 1);

	UMGModule.UnregisterClassUIOverride(UFancyTestUMGTargetAsset::StaticClass());
	FFancyClassUIOverrideSpec ChildAfterParentUnreg;
	TestTrue(
		TEXT("부모 해제 후에도 자식 자체 ExtraTab 유지"),
		FFancyPanelRegistry::Get().FindClassUIOverride(UFancyTestUMGChildTargetAsset::StaticClass(), ChildAfterParentUnreg));
	TestTrue(TEXT("부모 해제 시 자식에 부모 PreviewWidget이 복사 오염되지 않음"), ChildAfterParentUnreg.PreviewWidgetClassPath.IsEmpty());
	TestEqual(TEXT("자식 ExtraTab 1개 유지"), ChildAfterParentUnreg.ExtraTabs.Num(), 1);

	UMGModule.UnregisterClassUIOverride(UFancyTestUMGChildTargetAsset::StaticClass());

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FFancyUMGBuildingBlockWidgetsTest,
	"FancyDetails.UMG.BuildingBlockWidgets",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFancyUMGBuildingBlockWidgetsTest::RunTest(const FString& Parameters)
{
	UFancyTestUMGTargetAsset* Target = NewObject<UFancyTestUMGTargetAsset>(GetTransientPackage(), NAME_None, RF_Transient | RF_Transactional);
	Target->IconTexture = UTexture2D::CreateTransient(16, 16, PF_B8G8R8A8);
	FFancyTestUMGEntry Entry;
	Entry.DisplayName = TEXT("Row0");
	Target->Entries.Add(Entry);

	// 1) UFancyCategoryDetailsView: ExcludedCategories 필터링(HiddenCat 숨김, VisibleCat 표시)
	UFancyCategoryDetailsView* CatDetails = NewObject<UFancyCategoryDetailsView>(GetTransientPackage(), NAME_None, RF_Transient);
	CatDetails->SetExcludedCategories({ FName(TEXT("HiddenCat")) });
	CatDetails->SetObject(Target);
	TSharedRef<SWidget> CatSlate = CatDetails->TakeWidget();
	TestTrue(TEXT("UFancyCategoryDetailsView TakeWidget 유효"), CatSlate != SNullWidget::NullWidget);

	const FancyDetailsUMGTestsPrivate::FFancyTestCategoryDetailsProbe* Probe =
		static_cast<const FancyDetailsUMGTestsPrivate::FFancyTestCategoryDetailsProbe*>(CatDetails);
	const FProperty* VisibleProp = UFancyTestUMGTargetAsset::StaticClass()->FindPropertyByName(TEXT("Title"));
	const FProperty* HiddenProp = UFancyTestUMGTargetAsset::StaticClass()->FindPropertyByName(TEXT("SecretValue"));
	TestFalse(TEXT("VisibleCat 프로퍼티 제외되지 않음"), CatDetails->IsPropertyExcluded(VisibleProp));
	TestTrue(TEXT("ExcludedCategories(HiddenCat) 프로퍼티 제외됨"), CatDetails->IsPropertyExcluded(HiddenProp));
	TestTrue(TEXT("VisibleCat 행 표시 유지"), Probe->ProbeRowVisible(FName(TEXT("Title")), FName(TEXT("VisibleCat"))));
	TestFalse(TEXT("ExcludedCategories(HiddenCat) 행 숨김"), Probe->ProbeRowVisible(FName(TEXT("SecretValue")), FName(TEXT("HiddenCat"))));
	CatDetails->ReleaseSlateResources(true);

	// 2) UFancyMasterDetailView: 레지스트리 경유 MasterDetail 임베딩 및 정리
	UFancyMasterDetailView* MasterView = NewObject<UFancyMasterDetailView>(GetTransientPackage(), NAME_None, RF_Transient);
	MasterView->SetContainerPropertyPath(FName(TEXT("Entries")));
	MasterView->SetTargetObject(Target);
	TSharedRef<SWidget> MasterSlate = MasterView->TakeWidget();
	TestTrue(TEXT("UFancyMasterDetailView TakeWidget 유효"), MasterSlate != SNullWidget::NullWidget);
	MasterView->ReleaseSlateResources(true);

	// 3) UFancyPreviewViewport: Auto / 2D / 3D 모드 전환 및 정리
	UFancyPreviewViewport* PreviewViewport = NewObject<UFancyPreviewViewport>(GetTransientPackage(), NAME_None, RF_Transient);
	PreviewViewport->SetTargetObject(Target);
	TSharedRef<SWidget> ViewportSlate = PreviewViewport->TakeWidget();
	TestTrue(TEXT("UFancyPreviewViewport TakeWidget 유효"), ViewportSlate != SNullWidget::NullWidget);
	PreviewViewport->SetPreviewMode(EFancyPreviewViewportMode::Preview2D);
	PreviewViewport->SetPreviewMode(EFancyPreviewViewportMode::Preview3D);
	PreviewViewport->ReleaseSlateResources(true);

	// 4) UFancyAssetListView: 레지스트리 경유 AssetBrowser 임베딩 및 정리
	UFancyAssetListView* AssetListView = NewObject<UFancyAssetListView>(GetTransientPackage(), NAME_None, RF_Transient);
	AssetListView->SetTargetObject(Target);
	TSharedRef<SWidget> BrowserSlate = AssetListView->TakeWidget();
	TestTrue(TEXT("UFancyAssetListView TakeWidget 유효"), BrowserSlate != SNullWidget::NullWidget);
	AssetListView->ReleaseSlateResources(true);

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

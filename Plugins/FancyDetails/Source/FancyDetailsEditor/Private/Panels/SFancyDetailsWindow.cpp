#include "Panels/SFancyDetailsWindow.h"

#include "Core/FancyPanelRegistry.h"
#include "Core/FancyTheme.h"
#include "DetailsViewStyleKey.h"
#include "Editor.h"
#include "FancyDetailsCoreModule.h"
#include "FancyDetailsEditorModule.h"
#include "FancyDetailsToolMenuContext.h"
#include "HotReload/FancyStyleHotReloadWatcher.h"
#include "IDetailsView.h"
#include "Modules/ModuleManager.h"
#include "Panels/SFancyAssetBrowserPanel.h"
#include "Panels/SFancyCategoryDetailsPanel.h"
#include "Panels/SFancyMasterDetailPanel.h"
#include "Panels/SFancyPreview2DPanel.h"
#include "PropertyEditorModule.h"
#include "Serialization/FancyStyleSheetSerializer.h"
#include "Styling/AppStyle.h"
#include "ToolMenus.h"
#include "UObject/Package.h"
#include "UObject/UObjectGlobals.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "SFancyDetailsWindow"

namespace SFancyDetailsWindowPrivate
{
	constexpr float ValidationDebounceSeconds = 0.4f;
	const FName MasterDetailWidgetTypeName(TEXT("SFancyMasterDetailPanel"));
	const FName Preview2DWidgetTypeName(TEXT("SFancyPreview2DPanel"));
}

SFancyDetailsWindow::~SFancyDetailsWindow()
{
	CancelValidationDebounce();

	if (GEditor != nullptr)
	{
		GEditor->UnregisterForUndo(this);
	}

	if (ExternalPropertyChangedHandle.IsValid())
	{
		FCoreUObjectDelegates::OnObjectPropertyChanged.Remove(ExternalPropertyChangedHandle);
		ExternalPropertyChangedHandle.Reset();
	}

	if (StyleFilesChangedHandle.IsValid() && FFancyDetailsEditorModule::IsAvailable())
	{
		if (TSharedPtr<FFancyStyleHotReloadWatcher> Watcher = FFancyDetailsEditorModule::Get().GetHotReloadWatcher())
		{
			Watcher->OnStyleFilesChangedEvent.Remove(StyleFilesChangedHandle);
		}
		StyleFilesChangedHandle.Reset();
	}

	if (Preview2DControl.IsValid() && Preview2DItemsUpdatedHandle.IsValid())
	{
		Preview2DControl->OnPreviewItemsUpdated().Remove(Preview2DItemsUpdatedHandle);
		Preview2DItemsUpdatedHandle.Reset();
	}

	if (Preview3DControl.IsValid() && Preview3DItemsUpdatedHandle.IsValid())
	{
		Preview3DControl->OnPreviewItemsUpdated().Remove(Preview3DItemsUpdatedHandle);
		Preview3DItemsUpdatedHandle.Reset();
	}

	if (PreviewUMGControl.IsValid() && PreviewUMGItemsUpdatedHandle.IsValid())
	{
		PreviewUMGControl->OnPreviewItemsUpdated().Remove(PreviewUMGItemsUpdatedHandle);
		PreviewUMGItemsUpdatedHandle.Reset();
	}

	if (Context.IsValid())
	{
		if (TargetChangingHandle.IsValid())
		{
			Context->OnTargetChangingEvent.Remove(TargetChangingHandle);
			TargetChangingHandle.Reset();
		}
		if (TargetChangedHandle.IsValid())
		{
			Context->OnTargetChangedEvent.Remove(TargetChangedHandle);
			TargetChangedHandle.Reset();
		}
		if (SelectionChangingHandle.IsValid())
		{
			Context->OnSelectionChangingEvent.Remove(SelectionChangingHandle);
			SelectionChangingHandle.Reset();
		}
		if (SelectionChangedCompletedHandle.IsValid())
		{
			Context->OnSelectionChangedCompletedEvent.Remove(SelectionChangedCompletedHandle);
			SelectionChangedCompletedHandle.Reset();
		}
		if (LayoutChangedHandle.IsValid())
		{
			Context->OnLayoutChangedEvent.Remove(LayoutChangedHandle);
			LayoutChangedHandle.Reset();
		}
		if (ValidationUpdatedHandle.IsValid())
		{
			Context->OnValidationUpdatedEvent.Remove(ValidationUpdatedHandle);
			ValidationUpdatedHandle.Reset();
		}
		if (ThemeChangedHandle.IsValid())
		{
			Context->OnThemeChangedEvent.Remove(ThemeChangedHandle);
			ThemeChangedHandle.Reset();
		}
		if (DataEditedHandle.IsValid())
		{
			Context->OnDataEditedEvent.Remove(DataEditedHandle);
			DataEditedHandle.Reset();
		}
	}
}

void SFancyDetailsWindow::Construct(const FArguments& InArgs)
{
	Context = MakeShared<FFancyDetailsContext>();
	Context->SetTargetObject(InArgs._TargetObject);

	bBrowserExpanded = Context->GetLayoutModel().bShowAssetBrowser && Context->IsTargetAsset();
	bPreviewExpanded = Context->GetLayoutModel().bShowPreviewPanel;

	TargetChangingHandle = Context->OnTargetChangingEvent.AddSP(this, &SFancyDetailsWindow::HandleTargetChanging);
	TargetChangedHandle = Context->OnTargetChangedEvent.AddSP(this, &SFancyDetailsWindow::HandleTargetChanged);
	SelectionChangingHandle = Context->OnSelectionChangingEvent.AddSP(this, &SFancyDetailsWindow::HandleSelectionChanging);
	SelectionChangedCompletedHandle = Context->OnSelectionChangedCompletedEvent.AddSP(this, &SFancyDetailsWindow::HandleSelectionChangedCompleted);
	LayoutChangedHandle = Context->OnLayoutChangedEvent.AddSP(this, &SFancyDetailsWindow::HandleLayoutChanged);
	ValidationUpdatedHandle = Context->OnValidationUpdatedEvent.AddSP(this, &SFancyDetailsWindow::HandleValidationUpdated);
	ThemeChangedHandle = Context->OnThemeChangedEvent.AddSP(this, &SFancyDetailsWindow::HandleThemeChanged);
	DataEditedHandle = Context->OnDataEditedEvent.AddSP(this, &SFancyDetailsWindow::HandleDataEdited);

	if (FFancyDetailsEditorModule::IsAvailable())
	{
		if (TSharedPtr<FFancyStyleHotReloadWatcher> Watcher = FFancyDetailsEditorModule::Get().GetHotReloadWatcher())
		{
			StyleFilesChangedHandle = Watcher->OnStyleFilesChangedEvent.AddSP(this, &SFancyDetailsWindow::HandleStyleFilesChanged);
		}
	}

	if (GEditor != nullptr)
	{
		GEditor->RegisterForUndo(this);
	}

	ExternalPropertyChangedHandle = FCoreUObjectDelegates::OnObjectPropertyChanged.AddSP(
		this,
		&SFancyDetailsWindow::HandleExternalObjectPropertyChanged);

	SAssignNew(AssetBrowserPanel, SFancyAssetBrowserPanel)
		.Context(Context);

	FFancyPanelBuildArgs Preview2DBuildArgs;
	Preview2DBuildArgs.Context = Context;
	Preview2DBuildArgs.PanelType = FName(TEXT("Preview2D"));
	Preview2DBuildArgs.OutPreviewControl = &Preview2DControl;
	Preview2DWidget = FFancyPanelRegistry::Get().CreatePanel(Preview2DBuildArgs);
	if (Preview2DWidget.IsValid() == false)
	{
		TSharedRef<SFancyPreview2DPanel> Fallback2DPanel = SNew(SFancyPreview2DPanel)
			.Context(Context);
		Preview2DWidget = Fallback2DPanel;
		Preview2DControl = Fallback2DPanel;
	}
	if (Preview2DControl.IsValid() == false)
	{
		Preview2DControl = GetPreview2DPanel();
	}
	if (Preview2DControl.IsValid())
	{
		Preview2DItemsUpdatedHandle = Preview2DControl->OnPreviewItemsUpdated().AddSP(this, &SFancyDetailsWindow::HandlePreviewItemsUpdated);
	}

	// FancyDetailsPreview3D 모듈이 로드돼 등록된 경우에만 3D 프리뷰 패널을 생성한다(단방향 모듈 경계 유지).
	if (FFancyPanelRegistry::Get().HasPanelFactory(FName(TEXT("Preview3D"))))
	{
		FFancyPanelBuildArgs Preview3DBuildArgs;
		Preview3DBuildArgs.Context = Context;
		Preview3DBuildArgs.PanelType = FName(TEXT("Preview3D"));
		Preview3DBuildArgs.OutPreviewControl = &Preview3DControl;
		Preview3DWidget = FFancyPanelRegistry::Get().CreatePanel(Preview3DBuildArgs);
		if (Preview3DControl.IsValid())
		{
			Preview3DItemsUpdatedHandle = Preview3DControl->OnPreviewItemsUpdated().AddSP(this, &SFancyDetailsWindow::HandlePreviewItemsUpdated);
		}
	}

	// FancyDetailsUMG 모듈이 로드돼 등록된 경우에만 UMG Preview Slot 패널을 생성한다(단방향 모듈 경계 유지).
	if (FFancyPanelRegistry::Get().HasPanelFactory(FName(TEXT("UMGSlot"))))
	{
		FFancyPanelBuildArgs PreviewUMGBuildArgs;
		PreviewUMGBuildArgs.Context = Context;
		PreviewUMGBuildArgs.PanelType = FName(TEXT("UMGSlot"));
		PreviewUMGBuildArgs.OutPreviewControl = &PreviewUMGControl;
		PreviewUMGWidget = FFancyPanelRegistry::Get().CreatePanel(PreviewUMGBuildArgs);
		if (PreviewUMGControl.IsValid())
		{
			PreviewUMGItemsUpdatedHandle = PreviewUMGControl->OnPreviewItemsUpdated().AddSP(this, &SFancyDetailsWindow::HandlePreviewItemsUpdated);
		}
	}

	ChildSlot
	[
		SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
		.BorderBackgroundColor(this, &SFancyDetailsWindow::GetShellBackgroundColor)
		.Padding(0.0f)
		[
			SNew(SVerticalBox)

			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(6.0f, 4.0f)
			[
				SAssignNew(ToolbarHost, SBox)
			]

			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(6.0f, 0.0f, 6.0f, 4.0f)
			[
				SAssignNew(ValidationBannerHost, SBox)
				.Visibility(this, &SFancyDetailsWindow::GetValidationBannerVisibility)
			]

			+ SVerticalBox::Slot()
			.FillHeight(1.0f)
			[
				SNew(SHorizontalBox)

				+ SHorizontalBox::Slot()
				.AutoWidth()
				[
					SNew(SBox)
					.WidthOverride(220.0f)
					.Visibility(this, &SFancyDetailsWindow::GetBrowserDrawerVisibility)
					[
						AssetBrowserPanel.ToSharedRef()
					]
				]

				+ SHorizontalBox::Slot()
				.FillWidth(1.0f)
				[
					SAssignNew(WorkspaceSwitcher, SWidgetSwitcher)

					+ SWidgetSwitcher::Slot()
					[
						SNew(SHorizontalBox)

						+ SHorizontalBox::Slot()
						.FillWidth(1.0f)
						[
							SNew(SVerticalBox)

							+ SVerticalBox::Slot()
							.AutoHeight()
							.Padding(6.0f, 2.0f)
							[
								SAssignNew(TabBarBox, SHorizontalBox)
							]

							+ SVerticalBox::Slot()
							.FillHeight(1.0f)
							[
								SAssignNew(ContentSwitcher, SWidgetSwitcher)
							]
						]

						+ SHorizontalBox::Slot()
						.AutoWidth()
						[
							SNew(SBox)
							.WidthOverride(340.0f)
							.Visibility(this, &SFancyDetailsWindow::GetPreviewDrawerVisibility)
							[
								SNew(SVerticalBox)

								+ SVerticalBox::Slot()
								.AutoHeight()
								[
									SAssignNew(PreviewModeSwitcherHost, SBox)
									.Visibility(this, &SFancyDetailsWindow::GetPreviewModeSwitcherVisibility)
								]

								+ SVerticalBox::Slot()
								.FillHeight(1.0f)
								[
									SAssignNew(PreviewContentSwitcher, SWidgetSwitcher)

									+ SWidgetSwitcher::Slot()
									[
										Preview2DWidget.IsValid() ? Preview2DWidget.ToSharedRef() : SNullWidget::NullWidget
									]

									+ SWidgetSwitcher::Slot()
									[
										Preview3DWidget.IsValid() ? Preview3DWidget.ToSharedRef() : SNullWidget::NullWidget
									]

									+ SWidgetSwitcher::Slot()
									[
										PreviewUMGWidget.IsValid() ? PreviewUMGWidget.ToSharedRef() : SNullWidget::NullWidget
									]
								]
							]
						]
					]

					+ SWidgetSwitcher::Slot()
					[
						SAssignNew(FullCustomHost, SBox)
					]
				]
			]
		]
	];

	// 초기 워크스페이스 구성 중 Master-Detail 0번 자동 선택이 2D/3D 목록을 반쪽 갱신한 채
	// Soft 에셋을 선행 로드하지 않도록 배치 브래킷 안에서 구성한 뒤 최종 모드를 1회 확정한다.
	BeginPreviewSyncBatch(/*bDoResetUserModeOverride*/ true);
	RebuildValidationBanner();
	RebuildWorkspace();
	RebuildToolbar();
	bLastHasPreviewItems = HasAnyPreviewItems();
	EndPreviewSyncBatch();
}

void SFancyDetailsWindow::PostUndo(bool bSuccess)
{
	ScheduleDebouncedValidation();
	RefreshAllPreviewAndCustomControls();
}

void SFancyDetailsWindow::PostRedo(bool bSuccess)
{
	ScheduleDebouncedValidation();
	RefreshAllPreviewAndCustomControls();
}

void SFancyDetailsWindow::SetActiveTabIndex(int32 NewTabIndex)
{
	if (ContentSwitcher.IsValid() == false)
	{
		return;
	}

	const int32 TotalTabs = 1 + CategoryPanels.Num() + MasterDetailPanels.Num() + ExtraTabPanels.Num();
	if (TotalTabs <= 0)
	{
		return;
	}

	ActiveTabIndex = FMath::Clamp(NewTabIndex, 0, TotalTabs - 1);
	ContentSwitcher->SetActiveWidgetIndex(ActiveTabIndex);

	// 활성 탭인 Master-Detail 패널 1개만 활성화하고 나머지는 비활성화해
	// 안 보이는 탭이 Add/Undo/외부 편집 시 Context의 선택 상태를 덮어쓰지 못하게 한다.
	const int32 FirstContainerTabIdx = 1 + CategoryPanels.Num();
	const int32 ActiveContainerIndex = ActiveTabIndex - FirstContainerTabIdx;
	bool bActivatedMasterDetail = false;

	for (int32 Idx = 0; Idx < MasterDetailPanels.Num(); ++Idx)
	{
		if (TSharedPtr<SFancyMasterDetailPanel> MasterPanel = GetMasterDetailPanel(Idx))
		{
			const bool bIsThisActive = (Idx == ActiveContainerIndex);
			MasterPanel->SetTabActive(bIsThisActive);
			if (bIsThisActive)
			{
				bActivatedMasterDetail = true;
			}
		}
	}

	if (bActivatedMasterDetail == false && Context.IsValid())
	{
		Context->NotifyContainerSelection(NAME_None, INDEX_NONE);
	}
}

TSharedPtr<SFancyMasterDetailPanel> SFancyDetailsWindow::GetMasterDetailPanel(int32 ContainerIndex) const
{
	if (MasterDetailPanels.IsValidIndex(ContainerIndex) == false)
	{
		return nullptr;
	}

	const TSharedPtr<SWidget>& Widget = MasterDetailPanels[ContainerIndex];
	if (Widget.IsValid() && Widget->GetType() == SFancyDetailsWindowPrivate::MasterDetailWidgetTypeName)
	{
		return StaticCastSharedPtr<SFancyMasterDetailPanel>(Widget);
	}
	return nullptr;
}

TSharedPtr<SFancyPreview2DPanel> SFancyDetailsWindow::GetPreview2DPanel() const
{
	if (Preview2DWidget.IsValid() && Preview2DWidget->GetType() == SFancyDetailsWindowPrivate::Preview2DWidgetTypeName)
	{
		return StaticCastSharedPtr<SFancyPreview2DPanel>(Preview2DWidget);
	}
	return nullptr;
}

TSharedPtr<IFancyPreviewPanelControl> SFancyDetailsWindow::GetExtraTabControl(int32 ExtraTabIndex) const
{
	if (ExtraTabControls.IsValidIndex(ExtraTabIndex))
	{
		return ExtraTabControls[ExtraTabIndex];
	}
	return nullptr;
}

void SFancyDetailsWindow::SetFullOverrideActive(bool bDoActivate)
{
	bHasUserFullOverrideChoice = true;
	bUserFullOverrideChoice = bDoActivate;
	bFullOverrideActive = bDoActivate && FullCustomWidget.IsValid();
	if (WorkspaceSwitcher.IsValid())
	{
		WorkspaceSwitcher->SetActiveWidgetIndex(IsFullOverrideActive() ? 1 : 0);
	}
	if (FullCustomControl.IsValid())
	{
		FullCustomControl->SetPanelShown(IsFullOverrideActive());
	}
	SyncPreviewPanelVisibility();
}

bool SFancyDetailsWindow::IsBrowserVisible() const
{
	return bBrowserExpanded && Context.IsValid() && Context->IsTargetAsset();
}

void SFancyDetailsWindow::SetBrowserExpanded(bool bDoExpand)
{
	bBrowserExpanded = bDoExpand;
}

bool SFancyDetailsWindow::HasAnyPreviewItems() const
{
	const bool bHas2D = Preview2DControl.IsValid() && Preview2DControl->HasPreviewItems();
	const bool bHas3D = Preview3DControl.IsValid() && Preview3DControl->HasPreviewItems();
	const bool bHasUMG = PreviewUMGControl.IsValid() && PreviewUMGControl->HasPreviewItems();
	if (bHas2D || bHas3D || bHasUMG)
	{
		return true;
	}
	if (Preview2DControl.IsValid() == false && Preview3DControl.IsValid() == false && PreviewUMGControl.IsValid() == false && Context.IsValid())
	{
		return Context->GetLayoutModel().HasAnyPreviewSource();
	}
	return false;
}

bool SFancyDetailsWindow::IsPreviewPanelVisible() const
{
	if (IsFullOverrideActive() || bPreviewExpanded == false)
	{
		return false;
	}
	return HasAnyPreviewItems();
}

void SFancyDetailsWindow::SetPreviewExpanded(bool bDoExpand)
{
	bHasUserPreviewOverride = true;
	bUserPreviewExpanded = bDoExpand;
	bPreviewExpanded = bDoExpand;
	if (Context.IsValid())
	{
		Context->SetShowPreviewPanel(bDoExpand);
	}
	SyncPreviewPanelVisibility();
}

void SFancyDetailsWindow::SetActivePreviewModeIndex(int32 NewModeIndex)
{
	ActivePreviewModeIndex = FMath::Clamp(NewModeIndex, 0, 2);
	bHasUserPreviewModeOverride = true;
	SyncPreviewPanelVisibility();
}

void SFancyDetailsWindow::ScheduleDebouncedValidation()
{
	CancelValidationDebounce();

	TWeakPtr<SFancyDetailsWindow> SelfWeak = StaticCastSharedRef<SFancyDetailsWindow>(AsShared());
	ValidationTickerHandle = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateLambda([SelfWeak](float DeltaTime) -> bool
		{
			if (TSharedPtr<SFancyDetailsWindow> Self = SelfWeak.Pin())
			{
				Self->ValidationTickerHandle.Reset();
				if (Self->Context.IsValid())
				{
					Self->Context->RunValidationNow();
				}
			}
			return false;
		}),
		SFancyDetailsWindowPrivate::ValidationDebounceSeconds);
}

void SFancyDetailsWindow::RebuildWorkspace()
{
	if (TabBarBox.IsValid() == false || ContentSwitcher.IsValid() == false || Context.IsValid() == false)
	{
		return;
	}

	UObject* Target = Context->GetTargetObject();
	const bool bSameTarget = (IsValid(Target) && Target == LastBuiltTargetObject.Get());
	const FName PreviousTabKey = (bSameTarget && BuiltTabKeys.IsValidIndex(ActiveTabIndex)) ? BuiltTabKeys[ActiveTabIndex] : NAME_None;
	const FName PreviousContainerPath = bSameTarget ? Context->GetSelectedContainerPath() : NAME_None;
	const int32 PreviousElementIndex = bSameTarget ? Context->GetSelectedElementIndex() : INDEX_NONE;

	TabBarBox->ClearChildren();
	while (ContentSwitcher->GetNumWidgets() > 0)
	{
		if (TSharedPtr<SWidget> Widget = ContentSwitcher->GetWidget(0))
		{
			ContentSwitcher->RemoveSlot(Widget.ToSharedRef());
		}
		else
		{
			break;
		}
	}

	CategoryPanels.Reset();
	MasterDetailPanels.Reset();
	ExtraTabPanels.Reset();
	ExtraTabControls.Reset();
	BuiltTabKeys.Reset();
	AllDetailsView.Reset();
	FullCustomControl.Reset();
	FullCustomWidget.Reset();
	if (FullCustomHost.IsValid())
	{
		FullCustomHost->SetContent(SNullWidget::NullWidget);
	}

	const FFancyLayoutModel& Model = Context->GetLayoutModel();

	FPropertyEditorModule& PropertyEditorModule = FModuleManager::LoadModuleChecked<FPropertyEditorModule>(TEXT("PropertyEditor"));
	FDetailsViewArgs AllViewArgs;
	AllViewArgs.bUpdatesFromSelection = false;
	AllViewArgs.bLockable = false;
	AllViewArgs.bAllowSearch = true;
	AllViewArgs.bHideSelectionTip = true;
	AllViewArgs.NameAreaSettings = FDetailsViewArgs::HideNameArea;
	AllViewArgs.StyleKey = MakeShared<FDetailsViewStyleKey>(
		Model.bUseCardStyle ? FDetailsViewStyleKeys::Card() : FDetailsViewStyleKeys::Classic());

	AllDetailsView = PropertyEditorModule.CreateDetailView(AllViewArgs);
	AllDetailsView->OnFinishedChangingProperties().AddSP(this, &SFancyDetailsWindow::HandleAllDetailsFinishedChangingProperties);
	if (IsValid(Target))
	{
		AllDetailsView->SetObject(Target, /*bForceRefresh*/ true);
	}

	int32 NextTabIdx = 0;
	TabBarBox->AddSlot()
		.AutoWidth()
		.Padding(0.0f, 0.0f, 4.0f, 0.0f)
		[
			SNew(SButton)
			.ButtonColorAndOpacity(this, &SFancyDetailsWindow::GetTabButtonColor, NextTabIdx)
			.OnClicked(this, &SFancyDetailsWindow::HandleTabButtonClicked, NextTabIdx)
			[
				SNew(STextBlock)
				.Text(LOCTEXT("AllTabLabel", "All"))
			]
		];
	ContentSwitcher->AddSlot()
		[
			AllDetailsView.ToSharedRef()
		];
	BuiltTabKeys.Add(FName(TEXT("All")));
	++NextTabIdx;

	for (int32 CatIdx = 0; CatIdx < Model.CategoryTabs.Num(); ++CatIdx)
	{
		const FFancyCategoryTabSpec& TabSpec = Model.CategoryTabs[CatIdx];
		const int32 TabIdx = NextTabIdx++;

		TabBarBox->AddSlot()
			.AutoWidth()
			.Padding(0.0f, 0.0f, 4.0f, 0.0f)
			[
				SNew(SButton)
				.ButtonColorAndOpacity(this, &SFancyDetailsWindow::GetTabButtonColor, TabIdx)
				.OnClicked(this, &SFancyDetailsWindow::HandleTabButtonClicked, TabIdx)
				[
					SNew(STextBlock)
					.Text(TabSpec.DisplayName)
				]
			];

		FFancyPanelBuildArgs BuildArgs;
		BuildArgs.Context = Context;
		BuildArgs.PanelType = FName(TEXT("CategoryDetails"));
		BuildArgs.ItemIndex = CatIdx;

		// 외부 팩토리가 임의의 SWidget을 반환해도 안전하도록 구체 타입 다운캐스트를 수행하지 않는다.
		TSharedPtr<SWidget> BuiltWidget = FFancyPanelRegistry::Get().CreatePanel(BuildArgs);
		if (BuiltWidget.IsValid() == false)
		{
			BuiltWidget = SNew(SFancyCategoryDetailsPanel)
				.TargetObject(Target)
				.TabSpec(TabSpec)
				.Context(Context);
		}

		CategoryPanels.Add(BuiltWidget);
		ContentSwitcher->AddSlot()
			[
				BuiltWidget.ToSharedRef()
			];
		BuiltTabKeys.Add(FName(*(TEXT("Category:") + TabSpec.TabName.ToString())));
	}

	const int32 FirstContainerTabIdx = NextTabIdx;
	for (int32 ContainerIdx = 0; ContainerIdx < Model.Containers.Num(); ++ContainerIdx)
	{
		const FFancyContainerSpec& Spec = Model.Containers[ContainerIdx];
		const int32 TabIdx = NextTabIdx++;

		TabBarBox->AddSlot()
			.AutoWidth()
			.Padding(0.0f, 0.0f, 4.0f, 0.0f)
			[
				SNew(SButton)
				.ButtonColorAndOpacity(this, &SFancyDetailsWindow::GetTabButtonColor, TabIdx)
				.OnClicked(this, &SFancyDetailsWindow::HandleTabButtonClicked, TabIdx)
				[
					SNew(STextBlock)
					.Text(Spec.DisplayName)
				]
			];

		FFancyPanelBuildArgs BuildArgs;
		BuildArgs.Context = Context;
		BuildArgs.PanelType = FName(TEXT("MasterDetail"));
		BuildArgs.ItemIndex = ContainerIdx;

		TSharedPtr<SWidget> BuiltWidget = FFancyPanelRegistry::Get().CreatePanel(BuildArgs);
		if (BuiltWidget.IsValid() == false)
		{
			BuiltWidget = SNew(SFancyMasterDetailPanel)
				.TargetObject(Target)
				.ContainerSpec(Spec)
				.Context(Context);
		}

		MasterDetailPanels.Add(BuiltWidget);
		ContentSwitcher->AddSlot()
			[
				BuiltWidget.ToSharedRef()
			];
		BuiltTabKeys.Add(FName(*(TEXT("Container:") + Spec.PropertyChain.ToPathString())));
	}

	// Extra Tab Override: FancyDetailsUMG가 등록한 "UMGExtraTab" 팩토리를 통해 커스텀 탭 추가.
	if (Model.ExtraTabs.Num() > 0)
	{
		if (FFancyPanelRegistry::Get().HasPanelFactory(FName(TEXT("UMGExtraTab"))))
		{
			for (int32 ExtraIdx = 0; ExtraIdx < Model.ExtraTabs.Num(); ++ExtraIdx)
			{
				const FFancyExtraTabSpec& ExtraSpec = Model.ExtraTabs[ExtraIdx];
				TSharedPtr<IFancyPreviewPanelControl> ExtraControl;
				FFancyPanelBuildArgs BuildArgs;
				BuildArgs.Context = Context;
				BuildArgs.PanelType = FName(TEXT("UMGExtraTab"));
				BuildArgs.ItemIndex = ExtraIdx;
				BuildArgs.WidgetClassPath = ExtraSpec.WidgetClassPath;
				BuildArgs.OutPreviewControl = &ExtraControl;

				TSharedPtr<SWidget> BuiltExtraWidget = FFancyPanelRegistry::Get().CreatePanel(BuildArgs);
				if (BuiltExtraWidget.IsValid() == false)
				{
					continue;
				}

				const int32 TabIdx = NextTabIdx++;
				TabBarBox->AddSlot()
					.AutoWidth()
					.Padding(0.0f, 0.0f, 4.0f, 0.0f)
					[
						SNew(SButton)
						.ButtonColorAndOpacity(this, &SFancyDetailsWindow::GetTabButtonColor, TabIdx)
						.OnClicked(this, &SFancyDetailsWindow::HandleTabButtonClicked, TabIdx)
						[
							SNew(STextBlock)
							.Text(ExtraSpec.DisplayName.IsEmpty() ? FText::FromName(ExtraSpec.TabName) : ExtraSpec.DisplayName)
						]
					];

				ExtraTabPanels.Add(BuiltExtraWidget);
				ExtraTabControls.Add(ExtraControl);
				ContentSwitcher->AddSlot()
					[
						BuiltExtraWidget.ToSharedRef()
					];
				BuiltTabKeys.Add(FName(*(TEXT("ExtraTab:") + ExtraSpec.TabName.ToString())));
			}
		}
		else
		{
			UE_LOG(LogFancyDetails, Warning,
				TEXT("[FancyDetails] ExtraTabs(%d개)가 지정됐지만 FancyDetailsUMG(UMGExtraTab) 모듈이 없어 자동 탭만 표시함"),
				Model.ExtraTabs.Num());
		}
	}

	// Full Custom Override: 툴바·검증 배너·에셋 브라우저 쉘은 유지하고 워크스페이스만 교체한다.
	if (bSameTarget == false)
	{
		bHasUserFullOverrideChoice = false;
	}

	if (Model.HasFullOverrideWidget())
	{
		if (FFancyPanelRegistry::Get().HasPanelFactory(FName(TEXT("UMGFullCustom"))))
		{
			FFancyPanelBuildArgs FullArgs;
			FullArgs.Context = Context;
			FullArgs.PanelType = FName(TEXT("UMGFullCustom"));
			FullArgs.WidgetClassPath = Model.FullOverrideWidgetClassPath;
			FullArgs.OutPreviewControl = &FullCustomControl;
			FullCustomWidget = FFancyPanelRegistry::Get().CreatePanel(FullArgs);
			if (FullCustomWidget.IsValid() && FullCustomHost.IsValid())
			{
				FullCustomHost->SetContent(FullCustomWidget.ToSharedRef());
			}
		}
		else
		{
			UE_LOG(LogFancyDetails, Warning,
				TEXT("[FancyDetails] FullOverrideWidget('%s')가 지정됐지만 FancyDetailsUMG(UMGFullCustom) 모듈이 없어 자동 레이아웃으로 폴백"),
				*Model.FullOverrideWidgetClassPath);
		}
	}

	bFullOverrideActive = FullCustomWidget.IsValid() && (bHasUserFullOverrideChoice ? bUserFullOverrideChoice : true);
	if (FullCustomControl.IsValid())
	{
		FullCustomControl->SetPanelShown(IsFullOverrideActive());
	}
	if (WorkspaceSwitcher.IsValid())
	{
		WorkspaceSwitcher->SetActiveWidgetIndex(IsFullOverrideActive() ? 1 : 0);
	}

	int32 InitialTabIndex = 0;
	if (MasterDetailPanels.Num() > 0)
	{
		InitialTabIndex = FirstContainerTabIdx;
	}
	else if (CategoryPanels.Num() > 0)
	{
		InitialTabIndex = 1;
	}

	if (bSameTarget && PreviousTabKey.IsNone() == false)
	{
		const int32 RestoredTabIdx = BuiltTabKeys.IndexOfByKey(PreviousTabKey);
		if (RestoredTabIdx != INDEX_NONE)
		{
			InitialTabIndex = RestoredTabIdx;
		}
	}

	if (bSameTarget == false)
	{
		bHasUserPreviewModeOverride = false;
	}

	LastBuiltTargetObject = Target;
	SetActiveTabIndex(InitialTabIndex);

	// 동일 대상의 Hot Reload/스타일 갱신 시 이전에 선택 중이던 Master-Detail 항목 인덱스까지 복원한다.
	if (bSameTarget && PreviousContainerPath.IsNone() == false && PreviousElementIndex != INDEX_NONE)
	{
		const int32 ActiveContainerIdx = ActiveTabIndex - FirstContainerTabIdx;
		if (Model.Containers.IsValidIndex(ActiveContainerIdx)
			&& FName(*Model.Containers[ActiveContainerIdx].PropertyChain.ToPathString()) == PreviousContainerPath)
		{
			if (TSharedPtr<SFancyMasterDetailPanel> ActiveMaster = GetMasterDetailPanel(ActiveContainerIdx))
			{
				ActiveMaster->SelectIndex(PreviousElementIndex);
			}
		}
	}
}

void SFancyDetailsWindow::RebuildToolbar()
{
	if (ToolbarHost.IsValid() == false || Context.IsValid() == false)
	{
		return;
	}

	if (FFancyDetailsEditorModule::IsAvailable())
	{
		FFancyDetailsEditorModule::Get().EnsureToolbarMenuRegistered();
	}

	UToolMenus* ToolMenus = UToolMenus::TryGet();
	if (ToolMenus == nullptr || ToolMenus->IsMenuRegistered(FFancyDetailsEditorModule::ToolbarMenuName) == false)
	{
		ToolbarHost->SetContent(SNullWidget::NullWidget);
		return;
	}

	UFancyDetailsToolMenuContext* MenuCtxObj = NewObject<UFancyDetailsToolMenuContext>(GetTransientPackage());
	MenuCtxObj->ContextWeak = Context;

	TWeakPtr<SFancyDetailsWindow> SelfWeak = StaticCastSharedRef<SFancyDetailsWindow>(AsShared());
	MenuCtxObj->OnToggleBrowser = [SelfWeak]()
	{
		if (TSharedPtr<SFancyDetailsWindow> Self = SelfWeak.Pin())
		{
			Self->HandleToggleBrowser();
		}
	};
	MenuCtxObj->IsBrowserToggleVisible = [SelfWeak]() -> bool
	{
		if (TSharedPtr<SFancyDetailsWindow> Self = SelfWeak.Pin())
		{
			return Self->Context.IsValid() && Self->Context->IsTargetAsset();
		}
		return false;
	};
	MenuCtxObj->OnTogglePreview = [SelfWeak]()
	{
		if (TSharedPtr<SFancyDetailsWindow> Self = SelfWeak.Pin())
		{
			Self->HandleTogglePreview();
		}
	};
	MenuCtxObj->IsPreviewToggleVisible = [SelfWeak]() -> bool
	{
		if (TSharedPtr<SFancyDetailsWindow> Self = SelfWeak.Pin())
		{
			return Self->IsFullOverrideActive() == false && Self->HasAnyPreviewItems();
		}
		return false;
	};
	MenuCtxObj->IsPreviewVisible = [SelfWeak]() -> bool
	{
		if (TSharedPtr<SFancyDetailsWindow> Self = SelfWeak.Pin())
		{
			return Self->IsPreviewPanelVisible();
		}
		return false;
	};
	MenuCtxObj->OnToggleFullOverride = [SelfWeak]()
	{
		if (TSharedPtr<SFancyDetailsWindow> Self = SelfWeak.Pin())
		{
			Self->HandleToggleFullOverride();
		}
	};
	MenuCtxObj->IsFullOverrideAvailable = [SelfWeak]() -> bool
	{
		if (TSharedPtr<SFancyDetailsWindow> Self = SelfWeak.Pin())
		{
			return Self->HasFullOverrideAvailable();
		}
		return false;
	};
	MenuCtxObj->IsFullOverrideActive = [SelfWeak]() -> bool
	{
		if (TSharedPtr<SFancyDetailsWindow> Self = SelfWeak.Pin())
		{
			return Self->IsFullOverrideActive();
		}
		return false;
	};
	MenuCtxObj->OnRevalidateRequested = [SelfWeak]()
	{
		if (TSharedPtr<SFancyDetailsWindow> Self = SelfWeak.Pin())
		{
			Self->HandleRevalidate();
		}
	};
	MenuCtxObj->OnSaveStyleRequested = [SelfWeak]()
	{
		if (TSharedPtr<SFancyDetailsWindow> Self = SelfWeak.Pin())
		{
			Self->HandleSaveStyle();
		}
	};

	FToolMenuContext MenuContext(MenuCtxObj);
	ToolbarHost->SetContent(ToolMenus->GenerateWidget(FFancyDetailsEditorModule::ToolbarMenuName, MenuContext));
}

void SFancyDetailsWindow::RebuildValidationBanner()
{
	if (ValidationBannerHost.IsValid() == false || Context.IsValid() == false)
	{
		return;
	}

	const FFancyValidationSummary& Summary = Context->GetValidationSummary();
	const FFancyThemeData& Theme = Context->GetTheme();

	FLinearColor BannerColor = Theme.ValidBadgeColor;
	FString StatusPrefix = TEXT("Valid");

	if (Summary.Errors.Num() > 0 || Summary.Result == EDataValidationResult::Invalid)
	{
		BannerColor = Theme.ErrorBadgeColor;
		StatusPrefix = FString::Printf(TEXT("Invalid (%d error(s), %d warning(s))"), Summary.Errors.Num(), Summary.Warnings.Num());
	}
	else if (Summary.Warnings.Num() > 0)
	{
		BannerColor = Theme.WarningBadgeColor;
		StatusPrefix = FString::Printf(TEXT("Valid with %d warning(s)"), Summary.Warnings.Num());
	}
	else if (Summary.Result == EDataValidationResult::NotValidated)
	{
		BannerColor = Theme.PanelBackgroundColor;
		StatusPrefix = TEXT("Not Validated");
	}

	TSharedRef<SVerticalBox> LinesBox = SNew(SVerticalBox);
	LinesBox->AddSlot()
		.AutoHeight()
		[
			SNew(STextBlock)
			.Text(FText::FromString(StatusPrefix))
			.ColorAndOpacity(FLinearColor::White)
		];

	for (const FText& Err : Summary.Errors)
	{
		LinesBox->AddSlot()
			.AutoHeight()
			.Padding(8.0f, 1.0f, 0.0f, 0.0f)
			[
				SNew(STextBlock)
				.Text(FText::Format(LOCTEXT("ErrLineFmt", "[Error] {0}"), Err))
				.ColorAndOpacity(FLinearColor::White)
			];
	}

	for (const FText& Warn : Summary.Warnings)
	{
		LinesBox->AddSlot()
			.AutoHeight()
			.Padding(8.0f, 1.0f, 0.0f, 0.0f)
			[
				SNew(STextBlock)
				.Text(FText::Format(LOCTEXT("WarnLineFmt", "[Warning] {0}"), Warn))
				.ColorAndOpacity(FLinearColor::White)
			];
	}

	ValidationBannerHost->SetContent(
		SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
		.BorderBackgroundColor(BannerColor)
		.Padding(FMargin(8.0f, 4.0f))
		[
			LinesBox
		]);
}

void SFancyDetailsWindow::RebuildPreviewModeSwitcher()
{
	if (PreviewModeSwitcherHost.IsValid() == false)
	{
		return;
	}

	const int32 Count2D = Preview2DControl.IsValid() ? Preview2DControl->GetPreviewItemCount() : 0;
	const int32 Count3D = Preview3DControl.IsValid() ? Preview3DControl->GetPreviewItemCount() : 0;
	const bool bHasUMG = PreviewUMGControl.IsValid() && PreviewUMGControl->HasPreviewItems();
	const FFancyThemeData Theme = Context.IsValid() ? Context->GetTheme() : FFancyThemeData::MakeDefaultDark();

	TSharedRef<SHorizontalBox> ModeButtonsBox = SNew(SHorizontalBox);

	if (bHasUMG)
	{
		ModeButtonsBox->AddSlot()
			.FillWidth(1.0f)
			.Padding(0.0f, 0.0f, 2.0f, 0.0f)
			[
				SNew(SButton)
				.HAlign(HAlign_Center)
				.ButtonColorAndOpacity(this, &SFancyDetailsWindow::GetPreviewModeButtonColor, 2)
				.OnClicked(this, &SFancyDetailsWindow::HandlePreviewModeButtonClicked, 2)
				[
					SNew(STextBlock)
					.Text(LOCTEXT("PreviewUMGModeLabel", "Custom"))
				]
			];
	}

	if (Count2D > 0)
	{
		ModeButtonsBox->AddSlot()
			.FillWidth(1.0f)
			.Padding(2.0f, 0.0f)
			[
				SNew(SButton)
				.HAlign(HAlign_Center)
				.ButtonColorAndOpacity(this, &SFancyDetailsWindow::GetPreviewModeButtonColor, 0)
				.OnClicked(this, &SFancyDetailsWindow::HandlePreviewModeButtonClicked, 0)
				[
					SNew(STextBlock)
					.Text(FText::Format(LOCTEXT("Preview2DModeFmt", "2D ({0})"), FText::AsNumber(Count2D)))
				]
			];
	}

	if (Count3D > 0)
	{
		ModeButtonsBox->AddSlot()
			.FillWidth(1.0f)
			.Padding(2.0f, 0.0f, 0.0f, 0.0f)
			[
				SNew(SButton)
				.HAlign(HAlign_Center)
				.ButtonColorAndOpacity(this, &SFancyDetailsWindow::GetPreviewModeButtonColor, 1)
				.OnClicked(this, &SFancyDetailsWindow::HandlePreviewModeButtonClicked, 1)
				[
					SNew(STextBlock)
					.Text(FText::Format(LOCTEXT("Preview3DModeFmt", "3D ({0})"), FText::AsNumber(Count3D)))
				]
			];
	}

	PreviewModeSwitcherHost->SetContent(
		SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
		.BorderBackgroundColor(Theme.PanelBackgroundColor)
		.Padding(FMargin(6.0f, 4.0f, 6.0f, 2.0f))
		[
			ModeButtonsBox
		]);
}

void SFancyDetailsWindow::CancelValidationDebounce()
{
	if (ValidationTickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(ValidationTickerHandle);
		ValidationTickerHandle.Reset();
	}
}

void SFancyDetailsWindow::RefreshAllPreviewAndCustomControls()
{
	if (Preview2DControl.IsValid())
	{
		Preview2DControl->RefreshItems();
	}
	if (Preview3DControl.IsValid())
	{
		Preview3DControl->RefreshItems();
	}
	if (PreviewUMGControl.IsValid())
	{
		PreviewUMGControl->RefreshItems();
	}
	for (const TSharedPtr<IFancyPreviewPanelControl>& ExtraControl : ExtraTabControls)
	{
		if (ExtraControl.IsValid())
		{
			ExtraControl->RefreshItems();
		}
	}
	if (FullCustomControl.IsValid() && IsFullOverrideActive())
	{
		FullCustomControl->RefreshItems();
	}
}

void SFancyDetailsWindow::SyncPreviewPanelVisibility()
{
	const bool bHas2D = Preview2DControl.IsValid() && Preview2DControl->HasPreviewItems();
	const bool bHas3D = Preview3DControl.IsValid() && Preview3DControl->HasPreviewItems();
	const bool bHasUMG = PreviewUMGControl.IsValid() && PreviewUMGControl->HasPreviewItems();

	auto IsModeAvailable = [bHas2D, bHas3D, bHasUMG](int32 ModeIdx) -> bool
	{
		if (ModeIdx == 0)
		{
			return bHas2D;
		}
		if (ModeIdx == 1)
		{
			return bHas3D;
		}
		if (ModeIdx == 2)
		{
			return bHasUMG;
		}
		return false;
	};

	if (bHasUserPreviewModeOverride == false || IsModeAvailable(ActivePreviewModeIndex) == false)
	{
		if (bHasUMG)
		{
			ActivePreviewModeIndex = 2;
		}
		else if (bHas2D && bHas3D == false)
		{
			ActivePreviewModeIndex = 0;
		}
		else if (bHas3D && bHas2D == false)
		{
			ActivePreviewModeIndex = 1;
		}
		else if (bHas2D && bHas3D)
		{
			const bool b3DPrimary = Preview3DControl->HasPrimaryPreviewItem();
			const bool b2DPrimary = Preview2DControl->HasPrimaryPreviewItem();
			ActivePreviewModeIndex = (b3DPrimary && b2DPrimary == false) ? 1 : 0;
		}
	}

	if (PreviewContentSwitcher.IsValid())
	{
		PreviewContentSwitcher->SetActiveWidgetIndex(ActivePreviewModeIndex);
	}

	// 비활성 모드(또는 Full Custom 활성 중) 패널은 bIsPanelShown=false를 유지해
	// 안 보고 있는 Soft 에셋·3D Scene·UMG 위젯이 불필요하게 로드·생성되지 않게 차단한다.
	const bool bDrawerVisible = IsPreviewPanelVisible();
	if (Preview2DControl.IsValid())
	{
		Preview2DControl->SetPanelShown(bDrawerVisible && ActivePreviewModeIndex == 0 && bHas2D);
	}
	if (Preview3DControl.IsValid())
	{
		Preview3DControl->SetPanelShown(bDrawerVisible && ActivePreviewModeIndex == 1 && bHas3D);
	}
	if (PreviewUMGControl.IsValid())
	{
		PreviewUMGControl->SetPanelShown(bDrawerVisible && ActivePreviewModeIndex == 2 && bHasUMG);
	}
}

void SFancyDetailsWindow::HandleToggleBrowser()
{
	bBrowserExpanded = (bBrowserExpanded == false);
}

void SFancyDetailsWindow::HandleTogglePreview()
{
	SetPreviewExpanded(bPreviewExpanded == false);
}

void SFancyDetailsWindow::HandleToggleFullOverride()
{
	SetFullOverrideActive(IsFullOverrideActive() == false);
	RebuildToolbar();
}

void SFancyDetailsWindow::HandleRevalidate()
{
	CancelValidationDebounce();
	if (Context.IsValid())
	{
		Context->RunValidationNow();
	}
}

void SFancyDetailsWindow::HandleSaveStyle()
{
	if (Context.IsValid())
	{
		FString SavedPath;
		if (FFancyStyleSheetSerializer::SaveLocalOverrideStyle(Context->GetLayoutModel(), &SavedPath))
		{
			UE_LOG(LogFancyDetails, Log, TEXT("[FancyDetails] 스타일 시트 저장 완료 | Path=%s"), *SavedPath);
		}
	}
}

FReply SFancyDetailsWindow::HandleTabButtonClicked(int32 TabIndex)
{
	SetActiveTabIndex(TabIndex);
	return FReply::Handled();
}

FReply SFancyDetailsWindow::HandlePreviewModeButtonClicked(int32 ModeIndex)
{
	SetActivePreviewModeIndex(ModeIndex);
	return FReply::Handled();
}

FSlateColor SFancyDetailsWindow::GetShellBackgroundColor() const
{
	if (Context.IsValid())
	{
		return FSlateColor(Context->GetTheme().ShellBackgroundColor);
	}
	return FSlateColor(FFancyThemeData::MakeDefaultDark().ShellBackgroundColor);
}

FSlateColor SFancyDetailsWindow::GetTabButtonColor(int32 TabIndex) const
{
	if (ActiveTabIndex == TabIndex && Context.IsValid())
	{
		return FSlateColor(Context->GetTheme().AccentColor);
	}
	return FSlateColor::UseStyle();
}

FSlateColor SFancyDetailsWindow::GetPreviewModeButtonColor(int32 ModeIndex) const
{
	if (ActivePreviewModeIndex == ModeIndex && Context.IsValid())
	{
		return FSlateColor(Context->GetTheme().AccentColor);
	}
	return FSlateColor::UseStyle();
}

EVisibility SFancyDetailsWindow::GetBrowserDrawerVisibility() const
{
	return IsBrowserVisible() ? EVisibility::Visible : EVisibility::Collapsed;
}

EVisibility SFancyDetailsWindow::GetPreviewDrawerVisibility() const
{
	return IsPreviewPanelVisible() ? EVisibility::Visible : EVisibility::Collapsed;
}

EVisibility SFancyDetailsWindow::GetPreviewModeSwitcherVisibility() const
{
	const int32 AvailableModeCount =
		((Preview2DControl.IsValid() && Preview2DControl->HasPreviewItems()) ? 1 : 0)
		+ ((Preview3DControl.IsValid() && Preview3DControl->HasPreviewItems()) ? 1 : 0)
		+ ((PreviewUMGControl.IsValid() && PreviewUMGControl->HasPreviewItems()) ? 1 : 0);
	return (AvailableModeCount >= 2) ? EVisibility::Visible : EVisibility::Collapsed;
}

EVisibility SFancyDetailsWindow::GetValidationBannerVisibility() const
{
	if (Context.IsValid() == false || Context->GetLayoutModel().bShowValidationBanner == false)
	{
		return EVisibility::Collapsed;
	}
	const FFancyValidationSummary& Summary = Context->GetValidationSummary();
	return (Summary.HasIssues() || Summary.Result == EDataValidationResult::Invalid)
		? EVisibility::Visible
		: EVisibility::Collapsed;
}

void SFancyDetailsWindow::BeginPreviewSyncBatch(bool bDoResetUserModeOverride)
{
	++PreviewSyncSuppressDepth;
	if (bDoResetUserModeOverride)
	{
		bHasUserPreviewModeOverride = false;
	}
	if (Preview2DControl.IsValid())
	{
		Preview2DControl->SetPanelShown(false);
	}
	if (Preview3DControl.IsValid())
	{
		Preview3DControl->SetPanelShown(false);
	}
	if (PreviewUMGControl.IsValid())
	{
		PreviewUMGControl->SetPanelShown(false);
	}
}

void SFancyDetailsWindow::EndPreviewSyncBatch()
{
	if (PreviewSyncSuppressDepth > 0)
	{
		--PreviewSyncSuppressDepth;
	}
	if (PreviewSyncSuppressDepth == 0)
	{
		FinalizePreviewSyncAndToolbar();
	}
}

void SFancyDetailsWindow::FinalizePreviewSyncAndToolbar()
{
	RebuildPreviewModeSwitcher();
	SyncPreviewPanelVisibility();

	const bool bHasItems = HasAnyPreviewItems();
	if (bHasItems != bLastHasPreviewItems)
	{
		bLastHasPreviewItems = bHasItems;
		RebuildToolbar();
	}
}

void SFancyDetailsWindow::HandleTargetChanging()
{
	// 대상 전환 중(OnTargetChangedEvent → OnLayoutChangedEvent → RebuildWorkspace 끝)에는
	// 두 프리뷰 패널을 숨김으로 유지해 비활성 모드의 선행 Soft 로드를 차단한다.
	BeginPreviewSyncBatch(/*bDoResetUserModeOverride*/ true);
}

void SFancyDetailsWindow::HandleTargetChanged(UObject* NewTarget)
{
	// 대상이 nullptr로 비워질 때는 OnLayoutChangedEvent가 오지 않으므로 여기서 전환 배치를 종료한다.
	if (NewTarget == nullptr)
	{
		EndPreviewSyncBatch();
	}
}

void SFancyDetailsWindow::HandleSelectionChanging()
{
	// Master-Detail 항목 전환 시에도 2D·3D 두 패널 목록이 모두 갱신된 뒤 모드를 1회 확정한다.
	BeginPreviewSyncBatch(/*bDoResetUserModeOverride*/ false);
}

void SFancyDetailsWindow::HandleSelectionChangedCompleted()
{
	EndPreviewSyncBatch();
}

void SFancyDetailsWindow::HandleLayoutChanged()
{
	const bool bHadOuterBatch = (PreviewSyncSuppressDepth > 0);
	if (bHadOuterBatch == false)
	{
		BeginPreviewSyncBatch(/*bDoResetUserModeOverride*/ false);
	}

	if (Context.IsValid())
	{
		if (bHasUserPreviewOverride)
		{
			// 사용자가 프리뷰를 명시적으로 끈 상태에서 에셋 전환·BP 리컴파일이 일어나도 Soft 에셋이 의도치 않게 로드되지 않게 유지한다.
			bPreviewExpanded = bUserPreviewExpanded;
			Context->SetShowPreviewPanel(bUserPreviewExpanded);
		}
		else
		{
			bPreviewExpanded = Context->GetLayoutModel().bShowPreviewPanel;
		}
	}
	RebuildValidationBanner();
	RebuildWorkspace();
	RebuildToolbar();
	bLastHasPreviewItems = HasAnyPreviewItems();
	EndPreviewSyncBatch();
}

void SFancyDetailsWindow::HandleValidationUpdated(const FFancyValidationSummary& Summary)
{
	RebuildValidationBanner();
}

void SFancyDetailsWindow::HandleThemeChanged(const FFancyThemeData& NewTheme)
{
	RebuildValidationBanner();
	RebuildPreviewModeSwitcher();
}

void SFancyDetailsWindow::HandleDataEdited()
{
	ScheduleDebouncedValidation();
}

void SFancyDetailsWindow::HandlePreviewItemsUpdated()
{
	if (PreviewSyncSuppressDepth > 0)
	{
		return;
	}

	FinalizePreviewSyncAndToolbar();
}

void SFancyDetailsWindow::HandleStyleFilesChanged(const FFancyStyleFileChangeBatch& ChangeBatch)
{
	if (Context.IsValid() == false)
	{
		return;
	}

	UObject* Target = Context->GetTargetObject();
	if (IsValid(Target) == false)
	{
		return;
	}

	const FName TargetClassName = Target->GetClass()->GetFName();
	const FName ActiveThemeName = Context->GetTheme().ThemeName;
	const FName LayoutThemeName = Context->GetLayoutModel().ThemeName;

	const bool bReloadStyle = ChangeBatch.AffectsStyleClass(TargetClassName);
	const bool bReloadTheme = ChangeBatch.AffectsTheme(ActiveThemeName) || ChangeBatch.AffectsTheme(LayoutThemeName);

	if (bReloadStyle || bReloadTheme)
	{
		if (bReloadStyle)
		{
			// 외부 스타일 시트 파일이 수정된 경우 파일의 showPreviewPanel 설정을 존중한다.
			bHasUserPreviewOverride = false;
		}
		Context->ReloadStyleAndThemeFromDisk(bReloadStyle, bReloadTheme);
	}
}

void SFancyDetailsWindow::HandleExternalObjectPropertyChanged(UObject* InObject, FPropertyChangedEvent& InPropertyChangedEvent)
{
	if (InObject == nullptr || Context.IsValid() == false)
	{
		return;
	}

	// 슬라이더·컬러 피커 드래그(Interactive) 중에는 매 프레임 프리뷰 위젯과 썸네일을 재생성하지 않는다.
	if (InPropertyChangedEvent.ChangeType == EPropertyChangeType::Interactive)
	{
		return;
	}

	UObject* Target = Context->GetTargetObject();
	if (IsValid(Target) == false)
	{
		return;
	}

	if (InObject == Target || InObject->IsIn(Target))
	{
		ScheduleDebouncedValidation();
		RefreshAllPreviewAndCustomControls();
	}
}

void SFancyDetailsWindow::HandleAllDetailsFinishedChangingProperties(const FPropertyChangedEvent& PropertyChangedEvent)
{
	if (Context.IsValid())
	{
		Context->NotifyTargetEdited();
	}
	else
	{
		ScheduleDebouncedValidation();
	}
}

#undef LOCTEXT_NAMESPACE

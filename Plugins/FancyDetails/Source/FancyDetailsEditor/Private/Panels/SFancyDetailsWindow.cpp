#include "Panels/SFancyDetailsWindow.h"

#include "Core/FancyPanelRegistry.h"
#include "Core/FancyTheme.h"
#include "DetailCategoryBuilder.h"
#include "DetailLayoutBuilder.h"
#include "DetailsViewStyleKey.h"
#include "Editor.h"
#include "FancyDetailsCoreModule.h"
#include "FancyDetailsEditorModule.h"
#include "FancyDetailsToolMenuContext.h"
#include "FileHelpers.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "HotReload/FancyStyleHotReloadWatcher.h"
#include "IDetailCustomization.h"
#include "IDetailsView.h"
#include "Input/Events.h"
#include "Modules/ModuleManager.h"
#include "Panels/SFancyAssetBrowserPanel.h"
#include "Panels/SFancyCategoryDetailsPanel.h"
#include "Panels/SFancyMasterDetailPanel.h"
#include "Panels/SFancyPreview2DPanel.h"
#include "PropertyEditorModule.h"
#include "Serialization/FancyStyleSheetSerializer.h"
#include "Style/FancyUIPrimitives.h"
#include "Styling/AppStyle.h"
#include "ToolMenus.h"
#include "UObject/Package.h"
#include "UObject/UObjectGlobals.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SComboButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SDPIScaler.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSplitter.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "SFancyDetailsWindow"

namespace SFancyDetailsWindowPrivate
{
	constexpr float ValidationDebounceSeconds = 0.4f;
	constexpr float MinDrawerFraction = 0.10f;
	constexpr float MaxDrawerFraction = 0.45f;
	const FName MasterDetailWidgetTypeName(TEXT("SFancyMasterDetailPanel"));
	const FName Preview2DWidgetTypeName(TEXT("SFancyPreview2DPanel"));

	/** All 탭의 IDetailsView에도 카테고리 틴트와 커스텀 프로퍼티 라벨 폰트·여백을 일관 적용한다. */
	class FFancyAllDetailsCustomization : public IDetailCustomization
	{
	public:
		FFancyAllDetailsCustomization(
			TWeakPtr<FFancyDetailsContext> InContext,
			TWeakPtr<FFancyUIThemeBrushes> InBrushes)
			: ContextWeak(InContext)
			, BrushesWeak(InBrushes)
		{
		}

		virtual void CustomizeDetails(IDetailLayoutBuilder& DetailBuilder) override
		{
			TSharedPtr<FFancyDetailsContext> PinnedContext = ContextWeak.Pin();
			TSharedPtr<FFancyUIThemeBrushes> PinnedBrushes = BrushesWeak.Pin();
			if (PinnedContext.IsValid() == false)
			{
				return;
			}

			const FLinearColor Tint = PinnedContext->GetTheme().CategoryHeaderTint;
			TArray<FName> CategoryNames;
			DetailBuilder.GetCategoryNames(CategoryNames);
			for (const FName CategoryName : CategoryNames)
			{
				IDetailCategoryBuilder& Category = DetailBuilder.EditCategory(CategoryName);
				Category.SetColor(Tint);

				if (PinnedBrushes.IsValid())
				{
					TArray<TSharedRef<IPropertyHandle>> DefaultProps;
					Category.GetDefaultProperties(DefaultProps, /*bSimpleProperties*/ true, /*bAdvancedProperties*/ true);
					for (const TSharedRef<IPropertyHandle>& PropHandle : DefaultProps)
					{
						if (IDetailPropertyRow* Row = DetailBuilder.EditDefaultProperty(PropHandle))
						{
							FancyUI::ApplyFancyPropertyRowStyle(*Row, PropHandle, PinnedBrushes.ToSharedRef());
						}
					}
				}
			}
		}

	private:
		TWeakPtr<FFancyDetailsContext> ContextWeak;
		TWeakPtr<FFancyUIThemeBrushes> BrushesWeak;
	};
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

	ThemeBrushes = MakeShared<FFancyUIThemeBrushes>(Context->GetTheme());
	TSharedRef<FFancyUIThemeBrushes> Brushes = ThemeBrushes.ToSharedRef();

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
		.Context(Context)
		.ThemeBrushes(ThemeBrushes);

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

	// 중앙 메인 카드 (언더라인 탭 바 + ContentSwitcher 또는 Full Custom Override)
	CenterMainCard = SNew(SBorder)
		.BorderImage(&Brushes->CardBrush)
		.Padding(0.0f)
		[
			SAssignNew(WorkspaceSwitcher, SWidgetSwitcher)

			+ SWidgetSwitcher::Slot()
			[
				SNew(SVerticalBox)

				// 가로 스크롤 지원 언더라인 탭 바
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(6.0f, 0.0f)
				[
					SNew(SScrollBox)
					.Orientation(Orient_Horizontal)
					.ScrollBarVisibility(EVisibility::Collapsed)

					+ SScrollBox::Slot()
					[
						SAssignNew(TabBarBox, SHorizontalBox)
					]
				]

				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					FancyUI::MakeHorizontalDivider(Brushes)
				]

				+ SVerticalBox::Slot()
				.FillHeight(1.0f)
				[
					SAssignNew(ContentSwitcher, SWidgetSwitcher)
				]
			]

			+ SWidgetSwitcher::Slot()
			[
				SAssignNew(FullCustomHost, SBox)
			]
		];

	// 우측 프리뷰 드로어 카드 (1차 범위: 외곽 둥근 카드 프레임 + 상단 세그먼트 스위처만 정돈, 2D/3D 내부는 유지)
	PreviewDrawerCard = SNew(SBorder)
		.BorderImage(&Brushes->CardBrush)
		.Padding(0.0f)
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
		];

	ChildSlot
	[
		SNew(SDPIScaler)
		.DPIScale(this, &SFancyDetailsWindow::GetWindowDPIScale)
		[
			SNew(SBorder)
			.BorderImage(&Brushes->ShellBrush)
			.Padding(0.0f)
			[
				SNew(SVerticalBox)

				// 1. 상단 Asset Header (에셋명 · Unsaved · 클래스 칩 · 상태 필 · Save Asset)
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					BuildAssetHeaderWidget()
				]

				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					FancyUI::MakeHorizontalDivider(Brushes)
				]

				// 2. 정리된 3구역 Toolbar (좌: PANELS LED 토글 + View 메뉴 / 우: UToolMenus Actions·Tools·DataBridge)
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					BuildToolbarBarWidget()
				]

				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					FancyUI::MakeHorizontalDivider(Brushes)
				]

				// 3. 반투명 검증 배너 (이슈 시에만 표시)
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(8.0f, 8.0f, 8.0f, 0.0f)
				[
					SAssignNew(ValidationBannerHost, SBox)
					.Visibility(this, &SFancyDetailsWindow::GetValidationBannerVisibility)
				]

				// 4. 3단 SSplitter 워크스페이스 (에셋 브라우저 | 중앙 메인 | 우측 프리뷰)
				+ SVerticalBox::Slot()
				.FillHeight(1.0f)
				.Padding(8.0f)
				[
					SAssignNew(MainSplitter, SSplitter)
					.Orientation(Orient_Horizontal)
					.PhysicalSplitterHandleSize(6.0f)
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
	RebuildMainSplitterSlots(/*bForceRebuild*/ true);
}

void SFancyDetailsWindow::PostUndo(bool bSuccess)
{
	ScheduleDebouncedValidation();
	RefreshAllPreviewAndCustomControls();
}

FReply SFancyDetailsWindow::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey Key = InKeyEvent.GetKey();

	// Ctrl+S (Shift 미포함): 현재 편집 중인 DataAsset 패키지 즉시 저장
	if (InKeyEvent.IsControlDown() && InKeyEvent.IsShiftDown() == false && InKeyEvent.IsAltDown() == false && Key == EKeys::S)
	{
		if (Context.IsValid() && Context->IsTargetAsset())
		{
			HandleSaveAssetClicked();
			return FReply::Handled();
		}
	}

	// F5: IsDataValid 즉시 재검증
	if (Key == EKeys::F5)
	{
		HandleRevalidate();
		return FReply::Handled();
	}

	// 텍스트 입력 중이 아닐 때 활성 Master-Detail 탭으로 Delete / Ctrl+D / Alt+Up/Down 포워딩
	if (FancyUI::IsEditableTextFocused() == false && IsFullOverrideActive() == false)
	{
		const int32 FirstContainerTabIdx = 1 + CategoryPanels.Num();
		const int32 ActiveContainerIndex = ActiveTabIndex - FirstContainerTabIdx;
		if (TSharedPtr<SFancyMasterDetailPanel> ActiveMaster = GetMasterDetailPanel(ActiveContainerIndex))
		{
			if (ActiveMaster->HandleShortcutKey(InKeyEvent))
			{
				return FReply::Handled();
			}
		}
	}

	return SCompoundWidget::OnKeyDown(MyGeometry, InKeyEvent);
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
	RebuildMainSplitterSlots();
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

void SFancyDetailsWindow::SetSavedBrowserFraction(float InFraction)
{
	SavedBrowserFraction = FMath::Clamp(InFraction, SFancyDetailsWindowPrivate::MinDrawerFraction, SFancyDetailsWindowPrivate::MaxDrawerFraction);
}

void SFancyDetailsWindow::SetSavedPreviewFraction(float InFraction)
{
	SavedPreviewFraction = FMath::Clamp(InFraction, SFancyDetailsWindowPrivate::MinDrawerFraction, SFancyDetailsWindowPrivate::MaxDrawerFraction);
}

int32 SFancyDetailsWindow::GetMainSplitterSlotCount() const
{
	if (MainSplitter.IsValid() && MainSplitter->GetChildren() != nullptr)
	{
		return MainSplitter->GetChildren()->Num();
	}
	return 0;
}

void SFancyDetailsWindow::SetActivePreviewModeIndex(int32 NewModeIndex)
{
	ActivePreviewModeIndex = FMath::Clamp(NewModeIndex, 0, 2);
	bHasUserPreviewModeOverride = true;
	SyncPreviewPanelVisibility();
	RebuildPreviewModeSwitcher();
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

TSharedRef<SWidget> SFancyDetailsWindow::BuildAssetHeaderWidget()
{
	TSharedRef<FFancyUIThemeBrushes> Brushes = ThemeBrushes.ToSharedRef();

	return SNew(SBorder)
		.BorderImage(&Brushes->HeaderBrush)
		.Padding(FMargin(12.0f, 7.0f))
		[
			SNew(SHorizontalBox)

			// 에셋 아이콘 배지
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(0.0f, 0.0f, 8.0f, 0.0f)
			[
				SNew(SBox)
				.WidthOverride(26.0f)
				.HeightOverride(26.0f)
				[
					SNew(SBorder)
					.BorderImage(&Brushes->AccentIconBadgeBrush)
					.HAlign(HAlign_Center)
					.VAlign(VAlign_Center)
					.Padding(0.0f)
					[
						SNew(SImage)
						.Image(FAppStyle::GetBrush(TEXT("Icons.Details")))
						.DesiredSizeOverride(FVector2D(14.0f, 14.0f))
						.ColorAndOpacity_Lambda([Brushes]()
						{
							return FSlateColor(Brushes->CachedTheme.AccentColor);
						})
					]
				]
			]

			// 에셋명
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(0.0f, 0.0f, 8.0f, 0.0f)
			[
				SNew(STextBlock)
				.Text(this, &SFancyDetailsWindow::GetAssetDisplayNameText)
				.Font_Lambda([Brushes]() { return Brushes->GetAssetTitleFont(); })
				.ColorAndOpacity_Lambda([Brushes]()
				{
					return FSlateColor(Brushes->CachedTheme.TextPrimaryColor);
				})
			]

			// Unsaved 필 (Dirty일 때만 표시)
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(0.0f, 0.0f, 7.0f, 0.0f)
			[
				SNew(SBorder)
				.Visibility(this, &SFancyDetailsWindow::GetDirtyPillVisibility)
				.BorderImage(&Brushes->DirtyPillBrush)
				.Padding(FMargin(7.0f, 2.0f))
				[
					SNew(SHorizontalBox)

					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					.Padding(0.0f, 0.0f, 4.0f, 0.0f)
					[
						SNew(SBox)
						.WidthOverride(6.0f)
						.HeightOverride(6.0f)
						[
							SNew(SBorder)
							.BorderImage(&Brushes->DirtyDotBrush)
							.Padding(0.0f)
						]
					]

					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					[
						SNew(STextBlock)
						.Text(LOCTEXT("UnsavedPill", "Unsaved"))
						.Font_Lambda([Brushes]() { return Brushes->GetSubtextFont(); })
						.ColorAndOpacity_Lambda([Brushes]()
						{
							return FSlateColor(Brushes->CachedTheme.IsLightTheme()
								? FLinearColor(0.68f, 0.34f, 0.02f, 1.0f)
								: FLinearColor(0.98f, 0.75f, 0.22f, 1.0f));
						})
					]
				]
			]

			// UClass 모노스페이스 필
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			[
				SNew(SBorder)
				.BorderImage(&Brushes->ElevatedChipBrush)
				.Padding(FMargin(7.0f, 2.0f))
				[
					SNew(STextBlock)
					.Text(this, &SFancyDetailsWindow::GetTargetClassNameText)
					.Font_Lambda([Brushes]() { return Brushes->GetMonoBadgeFont(); })
					.ColorAndOpacity_Lambda([Brushes]()
					{
						return FSlateColor(Brushes->CachedTheme.TextMutedColor);
					})
				]
			]

			// 우측 여백 채움
			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			[
				SNullWidget::NullWidget
			]

			// 검증 상태 필 (클릭 시 즉시 Revalidate)
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(0.0f, 0.0f, 8.0f, 0.0f)
			[
				SNew(SButton)
				.ButtonStyle(&Brushes->GhostButtonStyle)
				.ContentPadding(FMargin(0.0f))
				.ToolTipText(LOCTEXT("StatusPillTip", "Click to run IsDataValid immediately (F5)."))
				.OnClicked(this, &SFancyDetailsWindow::HandleStatusPillClicked)
				[
					SNew(SBorder)
					.BorderImage(this, &SFancyDetailsWindow::GetStatusPillBrush)
					.Padding(FMargin(9.0f, 3.0f))
					[
						SNew(STextBlock)
						.Text(this, &SFancyDetailsWindow::GetStatusPillText)
						.Font_Lambda([Brushes]() { return Brushes->GetSubtextFont(); })
						.ColorAndOpacity(this, &SFancyDetailsWindow::GetStatusPillTextColor)
					]
				]
			]

			// Save Asset 버튼 (Dirty일 때 Primary 강조, 미변경 시 비활성)
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			[
				SNew(SBox)
				.HeightOverride(24.0f)
				.Visibility(this, &SFancyDetailsWindow::GetAssetOnlyVisibility)
				[
					SNew(SButton)
					.ButtonStyle(&Brushes->PrimaryButtonStyle)
					.ToolTipText(LOCTEXT("SaveAssetBtnTip", "Save the currently edited asset package (.uasset) (Ctrl+S)."))
					.IsEnabled(this, &SFancyDetailsWindow::IsTargetAssetDirty)
					.OnClicked(this, &SFancyDetailsWindow::HandleSaveAssetClicked)
					[
						SNew(SHorizontalBox)

						+ SHorizontalBox::Slot()
						.AutoWidth()
						.VAlign(VAlign_Center)
						.Padding(0.0f, 0.0f, 5.0f, 0.0f)
						[
							SNew(SImage)
							.Image(FAppStyle::GetBrush(TEXT("Icons.Save")))
							.DesiredSizeOverride(FVector2D(12.0f, 12.0f))
							.ColorAndOpacity(FLinearColor::White)
						]

						+ SHorizontalBox::Slot()
						.AutoWidth()
						.VAlign(VAlign_Center)
						[
							SNew(STextBlock)
							.Text(LOCTEXT("SaveAssetBtn", "Save Asset"))
							.Font_Lambda([Brushes]() { return Brushes->GetBodyFont(/*bIsBold*/ true); })
							.ColorAndOpacity(FLinearColor::White)
						]
					]
				]
			]
		];
}

TSharedRef<SWidget> SFancyDetailsWindow::BuildToolbarBarWidget()
{
	TSharedRef<FFancyUIThemeBrushes> Brushes = ThemeBrushes.ToSharedRef();

	return SNew(SBorder)
		.BorderImage(&Brushes->ShellBrush)
		.Padding(FMargin(10.0f, 5.0f))
		[
			SNew(SHorizontalBox)

			// 좌측 Zone 1: PANELS LED 토글 캡슐 (Assets / Preview)
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(0.0f, 0.0f, 6.0f, 0.0f)
			[
				SNew(SHorizontalBox)
				.Visibility(this, &SFancyDetailsWindow::GetPanelsTrackVisibility)

				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				[
					SNew(SBorder)
					.BorderImage(&Brushes->TrackBrush)
					.Padding(FMargin(2.0f))
					[
						SNew(SHorizontalBox)

						+ SHorizontalBox::Slot()
						.AutoWidth()
						[
							SNew(SBox)
							.Visibility(this, &SFancyDetailsWindow::GetAssetOnlyVisibility)
							[
								FancyUI::MakePanelToggleButton(
									Brushes,
									Brushes->SidePanelLeftCloseBrush.Get(),
									Brushes->SidePanelLeftOpenBrush.Get(),
									LOCTEXT("AssetsPanelToggle", "Assets"),
									LOCTEXT("AssetsPanelToggleTip", "Show or hide the left same-class asset browser."),
									TAttribute<bool>::CreateSP(this, &SFancyDetailsWindow::IsBrowserVisible),
									FOnClicked::CreateSP(this, &SFancyDetailsWindow::HandleBrowserToggleClicked))
							]
						]

						+ SHorizontalBox::Slot()
						.AutoWidth()
						.Padding(2.0f, 0.0f, 0.0f, 0.0f)
						[
							SNew(SBox)
							.Visibility(this, &SFancyDetailsWindow::GetPreviewToggleVisibility)
							[
								FancyUI::MakePanelToggleButton(
									Brushes,
									Brushes->SidePanelRightCloseBrush.Get(),
									Brushes->SidePanelRightOpenBrush.Get(),
									LOCTEXT("PreviewPanelToggle", "Preview"),
									LOCTEXT("PreviewPanelToggleTip", "Show or hide the right 2D/3D preview panel (soft assets stay unloaded while hidden)."),
									TAttribute<bool>::CreateSP(this, &SFancyDetailsWindow::IsPreviewPanelVisible),
									FOnClicked::CreateSP(this, &SFancyDetailsWindow::HandlePreviewToggleClicked))
							]
						]
					]
				]

				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				.Padding(6.0f, 0.0f, 0.0f, 0.0f)
				[
					FancyUI::MakeVerticalDivider(Brushes, 18.0f)
				]
			]

			// 좌측 Zone 2: View ▾ 드롭다운 (Theme + Details Style + Export Layout JSON)
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			[
				SNew(SComboButton)
				.ComboButtonStyle(&FAppStyle::Get().GetWidgetStyle<FComboButtonStyle>(TEXT("SimpleComboButton")))
				.HasDownArrow(true)
				.ToolTipText(LOCTEXT("ViewDropdownTip", "Change theme preset, Card/Classic density, or export layout JSON (.fancystyle.json)."))
				.OnGetMenuContent(this, &SFancyDetailsWindow::BuildViewDropdownMenu)
				.ButtonContent()
				[
					SNew(SHorizontalBox)

					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					.Padding(0.0f, 0.0f, 5.0f, 0.0f)
					[
						SNew(SImage)
						.Image(FAppStyle::GetBrush(TEXT("Icons.Layout")))
						.DesiredSizeOverride(FVector2D(13.0f, 13.0f))
						.ColorAndOpacity_Lambda([Brushes]()
						{
							return FSlateColor(Brushes->CachedTheme.TextMutedColor);
						})
					]

					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					[
						SNew(STextBlock)
						.Text(this, &SFancyDetailsWindow::GetViewDropdownLabelText)
						.Font_Lambda([Brushes]() { return Brushes->GetBodyFont(); })
						.ColorAndOpacity_Lambda([Brushes]()
						{
							return FSlateColor(Brushes->CachedTheme.TextPrimaryColor);
						})
					]
				]
			]

			// 좌우 분리 여백
			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			[
				SNullWidget::NullWidget
			]

			// 우측 Zone 3: UToolMenus("FancyDetails.Toolbar") (Actions + Tools + DataBridge 확장)
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			[
				SAssignNew(ToolbarHost, SBox)
			]
		];
}

TSharedRef<SWidget> SFancyDetailsWindow::BuildViewDropdownMenu()
{
	FMenuBuilder MenuBuilder(/*bInShouldCloseWindowAfterMenuSelection*/ true, nullptr);
	TWeakPtr<FFancyDetailsContext> ContextWeak = Context;
	TWeakPtr<SFancyDetailsWindow> SelfWeak = StaticCastSharedRef<SFancyDetailsWindow>(AsShared());

	MenuBuilder.BeginSection(TEXT("FancyThemeSection"), LOCTEXT("MenuSectionTheme", "Theme"));
	{
		for (const FFancyThemeData& Theme : FFancyThemeData::GetAvailableThemes())
		{
			const FName ThemeName = Theme.ThemeName;
			MenuBuilder.AddMenuEntry(
				Theme.DisplayName,
				FText::Format(LOCTEXT("ThemeItemTip", "Apply color theme '{0}'."), Theme.DisplayName),
				FSlateIcon(),
				FUIAction(
					FExecuteAction::CreateLambda([ContextWeak, ThemeName]()
					{
						if (TSharedPtr<FFancyDetailsContext> Ctx = ContextWeak.Pin())
						{
							Ctx->SetThemeByName(ThemeName);
						}
					}),
					FCanExecuteAction(),
					FIsActionChecked::CreateLambda([ContextWeak, ThemeName]() -> bool
					{
						TSharedPtr<FFancyDetailsContext> Ctx = ContextWeak.Pin();
						return Ctx.IsValid() && Ctx->GetTheme().ThemeName == ThemeName;
					})),
				NAME_None,
				EUserInterfaceActionType::RadioButton);
		}
	}
	MenuBuilder.EndSection();

	MenuBuilder.BeginSection(TEXT("FancyDensitySection"), LOCTEXT("MenuSectionDensity", "Details Style"));
	{
		MenuBuilder.AddMenuEntry(
			LOCTEXT("StyleCardOption", "Card (Rounded · Spaced)"),
			LOCTEXT("StyleCardTip", "Use UE5 Card DetailsView layout with outer margins and rounded headers."),
			FSlateIcon(),
			FUIAction(
				FExecuteAction::CreateLambda([ContextWeak]()
				{
					if (TSharedPtr<FFancyDetailsContext> Ctx = ContextWeak.Pin())
					{
						Ctx->SetUseCardStyle(true);
					}
				}),
				FCanExecuteAction(),
				FIsActionChecked::CreateLambda([ContextWeak]() -> bool
				{
					TSharedPtr<FFancyDetailsContext> Ctx = ContextWeak.Pin();
					return Ctx.IsValid() && Ctx->GetUseCardStyle();
				})),
			NAME_None,
			EUserInterfaceActionType::RadioButton);

		MenuBuilder.AddMenuEntry(
			LOCTEXT("StyleClassicOption", "Classic (Compact · Flat)"),
			LOCTEXT("StyleClassicTip", "Use classic full-bleed DetailsView layout with zero outer margins."),
			FSlateIcon(),
			FUIAction(
				FExecuteAction::CreateLambda([ContextWeak]()
				{
					if (TSharedPtr<FFancyDetailsContext> Ctx = ContextWeak.Pin())
					{
						Ctx->SetUseCardStyle(false);
					}
				}),
				FCanExecuteAction(),
				FIsActionChecked::CreateLambda([ContextWeak]() -> bool
				{
					TSharedPtr<FFancyDetailsContext> Ctx = ContextWeak.Pin();
					return Ctx.IsValid() && Ctx->GetUseCardStyle() == false;
				})),
			NAME_None,
			EUserInterfaceActionType::RadioButton);
	}
	MenuBuilder.EndSection();

	MenuBuilder.BeginSection(TEXT("FancyScaleSection"), LOCTEXT("MenuSectionUIScale", "UI Scale (Window + Details)"));
	{
		const float ScalePresets[] = { 0.85f, 1.0f, 1.15f, 1.30f };
		for (const float ScaleVal : ScalePresets)
		{
			const int32 Percent = FMath::RoundToInt(ScaleVal * 100.0f);
			const FText Label = (Percent == 100)
				? LOCTEXT("Scale100Label", "100% (Default)")
				: FText::Format(LOCTEXT("ScalePctFmt", "{0}%"), FText::AsNumber(Percent));
			MenuBuilder.AddMenuEntry(
				Label,
				LOCTEXT("ScaleItemTip", "Scale the entire FancyDetails window including property rows via SDPIScaler."),
				FSlateIcon(),
				FUIAction(
					FExecuteAction::CreateLambda([ContextWeak, ScaleVal]()
					{
						if (TSharedPtr<FFancyDetailsContext> Ctx = ContextWeak.Pin())
						{
							Ctx->SetUIScale(ScaleVal);
						}
					}),
					FCanExecuteAction(),
					FIsActionChecked::CreateLambda([ContextWeak, ScaleVal]() -> bool
					{
						TSharedPtr<FFancyDetailsContext> Ctx = ContextWeak.Pin();
						return Ctx.IsValid() && FMath::IsNearlyEqual(Ctx->GetUIScale(), ScaleVal, 0.02f);
					})),
				NAME_None,
				EUserInterfaceActionType::RadioButton);
		}
	}
	MenuBuilder.EndSection();

	MenuBuilder.BeginSection(TEXT("FancyFontSizeSection"), LOCTEXT("MenuSectionFontSize", "Font Size Offset"));
	{
		struct FFontOffsetPreset
		{
			const TCHAR* Label;
			float Offset;
		};
		const FFontOffsetPreset OffsetPresets[] = {
			{ TEXT("Compact (-1 pt)"), -1.0f },
			{ TEXT("Default (0 pt)"), 0.0f },
			{ TEXT("Large (+1.5 pt)"), 1.5f },
			{ TEXT("X-Large (+3 pt)"), 3.0f },
		};
		for (const FFontOffsetPreset& Preset : OffsetPresets)
		{
			const float OffsetVal = Preset.Offset;
			MenuBuilder.AddMenuEntry(
				FText::FromString(Preset.Label),
				LOCTEXT("FontOffsetTip", "Adjust font size across FancyDetails headers, tabs, lists, and property labels."),
				FSlateIcon(),
				FUIAction(
					FExecuteAction::CreateLambda([ContextWeak, OffsetVal]()
					{
						if (TSharedPtr<FFancyDetailsContext> Ctx = ContextWeak.Pin())
						{
							Ctx->SetFontSizeOffset(OffsetVal);
						}
					}),
					FCanExecuteAction(),
					FIsActionChecked::CreateLambda([ContextWeak, OffsetVal]() -> bool
					{
						TSharedPtr<FFancyDetailsContext> Ctx = ContextWeak.Pin();
						return Ctx.IsValid() && FMath::IsNearlyEqual(Ctx->GetFontSizeOffset(), OffsetVal, 0.1f);
					})),
				NAME_None,
				EUserInterfaceActionType::RadioButton);
		}
	}
	MenuBuilder.EndSection();

	if (HasFullOverrideAvailable())
	{
		MenuBuilder.BeginSection(TEXT("FancyOverrideSection"), LOCTEXT("MenuSectionOverride", "Workspace Override"));
		{
			MenuBuilder.AddMenuEntry(
				LOCTEXT("UseCustomLayoutOption", "Use Full Custom UMG Layout"),
				LOCTEXT("UseCustomLayoutTip", "Toggle between the Full Custom UMG widget and the automatic FancyDetails layout."),
				FSlateIcon(),
				FUIAction(
					FExecuteAction::CreateLambda([SelfWeak]()
					{
						if (TSharedPtr<SFancyDetailsWindow> Self = SelfWeak.Pin())
						{
							Self->HandleToggleFullOverride();
						}
					}),
					FCanExecuteAction(),
					FIsActionChecked::CreateLambda([SelfWeak]() -> bool
					{
						TSharedPtr<SFancyDetailsWindow> Self = SelfWeak.Pin();
						return Self.IsValid() && Self->IsFullOverrideActive();
					})),
				NAME_None,
				EUserInterfaceActionType::ToggleButton);
		}
		MenuBuilder.EndSection();
	}

	MenuBuilder.BeginSection(TEXT("FancyLayoutFileSection"), LOCTEXT("MenuSectionLayoutFile", "FancyDetails Layout"));
	{
		MenuBuilder.AddMenuEntry(
			LOCTEXT("ExportLayoutOption", "Export Layout (.fancystyle.json)"),
			LOCTEXT("ExportLayoutTip", "Save current FancyDetails layout and theme settings to Saved/Config/FancyDetails/ (does not save the asset)."),
			FSlateIcon(FAppStyle::GetAppStyleSetName(), TEXT("Icons.Export")),
			FUIAction(FExecuteAction::CreateLambda([SelfWeak]()
			{
				if (TSharedPtr<SFancyDetailsWindow> Self = SelfWeak.Pin())
				{
					Self->HandleSaveStyle();
				}
			})));
	}
	MenuBuilder.EndSection();

	return MenuBuilder.MakeWidget();
}

TSharedRef<SWidget> SFancyDetailsWindow::BuildTabButtonWidget(
	int32 TabIndex,
	const FText& Label,
	TAttribute<FText> OptionalCountText)
{
	TSharedRef<FFancyUIThemeBrushes> Brushes = ThemeBrushes.ToSharedRef();
	const bool bHasCount = OptionalCountText.IsSet() || OptionalCountText.IsBound();

	TSharedRef<SHorizontalBox> LabelRow = SNew(SHorizontalBox)

		+ SHorizontalBox::Slot()
		.AutoWidth()
		.VAlign(VAlign_Center)
		[
			SNew(STextBlock)
			.Text(Label)
			.Font_Lambda([this, Brushes, TabIndex]()
			{
				return Brushes->GetTabFont(ActiveTabIndex == TabIndex);
			})
			.ColorAndOpacity_Lambda([this, Brushes, TabIndex]()
			{
				return FSlateColor((ActiveTabIndex == TabIndex)
					? Brushes->CachedTheme.TextPrimaryColor
					: Brushes->CachedTheme.TextMutedColor);
			})
		];

	if (bHasCount)
	{
		LabelRow->AddSlot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(6.0f, 0.0f, 0.0f, 0.0f)
			[
				SNew(SBorder)
				.BorderImage_Lambda([this, Brushes, TabIndex]() -> const FSlateBrush*
				{
					return (ActiveTabIndex == TabIndex)
						? &Brushes->SelectedRowBrush
						: &Brushes->ElevatedChipBrush;
				})
				.Padding(FMargin(5.0f, 0.5f))
				[
					SNew(STextBlock)
					.Text(OptionalCountText)
					.Font_Lambda([Brushes]() { return Brushes->GetMonoBadgeFont(); })
					.ColorAndOpacity_Lambda([this, Brushes, TabIndex]()
					{
						return FSlateColor((ActiveTabIndex == TabIndex)
							? Brushes->CachedTheme.AccentColor
							: Brushes->CachedTheme.TextMutedColor);
					})
				]
			];
	}

	return SNew(SVerticalBox)

		+ SVerticalBox::Slot()
		.AutoHeight()
		[
			SNew(SButton)
			.ButtonStyle(&Brushes->TabButtonStyle)
			.OnClicked(this, &SFancyDetailsWindow::HandleTabButtonClicked, TabIndex)
			[
				LabelRow
			]
		]

		// 활성 탭 하단 2px 액센트 언더라인 바
		+ SVerticalBox::Slot()
		.AutoHeight()
		[
			SNew(SBox)
			.HeightOverride(2.0f)
			[
				SNew(SBorder)
				.BorderImage_Lambda([this, Brushes, TabIndex]() -> const FSlateBrush*
				{
					return (ActiveTabIndex == TabIndex)
						? &Brushes->AccentBarBrush
						: &Brushes->TransparentBrush;
				})
				.Padding(0.0f)
			]
		];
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
	FancyUI::ApplyDetailsViewStyleFilter(AllDetailsView.ToSharedRef(), Context, Model.bUseCardStyle);
	AllDetailsView->OnFinishedChangingProperties().AddSP(this, &SFancyDetailsWindow::HandleAllDetailsFinishedChangingProperties);
	if (IsValid(Target))
	{
		TWeakPtr<FFancyDetailsContext> WeakCtx = Context;
		TWeakPtr<FFancyUIThemeBrushes> WeakBrushes = ThemeBrushes;
		AllDetailsView->RegisterInstancedCustomPropertyLayout(
			Target->GetClass(),
			FOnGetDetailCustomizationInstance::CreateLambda([WeakCtx, WeakBrushes]() -> TSharedRef<IDetailCustomization>
			{
				return MakeShared<SFancyDetailsWindowPrivate::FFancyAllDetailsCustomization>(WeakCtx, WeakBrushes);
			}));
		AllDetailsView->SetObject(Target, /*bForceRefresh*/ true);
	}

	int32 NextTabIdx = 0;
	TabBarBox->AddSlot()
		.AutoWidth()
		.Padding(0.0f, 0.0f, 2.0f, 0.0f)
		[
			BuildTabButtonWidget(NextTabIdx, LOCTEXT("AllTabLabel", "All"))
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
			.Padding(0.0f, 0.0f, 2.0f, 0.0f)
			[
				BuildTabButtonWidget(TabIdx, TabSpec.DisplayName)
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
				.Context(Context)
				.ThemeBrushes(ThemeBrushes);
		}

		MasterDetailPanels.Add(BuiltWidget);
		TWeakPtr<SFancyDetailsWindow> SelfWeak = StaticCastSharedRef<SFancyDetailsWindow>(AsShared());
		TAttribute<FText> CountBadgeAttr = TAttribute<FText>::CreateLambda([SelfWeak, ContainerIdx]() -> FText
		{
			if (TSharedPtr<SFancyDetailsWindow> Self = SelfWeak.Pin())
			{
				if (TSharedPtr<SFancyMasterDetailPanel> MasterPanel = Self->GetMasterDetailPanel(ContainerIdx))
				{
					return FText::AsNumber(MasterPanel->GetElementCount());
				}
			}
			return FText::AsNumber(0);
		});

		TabBarBox->AddSlot()
			.AutoWidth()
			.Padding(0.0f, 0.0f, 2.0f, 0.0f)
			[
				BuildTabButtonWidget(TabIdx, Spec.DisplayName, CountBadgeAttr)
			];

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
					.Padding(0.0f, 0.0f, 2.0f, 0.0f)
					[
						BuildTabButtonWidget(
							TabIdx,
							ExtraSpec.DisplayName.IsEmpty() ? FText::FromName(ExtraSpec.TabName) : ExtraSpec.DisplayName)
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

	// Full Custom Override: 툴바·검증 배너·에셋 브라우저 쉘은 유지하고 중앙 카드 내부만 교체한다.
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
	if (ValidationBannerHost.IsValid() == false || Context.IsValid() == false || ThemeBrushes.IsValid() == false)
	{
		return;
	}

	const FFancyValidationSummary& Summary = Context->GetValidationSummary();
	const FFancyThemeData& Theme = Context->GetTheme();
	TSharedRef<FFancyUIThemeBrushes> Brushes = ThemeBrushes.ToSharedRef();

	const bool bIsError = (Summary.Errors.Num() > 0 || Summary.Result == EDataValidationResult::Invalid);
	const FSlateBrush* BannerBrush = bIsError ? &Brushes->ErrorBannerBrush : &Brushes->WarningBannerBrush;
	const FSlateBrush* LeftBarBrush = bIsError ? &Brushes->ErrorBarBrush : &Brushes->WarningBarBrush;
	const FLinearColor AccentColor = bIsError ? Theme.ErrorBadgeColor : Theme.WarningBadgeColor;
	const FName IconName = bIsError ? FName(TEXT("Icons.Error")) : FName(TEXT("Icons.Warning"));

	FString StatusPrefix;
	if (bIsError)
	{
		StatusPrefix = FString::Printf(TEXT("Invalid — %d error(s), %d warning(s)"), Summary.Errors.Num(), Summary.Warnings.Num());
	}
	else if (Summary.Warnings.Num() > 0)
	{
		StatusPrefix = FString::Printf(TEXT("Valid with %d warning(s)"), Summary.Warnings.Num());
	}
	else
	{
		StatusPrefix = TEXT("Valid");
	}

	TSharedRef<SVerticalBox> LinesBox = SNew(SVerticalBox);
	LinesBox->AddSlot()
		.AutoHeight()
		[
			SNew(SHorizontalBox)

			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(0.0f, 0.0f, 6.0f, 0.0f)
			[
				SNew(SImage)
				.Image(FAppStyle::GetBrush(IconName))
				.DesiredSizeOverride(FVector2D(13.0f, 13.0f))
				.ColorAndOpacity(AccentColor)
			]

			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			.VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Text(FText::FromString(StatusPrefix))
				.Font(FancyUI::GetBodyFont(/*bIsBold*/ true))
				.ColorAndOpacity(Theme.TextPrimaryColor)
			]
		];

	for (const FText& Err : Summary.Errors)
	{
		LinesBox->AddSlot()
			.AutoHeight()
			.Padding(19.0f, 2.0f, 0.0f, 0.0f)
			[
				SNew(STextBlock)
				.AutoWrapText(true)
				.Text(FText::Format(LOCTEXT("ErrLineFmt", "• [Error] {0}"), Err))
				.Font(FancyUI::GetSubtextFont())
				.ColorAndOpacity(Theme.TextPrimaryColor)
			];
	}

	for (const FText& Warn : Summary.Warnings)
	{
		LinesBox->AddSlot()
			.AutoHeight()
			.Padding(19.0f, 2.0f, 0.0f, 0.0f)
			[
				SNew(STextBlock)
				.AutoWrapText(true)
				.Text(FText::Format(LOCTEXT("WarnLineFmt", "• [Warning] {0}"), Warn))
				.Font(FancyUI::GetSubtextFont())
				.ColorAndOpacity(Theme.TextPrimaryColor)
			];
	}

	// 반투명 틴트 + 좌측 3px 상태 실선 (원색 배경 채우기 금지)
	ValidationBannerHost->SetContent(
		SNew(SBorder)
		.BorderImage(BannerBrush)
		.Padding(FMargin(0.0f))
		[
			SNew(SHorizontalBox)

			+ SHorizontalBox::Slot()
			.AutoWidth()
			[
				SNew(SBox)
				.WidthOverride(3.0f)
				[
					SNew(SBorder)
					.BorderImage(LeftBarBrush)
					.Padding(0.0f)
				]
			]

			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			.Padding(FMargin(10.0f, 7.0f))
			[
				LinesBox
			]
		]);
}

void SFancyDetailsWindow::RebuildPreviewModeSwitcher()
{
	if (PreviewModeSwitcherHost.IsValid() == false || ThemeBrushes.IsValid() == false)
	{
		return;
	}

	const int32 Count2D = Preview2DControl.IsValid() ? Preview2DControl->GetPreviewItemCount() : 0;
	const int32 Count3D = Preview3DControl.IsValid() ? Preview3DControl->GetPreviewItemCount() : 0;
	const bool bHasUMG = PreviewUMGControl.IsValid() && PreviewUMGControl->HasPreviewItems();
	TSharedRef<FFancyUIThemeBrushes> Brushes = ThemeBrushes.ToSharedRef();

	auto MakeSegButton = [this, Brushes](int32 ModeIdx, const FText& Label) -> TSharedRef<SWidget>
	{
		const bool bIsActive = (ActivePreviewModeIndex == ModeIdx);
		return SNew(SVerticalBox)

			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(SButton)
				.ButtonStyle(bIsActive ? &Brushes->SegOnButtonStyle : &Brushes->SegOffButtonStyle)
				.HAlign(HAlign_Center)
				.OnClicked(this, &SFancyDetailsWindow::HandlePreviewModeButtonClicked, ModeIdx)
				[
					SNew(STextBlock)
					.Text(Label)
					.Font(FancyUI::GetBodyFont(bIsActive))
					.ColorAndOpacity(bIsActive ? Brushes->CachedTheme.TextPrimaryColor : Brushes->CachedTheme.TextMutedColor)
				]
			]

			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(SBox)
				.HeightOverride(2.0f)
				[
					SNew(SBorder)
					.BorderImage(bIsActive ? &Brushes->AccentBarBrush : &Brushes->TransparentBrush)
					.Padding(0.0f)
				]
			];
	};

	TSharedRef<SHorizontalBox> ModeButtonsBox = SNew(SHorizontalBox);

	if (bHasUMG)
	{
		ModeButtonsBox->AddSlot()
			.FillWidth(1.0f)
			.Padding(0.0f, 0.0f, 2.0f, 0.0f)
			[
				MakeSegButton(2, LOCTEXT("PreviewUMGModeLabel", "Custom"))
			];
	}

	if (Count2D > 0)
	{
		ModeButtonsBox->AddSlot()
			.FillWidth(1.0f)
			.Padding(1.0f, 0.0f)
			[
				MakeSegButton(0, FText::Format(LOCTEXT("Preview2DModeFmt", "2D ({0})"), FText::AsNumber(Count2D)))
			];
	}

	if (Count3D > 0)
	{
		ModeButtonsBox->AddSlot()
			.FillWidth(1.0f)
			.Padding(2.0f, 0.0f, 0.0f, 0.0f)
			[
				MakeSegButton(1, FText::Format(LOCTEXT("Preview3DModeFmt", "3D ({0})"), FText::AsNumber(Count3D)))
			];
	}

	PreviewModeSwitcherHost->SetContent(
		SNew(SVerticalBox)

		+ SVerticalBox::Slot()
		.AutoHeight()
		[
			SNew(SBorder)
			.BorderImage(&Brushes->ShellBrush)
			.Padding(FMargin(6.0f, 5.0f, 6.0f, 4.0f))
			[
				ModeButtonsBox
			]
		]

		+ SVerticalBox::Slot()
		.AutoHeight()
		[
			FancyUI::MakeHorizontalDivider(Brushes)
		]);
}

void SFancyDetailsWindow::RebuildMainSplitterSlots(bool bForceRebuild)
{
	if (MainSplitter.IsValid() == false || CenterMainCard.IsValid() == false)
	{
		return;
	}

	const bool bShowBrowser = IsBrowserVisible() && AssetBrowserPanel.IsValid();
	const bool bShowPreview = IsPreviewPanelVisible() && PreviewDrawerCard.IsValid();

	if (bForceRebuild == false
		&& bHasBuiltSplitterOnce
		&& bShowBrowser == bLastSplitterHasBrowser
		&& bShowPreview == bLastSplitterHasPreview)
	{
		return;
	}

	bHasBuiltSplitterOnce = true;
	bLastSplitterHasBrowser = bShowBrowser;
	bLastSplitterHasPreview = bShowPreview;

	while (MainSplitter->GetChildren() != nullptr && MainSplitter->GetChildren()->Num() > 0)
	{
		MainSplitter->RemoveAt(0);
	}

	const float BrowserFrac = bShowBrowser ? SavedBrowserFraction : 0.0f;
	const float PreviewFrac = bShowPreview ? SavedPreviewFraction : 0.0f;
	const float CenterFrac = FMath::Max(0.25f, 1.0f - BrowserFrac - PreviewFrac);

	TWeakPtr<SFancyDetailsWindow> SelfWeak = StaticCastSharedRef<SFancyDetailsWindow>(AsShared());

	if (bShowBrowser)
	{
		MainSplitter->AddSlot()
			.Value(BrowserFrac)
			.MinSize(130.0f)
			.OnSlotResized(SSplitter::FOnSlotResized::CreateLambda([SelfWeak](float NewSize)
			{
				if (TSharedPtr<SFancyDetailsWindow> Self = SelfWeak.Pin())
				{
					Self->SetSavedBrowserFraction(NewSize);
				}
			}))
			[
				AssetBrowserPanel.ToSharedRef()
			];
	}

	MainSplitter->AddSlot()
		.Value(CenterFrac)
		.MinSize(260.0f)
		[
			CenterMainCard.ToSharedRef()
		];

	if (bShowPreview)
	{
		MainSplitter->AddSlot()
			.Value(PreviewFrac)
			.MinSize(220.0f)
			.OnSlotResized(SSplitter::FOnSlotResized::CreateLambda([SelfWeak](float NewSize)
			{
				if (TSharedPtr<SFancyDetailsWindow> Self = SelfWeak.Pin())
				{
					Self->SetSavedPreviewFraction(NewSize);
				}
			}))
			[
				PreviewDrawerCard.ToSharedRef()
			];
	}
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

	RebuildMainSplitterSlots();
}

void SFancyDetailsWindow::HandleToggleBrowser()
{
	SetBrowserExpanded(bBrowserExpanded == false);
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

FReply SFancyDetailsWindow::HandleSaveAssetClicked()
{
	if (Context.IsValid() == false || Context->IsTargetAsset() == false)
	{
		return FReply::Handled();
	}

	UObject* DisplayObj = Context->GetDisplayObject();
	if (IsValid(DisplayObj) == false)
	{
		return FReply::Handled();
	}

	UPackage* Pkg = DisplayObj->GetOutermost();
	if (Pkg == nullptr)
	{
		return FReply::Handled();
	}

	TArray<UPackage*> PackagesToSave;
	PackagesToSave.Add(Pkg);
	FEditorFileUtils::PromptForCheckoutAndSave(PackagesToSave, /*bCheckDirty*/ true, /*bPromptToSave*/ false);

	if (AssetBrowserPanel.IsValid())
	{
		AssetBrowserPanel->RefreshAssetList();
	}
	return FReply::Handled();
}

FReply SFancyDetailsWindow::HandleStatusPillClicked()
{
	HandleRevalidate();
	return FReply::Handled();
}

FReply SFancyDetailsWindow::HandleBrowserToggleClicked()
{
	HandleToggleBrowser();
	return FReply::Handled();
}

FReply SFancyDetailsWindow::HandlePreviewToggleClicked()
{
	HandleTogglePreview();
	return FReply::Handled();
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

bool SFancyDetailsWindow::IsTargetAssetDirty() const
{
	if (Context.IsValid() == false || Context->IsTargetAsset() == false)
	{
		return false;
	}
	UObject* DisplayObj = Context->GetDisplayObject();
	if (IsValid(DisplayObj) == false)
	{
		return false;
	}
	const UPackage* Pkg = DisplayObj->GetOutermost();
	return Pkg != nullptr && Pkg->IsDirty();
}

float SFancyDetailsWindow::GetWindowDPIScale() const
{
	if (Context.IsValid())
	{
		return Context->GetUIScale();
	}
	return 1.0f;
}

FText SFancyDetailsWindow::GetAssetDisplayNameText() const
{
	if (Context.IsValid() && IsValid(Context->GetDisplayObject()))
	{
		return FText::FromString(Context->GetDisplayObject()->GetName());
	}
	return LOCTEXT("NoTargetAssetName", "(No Target)");
}

FText SFancyDetailsWindow::GetTargetClassNameText() const
{
	if (Context.IsValid() && IsValid(Context->GetTargetObject()))
	{
		return FText::FromString(Context->GetTargetObject()->GetClass()->GetName());
	}
	return FText::GetEmpty();
}

FText SFancyDetailsWindow::GetViewDropdownLabelText() const
{
	if (Context.IsValid() == false)
	{
		return LOCTEXT("ViewDropdownFallback", "View");
	}
	const FText ThemeDisp = Context->GetTheme().DisplayName;
	const FText StyleDisp = Context->GetUseCardStyle() ? LOCTEXT("CardShort", "Card") : LOCTEXT("ClassicShort", "Classic");
	const int32 ScalePct = FMath::RoundToInt(Context->GetUIScale() * 100.0f);
	if (ScalePct != 100)
	{
		return FText::Format(
			LOCTEXT("ViewDropdownScaleFmt", "View: {0} · {1} · {2}%"),
			ThemeDisp,
			StyleDisp,
			FText::AsNumber(ScalePct));
	}
	return FText::Format(LOCTEXT("ViewDropdownFmt", "View: {0} · {1}"), ThemeDisp, StyleDisp);
}

FText SFancyDetailsWindow::GetStatusPillText() const
{
	if (Context.IsValid() == false)
	{
		return LOCTEXT("StatusUnknown", "Not Validated");
	}
	const FFancyValidationSummary& Summary = Context->GetValidationSummary();
	if (Summary.Errors.Num() > 0 || Summary.Result == EDataValidationResult::Invalid)
	{
		return FText::Format(LOCTEXT("StatusErrFmt", "Invalid ({0})"), FText::AsNumber(Summary.Errors.Num()));
	}
	if (Summary.Warnings.Num() > 0)
	{
		return FText::Format(LOCTEXT("StatusWarnFmt", "Warn ({0})"), FText::AsNumber(Summary.Warnings.Num()));
	}
	if (Summary.Result == EDataValidationResult::NotValidated)
	{
		return LOCTEXT("StatusNotVal", "Unchecked");
	}
	return LOCTEXT("StatusValid", "Valid");
}

FSlateColor SFancyDetailsWindow::GetStatusPillTextColor() const
{
	if (Context.IsValid() == false)
	{
		return FSlateColor::UseForeground();
	}
	const FFancyValidationSummary& Summary = Context->GetValidationSummary();
	const FFancyThemeData& Theme = Context->GetTheme();
	if (Summary.Errors.Num() > 0 || Summary.Result == EDataValidationResult::Invalid)
	{
		return FSlateColor(Theme.ErrorBadgeColor);
	}
	if (Summary.Warnings.Num() > 0)
	{
		return FSlateColor(Theme.WarningBadgeColor);
	}
	if (Summary.Result == EDataValidationResult::NotValidated)
	{
		return FSlateColor(Theme.TextMutedColor);
	}
	return FSlateColor(Theme.ValidBadgeColor);
}

const FSlateBrush* SFancyDetailsWindow::GetStatusPillBrush() const
{
	if (ThemeBrushes.IsValid() == false || Context.IsValid() == false)
	{
		return FAppStyle::GetBrush(TEXT("NoBrush"));
	}
	const FFancyValidationSummary& Summary = Context->GetValidationSummary();
	if (Summary.Errors.Num() > 0 || Summary.Result == EDataValidationResult::Invalid)
	{
		return &ThemeBrushes->ErrorPillBrush;
	}
	if (Summary.Warnings.Num() > 0)
	{
		return &ThemeBrushes->WarningPillBrush;
	}
	if (Summary.Result == EDataValidationResult::NotValidated)
	{
		return &ThemeBrushes->ElevatedChipBrush;
	}
	return &ThemeBrushes->ValidPillBrush;
}

EVisibility SFancyDetailsWindow::GetAssetOnlyVisibility() const
{
	return (Context.IsValid() && Context->IsTargetAsset()) ? EVisibility::Visible : EVisibility::Collapsed;
}

EVisibility SFancyDetailsWindow::GetDirtyPillVisibility() const
{
	return IsTargetAssetDirty() ? EVisibility::Visible : EVisibility::Collapsed;
}

EVisibility SFancyDetailsWindow::GetPreviewToggleVisibility() const
{
	return (IsFullOverrideActive() == false && HasAnyPreviewItems()) ? EVisibility::Visible : EVisibility::Collapsed;
}

EVisibility SFancyDetailsWindow::GetPanelsTrackVisibility() const
{
	const bool bHasBrowserBtn = Context.IsValid() && Context->IsTargetAsset();
	const bool bHasPreviewBtn = (IsFullOverrideActive() == false && HasAnyPreviewItems());
	return (bHasBrowserBtn || bHasPreviewBtn) ? EVisibility::Visible : EVisibility::Collapsed;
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
	RebuildMainSplitterSlots();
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
	if (ThemeBrushes.IsValid())
	{
		ThemeBrushes->UpdateFromTheme(NewTheme);
	}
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

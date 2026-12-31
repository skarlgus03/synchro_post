#pragma once

#include "Containers/Ticker.h"
#include "CoreMinimal.h"
#include "Core/FancyDetailsContext.h"
#include "Core/FancyLayoutModel.h"
#include "EditorUndoClient.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"

class IDetailsView;
class IFancyPreviewPanelControl;
class SBox;
class SFancyAssetBrowserPanel;
class SFancyMasterDetailPanel;
class SFancyPreview2DPanel;
class SHorizontalBox;
class SSplitter;
class SWidget;
class SWidgetSwitcher;
struct FFancyStyleFileChangeBatch;
struct FFancyUIThemeBrushes;

/**
 * 단일 UObject(또는 Data-Only Blueprint CDO)를 대상으로 DESIGN.md 규격의 상단 Asset Header,
 * 3구역 Toolbar(PANELS LED 토글 / View 메뉴 / UToolMenus("FancyDetails.Toolbar")),
 * 반투명 IsDataValid 검증 배너, 3단 SSplitter 워크스페이스(에셋 브라우저 | 탭·Master-Detail | 프리뷰)를 호스팅하는 창 위젯.
 */
class SFancyDetailsWindow : public SCompoundWidget, public FEditorUndoClient
{
	// ========================================= FUNCTIONS ========================================
public:
	SLATE_BEGIN_ARGS(SFancyDetailsWindow)
		: _TargetObject(nullptr)
	{}
		SLATE_ARGUMENT(UObject*, TargetObject)
	SLATE_END_ARGS()

	virtual ~SFancyDetailsWindow() override;

	void Construct(const FArguments& InArgs);

	//~ SWidget interface
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;
	//~ End of SWidget interface

	//~ FEditorUndoClient interface
	virtual void PostUndo(bool bSuccess) override;
	virtual void PostRedo(bool bSuccess) override;
	//~ End of FEditorUndoClient interface

	TSharedRef<FFancyDetailsContext> GetContext() const { return Context.ToSharedRef(); }
	const FFancyLayoutModel& GetLayoutModel() const { return Context->GetLayoutModel(); }

	int32 GetActiveTabIndex() const { return ActiveTabIndex; }
	void SetActiveTabIndex(int32 NewTabIndex);

	int32 GetCategoryPanelCount() const { return CategoryPanels.Num(); }
	int32 GetMasterDetailPanelCount() const { return MasterDetailPanels.Num(); }
	int32 GetExtraTabPanelCount() const { return ExtraTabPanels.Num(); }
	TSharedPtr<SFancyMasterDetailPanel> GetMasterDetailPanel(int32 ContainerIndex) const;
	TSharedPtr<IDetailsView> GetAllDetailsView() const { return AllDetailsView; }
	TSharedPtr<SFancyAssetBrowserPanel> GetAssetBrowserPanel() const { return AssetBrowserPanel; }
	TSharedPtr<SFancyPreview2DPanel> GetPreview2DPanel() const;
	TSharedPtr<IFancyPreviewPanelControl> GetPreview3DControl() const { return Preview3DControl; }
	TSharedPtr<IFancyPreviewPanelControl> GetPreviewUMGControl() const { return PreviewUMGControl; }
	TSharedPtr<IFancyPreviewPanelControl> GetFullCustomControl() const { return FullCustomControl; }
	TSharedPtr<IFancyPreviewPanelControl> GetExtraTabControl(int32 ExtraTabIndex) const;

	bool HasFullOverrideAvailable() const { return FullCustomWidget.IsValid(); }
	bool IsFullOverrideActive() const { return bFullOverrideActive && FullCustomWidget.IsValid(); }
	void SetFullOverrideActive(bool bDoActivate);

	bool IsBrowserVisible() const;
	void SetBrowserExpanded(bool bDoExpand);

	bool IsPreviewPanelVisible() const;
	void SetPreviewExpanded(bool bDoExpand);

	/** SSplitter 좌/우 드로어 비율 조회·설정 (접기/펼치기 복원 검증용). */
	float GetSavedBrowserFraction() const { return SavedBrowserFraction; }
	float GetSavedPreviewFraction() const { return SavedPreviewFraction; }
	void SetSavedBrowserFraction(float InFraction);
	void SetSavedPreviewFraction(float InFraction);
	int32 GetMainSplitterSlotCount() const;

	/** 0 = 2D, 1 = 3D, 2 = Custom UMG */
	int32 GetActivePreviewModeIndex() const { return ActivePreviewModeIndex; }
	void SetActivePreviewModeIndex(int32 NewModeIndex);
	bool HasAnyPreviewItems() const;

	void ScheduleDebouncedValidation();

private:
	TSharedRef<SWidget> BuildAssetHeaderWidget();
	TSharedRef<SWidget> BuildToolbarBarWidget();
	TSharedRef<SWidget> BuildViewDropdownMenu();
	TSharedRef<SWidget> BuildTabButtonWidget(int32 TabIndex, const FText& Label, TAttribute<FText> OptionalCountText = TAttribute<FText>());

	void RebuildWorkspace();
	void RebuildToolbar();
	void RebuildValidationBanner();
	void RebuildPreviewModeSwitcher();
	void RebuildMainSplitterSlots(bool bForceRebuild = false);
	void CancelValidationDebounce();
	void RefreshAllPreviewAndCustomControls();
	void SyncPreviewPanelVisibility();
	void BeginPreviewSyncBatch(bool bDoResetUserModeOverride);
	void EndPreviewSyncBatch();
	void FinalizePreviewSyncAndToolbar();

	void HandleToggleBrowser();
	void HandleTogglePreview();
	void HandleToggleFullOverride();
	void HandleRevalidate();
	void HandleSaveStyle();
	FReply HandleSaveAssetClicked();
	FReply HandleStatusPillClicked();
	FReply HandleBrowserToggleClicked();
	FReply HandlePreviewToggleClicked();
	FReply HandleTabButtonClicked(int32 TabIndex);
	FReply HandlePreviewModeButtonClicked(int32 ModeIndex);

	bool IsTargetAssetDirty() const;
	float GetWindowDPIScale() const;
	FText GetAssetDisplayNameText() const;
	FText GetTargetClassNameText() const;
	FText GetViewDropdownLabelText() const;
	FText GetStatusPillText() const;
	FSlateColor GetStatusPillTextColor() const;
	const FSlateBrush* GetStatusPillBrush() const;
	EVisibility GetAssetOnlyVisibility() const;
	EVisibility GetDirtyPillVisibility() const;
	EVisibility GetPreviewToggleVisibility() const;
	EVisibility GetPanelsTrackVisibility() const;
	EVisibility GetPreviewModeSwitcherVisibility() const;
	EVisibility GetValidationBannerVisibility() const;

	void HandleTargetChanging();
	void HandleTargetChanged(UObject* NewTarget);
	void HandleSelectionChanging();
	void HandleSelectionChangedCompleted();
	void HandleLayoutChanged();
	void HandleValidationUpdated(const FFancyValidationSummary& Summary);
	void HandleThemeChanged(const FFancyThemeData& NewTheme);
	void HandleDataEdited();
	void HandlePreviewItemsUpdated();
	void HandleStyleFilesChanged(const FFancyStyleFileChangeBatch& ChangeBatch);
	void HandleExternalObjectPropertyChanged(UObject* InObject, FPropertyChangedEvent& InPropertyChangedEvent);
	void HandleAllDetailsFinishedChangingProperties(const FPropertyChangedEvent& PropertyChangedEvent);

	// ======================================== PROPERTIES ========================================
private:
	TSharedPtr<FFancyDetailsContext> Context;
	TSharedPtr<FFancyUIThemeBrushes> ThemeBrushes;

	TSharedPtr<SBox> ToolbarHost;
	TSharedPtr<SBox> ValidationBannerHost;
	TSharedPtr<SSplitter> MainSplitter;
	TSharedPtr<SWidget> CenterMainCard;
	TSharedPtr<SWidget> PreviewDrawerCard;
	TSharedPtr<SWidgetSwitcher> WorkspaceSwitcher;
	TSharedPtr<SBox> FullCustomHost;
	TSharedPtr<SWidget> FullCustomWidget;
	TSharedPtr<IFancyPreviewPanelControl> FullCustomControl;
	TSharedPtr<SHorizontalBox> TabBarBox;
	TSharedPtr<SWidgetSwitcher> ContentSwitcher;

	TSharedPtr<SFancyAssetBrowserPanel> AssetBrowserPanel;
	TSharedPtr<SBox> PreviewModeSwitcherHost;
	TSharedPtr<SWidgetSwitcher> PreviewContentSwitcher;
	TSharedPtr<SWidget> Preview2DWidget;
	TSharedPtr<IFancyPreviewPanelControl> Preview2DControl;
	TSharedPtr<SWidget> Preview3DWidget;
	TSharedPtr<IFancyPreviewPanelControl> Preview3DControl;
	TSharedPtr<SWidget> PreviewUMGWidget;
	TSharedPtr<IFancyPreviewPanelControl> PreviewUMGControl;
	TSharedPtr<IDetailsView> AllDetailsView;
	TArray<TSharedPtr<SWidget>> CategoryPanels;
	TArray<TSharedPtr<SWidget>> MasterDetailPanels;
	TArray<TSharedPtr<SWidget>> ExtraTabPanels;
	TArray<TSharedPtr<IFancyPreviewPanelControl>> ExtraTabControls;
	TArray<FName> BuiltTabKeys;
	TWeakObjectPtr<UObject> LastBuiltTargetObject;

	int32 ActiveTabIndex = 0;
	int32 ActivePreviewModeIndex = 0;
	int32 PreviewSyncSuppressDepth = 0;
	float SavedBrowserFraction = 0.19f;
	float SavedPreviewFraction = 0.27f;
	bool bLastSplitterHasBrowser = false;
	bool bLastSplitterHasPreview = false;
	bool bHasBuiltSplitterOnce = false;

	bool bBrowserExpanded = false;
	bool bPreviewExpanded = true;
	bool bHasUserPreviewOverride = false;
	bool bUserPreviewExpanded = true;
	bool bHasUserPreviewModeOverride = false;
	bool bLastHasPreviewItems = false;
	bool bFullOverrideActive = false;
	bool bHasUserFullOverrideChoice = false;
	bool bUserFullOverrideChoice = true;

	FTSTicker::FDelegateHandle ValidationTickerHandle;
	FDelegateHandle TargetChangingHandle;
	FDelegateHandle TargetChangedHandle;
	FDelegateHandle SelectionChangingHandle;
	FDelegateHandle SelectionChangedCompletedHandle;
	FDelegateHandle LayoutChangedHandle;
	FDelegateHandle ValidationUpdatedHandle;
	FDelegateHandle ThemeChangedHandle;
	FDelegateHandle DataEditedHandle;
	FDelegateHandle Preview2DItemsUpdatedHandle;
	FDelegateHandle Preview3DItemsUpdatedHandle;
	FDelegateHandle PreviewUMGItemsUpdatedHandle;
	FDelegateHandle StyleFilesChangedHandle;
	FDelegateHandle ExternalPropertyChangedHandle;
};

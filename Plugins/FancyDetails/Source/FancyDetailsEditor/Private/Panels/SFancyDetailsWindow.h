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
class SWidget;
class SWidgetSwitcher;
struct FFancyStyleFileChangeBatch;

/**
 * 단일 UObject(또는 Data-Only Blueprint CDO)를 대상으로 UToolMenus("FancyDetails.Toolbar") 상단 툴바,
 * IsDataValid 디바운스 배너, 좌측 동일 클래스 에셋 브라우저,
 * [All] + 자동 카테고리 탭 + Master-Detail 컨테이너 탭을 호스팅하는 창 위젯.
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

	/** 0 = 2D, 1 = 3D, 2 = Custom UMG */
	int32 GetActivePreviewModeIndex() const { return ActivePreviewModeIndex; }
	void SetActivePreviewModeIndex(int32 NewModeIndex);
	bool HasAnyPreviewItems() const;

	void ScheduleDebouncedValidation();

private:
	void RebuildWorkspace();
	void RebuildToolbar();
	void RebuildValidationBanner();
	void RebuildPreviewModeSwitcher();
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
	FReply HandleTabButtonClicked(int32 TabIndex);
	FReply HandlePreviewModeButtonClicked(int32 ModeIndex);

	FSlateColor GetShellBackgroundColor() const;
	FSlateColor GetTabButtonColor(int32 TabIndex) const;
	FSlateColor GetPreviewModeButtonColor(int32 ModeIndex) const;
	EVisibility GetBrowserDrawerVisibility() const;
	EVisibility GetPreviewDrawerVisibility() const;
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

	TSharedPtr<SBox> ToolbarHost;
	TSharedPtr<SBox> ValidationBannerHost;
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

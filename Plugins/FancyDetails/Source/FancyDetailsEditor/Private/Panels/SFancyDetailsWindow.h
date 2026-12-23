#pragma once

#include "Containers/Ticker.h"
#include "CoreMinimal.h"
#include "Core/FancyDetailsContext.h"
#include "Core/FancyLayoutModel.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"

class IDetailsView;
class SBox;
class SFancyAssetBrowserPanel;
class SFancyCategoryDetailsPanel;
class SFancyMasterDetailPanel;
class SHorizontalBox;
class SWidgetSwitcher;

/**
 * 단일 UObject(또는 Data-Only Blueprint CDO)를 대상으로 상단 액션 바(테마·밀도·CallInEditor·StyleSheet),
 * IsDataValid 디바운스 배너, 좌측 동일 클래스 에셋 브라우저,
 * [All] + 자동 카테고리 탭 + Master-Detail 컨테이너 탭을 호스팅하는 창 위젯.
 */
class SFancyDetailsWindow : public SCompoundWidget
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

	TSharedRef<FFancyDetailsContext> GetContext() const { return Context.ToSharedRef(); }
	const FFancyLayoutModel& GetLayoutModel() const { return Context->GetLayoutModel(); }

	int32 GetActiveTabIndex() const { return ActiveTabIndex; }
	void SetActiveTabIndex(int32 NewTabIndex);

	int32 GetCategoryPanelCount() const { return CategoryPanels.Num(); }
	int32 GetMasterDetailPanelCount() const { return MasterDetailPanels.Num(); }
	TSharedPtr<SFancyMasterDetailPanel> GetMasterDetailPanel(int32 ContainerIndex) const;
	TSharedPtr<SFancyAssetBrowserPanel> GetAssetBrowserPanel() const { return AssetBrowserPanel; }

	bool IsBrowserVisible() const;
	void SetBrowserExpanded(bool bDoExpand);

	void ScheduleDebouncedValidation();

private:
	void RebuildWorkspace();
	void RebuildActionBar();
	void RebuildValidationBanner();
	void CancelValidationDebounce();

	TSharedRef<SWidget> BuildThemeMenuContent();
	FText GetCurrentThemeLabel() const;
	FText GetDensityToggleLabel() const;

	FReply HandleToggleBrowserClicked();
	FReply HandleToggleDensityClicked();
	FReply HandleRevalidateClicked();
	FReply HandleSaveStyleClicked();
	FReply HandleActionFunctionClicked(FName FunctionName);
	FReply HandleTabButtonClicked(int32 TabIndex);

	FSlateColor GetShellBackgroundColor() const;
	FSlateColor GetTabButtonColor(int32 TabIndex) const;
	EVisibility GetBrowserToggleVisibility() const;
	EVisibility GetBrowserDrawerVisibility() const;
	EVisibility GetValidationBannerVisibility() const;

	void HandleLayoutChanged();
	void HandleValidationUpdated(const FFancyValidationSummary& Summary);
	void HandleDataEdited();
	void HandleAllDetailsFinishedChangingProperties(const FPropertyChangedEvent& PropertyChangedEvent);

	// ======================================== PROPERTIES ========================================
private:
	TSharedPtr<FFancyDetailsContext> Context;

	TSharedPtr<SHorizontalBox> ActionFunctionBox;
	TSharedPtr<SBox> ValidationBannerHost;
	TSharedPtr<SHorizontalBox> TabBarBox;
	TSharedPtr<SWidgetSwitcher> ContentSwitcher;

	TSharedPtr<SFancyAssetBrowserPanel> AssetBrowserPanel;
	TSharedPtr<IDetailsView> AllDetailsView;
	TArray<TSharedPtr<SFancyCategoryDetailsPanel>> CategoryPanels;
	TArray<TSharedPtr<SFancyMasterDetailPanel>> MasterDetailPanels;

	int32 ActiveTabIndex = 0;
	bool bBrowserExpanded = false;

	FTSTicker::FDelegateHandle ValidationTickerHandle;
	FDelegateHandle LayoutChangedHandle;
	FDelegateHandle ValidationUpdatedHandle;
};

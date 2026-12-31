#pragma once

#include "AssetRegistry/AssetData.h"
#include "CoreMinimal.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"

class FFancyDetailsContext;
class ITableRow;
class SSearchBox;
class STableViewBase;
struct FFancyThemeData;
struct FFancyUIThemeBrushes;
template<typename ItemType> class SListView;

struct FFancyAssetBrowserEntry
{
	FAssetData AssetData;
	FString AssetName;
	FString DisplayName;
	bool bIsDirty = false;
};

/**
 * 동일 UClass 에셋 목록을 AssetRegistry로 자동 스캔해 클릭만으로 대상을 전환하는 좌측 Drawer.
 * UObject* 일반화 원칙에 따라 대상이 에셋(IsAsset())일 때만 활성화된다.
 */
class SFancyAssetBrowserPanel : public SCompoundWidget
{
	// ========================================= FUNCTIONS ========================================
public:
	SLATE_BEGIN_ARGS(SFancyAssetBrowserPanel) {}
		SLATE_ARGUMENT(TSharedPtr<FFancyDetailsContext>, Context)
		SLATE_ARGUMENT(TSharedPtr<FFancyUIThemeBrushes>, ThemeBrushes)
	SLATE_END_ARGS()

	virtual ~SFancyAssetBrowserPanel() override;

	void Construct(const FArguments& InArgs);

	void RefreshAssetList();
	void SetSearchFilterText(const FString& InFilter);
	void SetDirtyOnlyFilter(bool bDoFilterDirtyOnly);

	int32 GetTotalAssetCount() const { return AllEntries.Num(); }
	int32 GetFilteredAssetCount() const { return FilteredEntries.Num(); }

private:
	void ApplyFilters();
	void HandleTargetChanged(UObject* NewTarget);
	void HandleDataEdited();
	void HandleThemeChanged(const FFancyThemeData& NewTheme);
	void HandleSearchTextChanged(const FText& NewText);
	FReply HandleDirtyToggleClicked();
	TSharedRef<ITableRow> HandleGenerateRow(TSharedPtr<FFancyAssetBrowserEntry> Item, const TSharedRef<STableViewBase>& OwnerTable);
	void HandleSelectionChanged(TSharedPtr<FFancyAssetBrowserEntry> NewSelection, ESelectInfo::Type SelectInfo);

	bool IsEntrySelected(TSharedPtr<FFancyAssetBrowserEntry> Item) const;
	FText GetCountChipText() const;
	FText GetClassLabelText() const;
	FSlateColor GetRowTextColor(TSharedPtr<FFancyAssetBrowserEntry> Item) const;

	// ======================================== PROPERTIES ========================================
private:
	TSharedPtr<FFancyDetailsContext> Context;
	TSharedPtr<FFancyUIThemeBrushes> ThemeBrushes;
	bool bOwnsThemeBrushes = false;

	TSharedPtr<SSearchBox> SearchBox;
	TSharedPtr<SListView<TSharedPtr<FFancyAssetBrowserEntry>>> AssetListView;

	TArray<TSharedPtr<FFancyAssetBrowserEntry>> AllEntries;
	TArray<TSharedPtr<FFancyAssetBrowserEntry>> FilteredEntries;

	FString SearchFilterText;
	bool bDirtyOnly = false;
	bool bIsSyncingSelection = false;

	FDelegateHandle TargetChangedHandle;
	FDelegateHandle DataEditedHandle;
	FDelegateHandle ThemeChangedHandle;
};

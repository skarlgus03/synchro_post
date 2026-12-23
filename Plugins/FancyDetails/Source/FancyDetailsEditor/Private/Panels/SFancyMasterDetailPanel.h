#pragma once

#include "CoreMinimal.h"
#include "Core/FancyLayoutModel.h"
#include "EditorUndoClient.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"

class FFancyDetailsContext;
class IDetailsView;
class IPropertyHandle;
class ITableRow;
class SSearchBox;
class STableViewBase;
struct FFancyThemeData;
template<typename ItemType> class SListView;

struct FFancyMasterListItem
{
	int32 ElementIndex = INDEX_NONE;
	FString DisplayLabel;
};

/**
 * 단일 TArray / TMap 컨테이너를 좌측 Master 리스트 + 우측 네이티브 IDetailsView로 분할해 편집하는 패널.
 * - 우측 패널: UObject 루트 IDetailsView + RegisterInstancedCustomPropertyLayout으로 선택 항목 평탄화.
 * - TArray는 IPropertyHandleArray 기본 API를, TMap 복제는 FScopedTransaction + 키 타입별 유일 키 생성으로 직접 구현.
 */
class SFancyMasterDetailPanel : public SCompoundWidget, public FEditorUndoClient
{
	// ========================================== EVENTS ==========================================
public:
	FSimpleDelegate OnDataEditedEvent;

	// ========================================= FUNCTIONS ========================================
public:
	SLATE_BEGIN_ARGS(SFancyMasterDetailPanel)
		: _TargetObject(nullptr)
	{}
		SLATE_ARGUMENT(UObject*, TargetObject)
		SLATE_ARGUMENT(FFancyContainerSpec, ContainerSpec)
		SLATE_ARGUMENT(TSharedPtr<FFancyDetailsContext>, Context)
	SLATE_END_ARGS()

	virtual ~SFancyMasterDetailPanel() override;

	void Construct(const FArguments& InArgs);

	//~ FEditorUndoClient interface
	virtual void PostUndo(bool bSuccess) override;
	virtual void PostRedo(bool bSuccess) override;
	//~ End of FEditorUndoClient interface

	int32 GetElementCount() const;
	int32 GetSelectedIndex() const { return SelectedIndex; }
	void SelectIndex(int32 NewIndex);

	TSharedPtr<IPropertyHandle> GetContainerHandle() const { return CachedContainerHandle; }
	TSharedPtr<IPropertyHandle> GetSelectedElementHandle() const;

	bool AddElement();
	bool DuplicateSelectedElement();
	bool DeleteSelectedElement();
	bool MoveSelectedElement(int32 Delta);

	FString GetDisplayLabelForIndex(int32 Index) const;
	void SetSearchFilterText(const FString& InFilter);
	int32 GetFilteredItemCount() const { return FilteredItems.Num(); }

	void RefreshFromObject();
	void HandleContainerHandleResolved(const TSharedPtr<IPropertyHandle>& InContainerHandle);

	FLinearColor GetCategoryHeaderTintColor() const;

private:
	void BindObjectDetailsView();
	void RebuildMasterList();
	FString BuildDisplayLabel(const TSharedPtr<IPropertyHandle>& ElementHandle, int32 Index) const;
	void UpdateSelectionInListView();
	bool DuplicateSelectedMapElement();

	TSharedRef<ITableRow> HandleGenerateMasterRow(TSharedPtr<FFancyMasterListItem> Item, const TSharedRef<STableViewBase>& OwnerTable);
	void HandleMasterSelectionChanged(TSharedPtr<FFancyMasterListItem> NewSelection, ESelectInfo::Type SelectInfo);
	void HandleSearchTextChanged(const FText& NewText);
	void HandleFinishedChangingProperties(const FPropertyChangedEvent& PropertyChangedEvent);
	void HandleExternalObjectPropertyChanged(UObject* InObject, FPropertyChangedEvent& InPropertyChangedEvent);
	void HandleThemeChanged(const FFancyThemeData& NewTheme);

	FSlateColor GetPanelBackgroundColor() const;
	FSlateColor GetRowTextColor() const;

	FReply HandleAddClicked();
	FReply HandleDuplicateClicked();
	FReply HandleDeleteClicked();
	FReply HandleMoveUpClicked();
	FReply HandleMoveDownClicked();

	bool CanDuplicateSelected() const;
	bool CanDeleteSelected() const;
	bool CanMoveSelected(int32 Delta) const;

	// ======================================== PROPERTIES ========================================
private:
	TWeakObjectPtr<UObject> TargetObject;
	FFancyContainerSpec ContainerSpec;
	TSharedPtr<FFancyDetailsContext> Context;

	TSharedPtr<IDetailsView> DetailView;
	TSharedPtr<SSearchBox> SearchBox;
	TSharedPtr<SListView<TSharedPtr<FFancyMasterListItem>>> MasterListView;

	TSharedPtr<IPropertyHandle> CachedContainerHandle;
	TArray<TSharedPtr<FFancyMasterListItem>> AllItems;
	TArray<TSharedPtr<FFancyMasterListItem>> FilteredItems;

	FString SearchFilterText;
	int32 SelectedIndex = INDEX_NONE;

	bool bIsSyncingSelection = false;
	bool bIsRefreshingDetails = false;

	FDelegateHandle ExternalPropertyChangedHandle;
	FDelegateHandle ThemeChangedHandle;
};

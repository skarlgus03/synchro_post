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
 * - 읽기 전용(CPF_EditConst / !IsEditable) 및 크기 고정(CPF_EditFixedSize) 컨테이너 보호.
 * - v0.1에서는 TArray 네이티브 DuplicateItem만 지원하며 TMap 복제는 안전성 확보 전까지 비활성화.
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
	void SetTabActive(bool bInIsActive);
	bool IsTabActive() const { return bIsActiveTab; }
	void NotifyActiveSelection(bool bForceNotify = true);

	FLinearColor GetCategoryHeaderTintColor() const;

	bool CanAddElement() const;
	bool CanDuplicateSelected() const;
	bool CanDeleteSelected() const;
	bool CanMoveSelected(int32 Delta) const;

private:
	UObject* GetTargetObject() const;
	bool IsContainerEditable() const;
	bool IsContainerSizeFixed() const;

	void BindObjectDetailsView();
	void RebuildMasterList();
	FString BuildDisplayLabel(const TSharedPtr<IPropertyHandle>& ElementHandle, int32 Index) const;
	void UpdateSelectionInListView();
	void NotifySelectionToContext(bool bForceNotify);
	void NotifyDataEdited();

	TSharedRef<ITableRow> HandleGenerateMasterRow(TSharedPtr<FFancyMasterListItem> Item, const TSharedRef<STableViewBase>& OwnerTable);
	void HandleMasterSelectionChanged(TSharedPtr<FFancyMasterListItem> NewSelection, ESelectInfo::Type SelectInfo);
	void HandleSearchTextChanged(const FText& NewText);
	void HandleFinishedChangingProperties(const FPropertyChangedEvent& PropertyChangedEvent);
	void HandleExternalObjectPropertyChanged(UObject* InObject, FPropertyChangedEvent& InPropertyChangedEvent);
	void HandleThemeChanged(const FFancyThemeData& NewTheme);
	void HandleContextDataEdited();

	FSlateColor GetPanelBackgroundColor() const;
	FSlateColor GetRowTextColor() const;
	FText GetDuplicateButtonToolTip() const;

	FReply HandleAddClicked();
	FReply HandleDuplicateClicked();
	FReply HandleDeleteClicked();
	FReply HandleMoveUpClicked();
	FReply HandleMoveDownClicked();

	// ======================================== PROPERTIES ========================================
private:
	/** Context 없이 단독 생성된 테스트 전용 폴백 참조. 일반 경로에서는 Context->GetTargetObject()만 읽는다. */
	TWeakObjectPtr<UObject> StandaloneTargetObject;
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
	bool bIsNotifyingDataEdited = false;
	/** 현재 사용자가 보고 있는 활성 탭인지 여부. 비활성 탭은 선택 이벤트를 컨텍스트에 덮어쓰지 않는다. */
	bool bIsActiveTab = false;

	FLinearColor LastAppliedTint = FLinearColor::Transparent;
	FDelegateHandle ExternalPropertyChangedHandle;
	FDelegateHandle ThemeChangedHandle;
	FDelegateHandle ContextDataEditedHandle;
};

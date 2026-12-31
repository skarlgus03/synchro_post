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
class SBox;
class SSearchBox;
class STableViewBase;
class SWidgetSwitcher;
enum class EItemDropZone;
struct FFancyThemeData;
struct FFancyUIThemeBrushes;
template<typename ItemType> class SListView;

struct FFancyMasterListItem
{
	int32 ElementIndex = INDEX_NONE;
	/** 기존 API·테스트 호환용 통합 라벨 ("[N] Title"). */
	FString DisplayLabel;
	/** 2줄 커스텀 행의 주 제목. */
	FString PrimaryTitle;
	/** 2줄 커스텀 행의 보조 요약 (클래스명·주요 파라미터 등). */
	FString Subtitle;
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
		SLATE_ARGUMENT(TSharedPtr<FFancyUIThemeBrushes>, ThemeBrushes)
	SLATE_END_ARGS()

	virtual ~SFancyMasterDetailPanel() override;

	void Construct(const FArguments& InArgs);

	//~ SWidget interface
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;
	//~ End of SWidget interface

	/** 상위 창에서 활성 Master-Detail 탭으로 단축키(Delete/Ctrl+D/Alt+Up/Down)를 포워딩할 때 호출한다. */
	bool HandleShortcutKey(const FKeyEvent& InKeyEvent);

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
	/** TArray 항목을 SourceIndex에서 최종 위치 TargetIndex로 이동한다(드래그 앤 드롭 재정렬용). */
	bool MoveElementToIndex(int32 SourceIndex, int32 TargetIndex);

	/** 현재 선택된 Instanced UObject* 항목이 전용 IDetailsView로 직접 언래핑되어 표시 중인지 반환한다. */
	bool IsUsingInstancedObjectView() const { return bShowingInstancedObjectView; }
	UObject* GetBoundInstancedObject() const { return LastBoundInstancedObject.Get(); }

	FString GetDisplayLabelForIndex(int32 Index) const;
	void SetSearchFilterText(const FString& InFilter);
	int32 GetFilteredItemCount() const { return FilteredItems.Num(); }

	void RefreshFromObject();
	void HandleContainerHandleResolved(const TSharedPtr<IPropertyHandle>& InContainerHandle);
	void SetTabActive(bool bInIsActive);
	bool IsTabActive() const { return bIsActiveTab; }
	void NotifyActiveSelection(bool bForceNotify = true);

	FLinearColor GetCategoryHeaderTintColor() const;
	TSharedPtr<FFancyUIThemeBrushes> GetThemeBrushes() const { return ThemeBrushes; }

	bool CanAddElement() const;
	bool CanDuplicateSelected() const;
	bool CanDeleteSelected() const;
	bool CanMoveSelected(int32 Delta) const;
	bool CanReorderElements() const;

private:
	UObject* GetTargetObject() const;
	bool IsContainerEditable() const;
	bool IsContainerSizeFixed() const;

	void BindObjectDetailsView();
	void SyncInstancedObjectDetailView(bool bForceRefresh = false);
	void RebuildMasterList();
	void BuildEntryDisplayTexts(const TSharedPtr<IPropertyHandle>& ElementHandle, int32 Index, FString& OutPrimaryTitle, FString& OutSubtitle) const;
	void UpdateSelectionInListView();
	void NotifySelectionToContext(bool bForceNotify);
	void NotifyDataEdited();

	TSharedRef<ITableRow> HandleGenerateMasterRow(TSharedPtr<FFancyMasterListItem> Item, const TSharedRef<STableViewBase>& OwnerTable);
	void HandleMasterSelectionChanged(TSharedPtr<FFancyMasterListItem> NewSelection, ESelectInfo::Type SelectInfo);
	void HandleSearchTextChanged(const FText& NewText);
	void HandleFinishedChangingProperties(const FPropertyChangedEvent& PropertyChangedEvent);
	void HandleInstancedObjectFinishedChangingProperties(const FPropertyChangedEvent& PropertyChangedEvent);
	void HandleExternalObjectPropertyChanged(UObject* InObject, FPropertyChangedEvent& InPropertyChangedEvent);
	void HandleThemeChanged(const FFancyThemeData& NewTheme);
	void HandleContextDataEdited();

	FReply HandleRowDragDetected(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent, int32 RowIndex);
	TOptional<EItemDropZone> HandleRowCanAcceptDrop(const FDragDropEvent& DragDropEvent, EItemDropZone DropZone, TSharedPtr<FFancyMasterListItem> TargetItem);
	FReply HandleRowAcceptDrop(const FDragDropEvent& DragDropEvent, EItemDropZone DropZone, TSharedPtr<FFancyMasterListItem> TargetItem);
	int32 ComputeDropTargetIndex(int32 SourceIndex, int32 TargetIndex, EItemDropZone DropZone) const;

	FText GetDuplicateButtonToolTip() const;
	FText GetCountChipText() const;
	FText GetSelectedHeaderIndexText() const;
	FText GetSelectedHeaderTitleText() const;
	FText GetSelectedHeaderSubtitleText() const;
	EVisibility GetSelectedHeaderSubtitleVisibility() const;
	EVisibility GetInstancedClassPickerVisibility() const;
	EVisibility GetEmptyStateVisibility() const;
	EVisibility GetListVisibility() const;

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
	TSharedPtr<FFancyUIThemeBrushes> ThemeBrushes;
	bool bOwnsThemeBrushes = false;

	TSharedPtr<IDetailsView> DetailView;
	/** Instanced UObject* TArray 선택 항목의 카테고리를 최상위 카드로 바로 펼쳐 편집하는 전용 IDetailsView. */
	TSharedPtr<IDetailsView> InstancedObjectDetailView;
	TSharedPtr<SWidgetSwitcher> DetailAreaSwitcher;
	TSharedPtr<SBox> InstancedClassPickerHost;
	TSharedPtr<SSearchBox> SearchBox;
	TSharedPtr<SListView<TSharedPtr<FFancyMasterListItem>>> MasterListView;

	TSharedPtr<IPropertyHandle> CachedContainerHandle;
	TWeakObjectPtr<UObject> LastBoundInstancedObject;
	TSharedPtr<IPropertyHandle> LastClassPickerElementHandle;
	TSet<TWeakObjectPtr<UClass>> RegisteredInstancedClasses;
	TArray<TSharedPtr<FFancyMasterListItem>> AllItems;
	TArray<TSharedPtr<FFancyMasterListItem>> FilteredItems;

	FString SearchFilterText;
	int32 SelectedIndex = INDEX_NONE;

	bool bIsSyncingSelection = false;
	bool bIsRefreshingDetails = false;
	bool bIsSyncingInstancedView = false;
	bool bShowingInstancedObjectView = false;
	bool bIsNotifyingDataEdited = false;
	/** 현재 사용자가 보고 있는 활성 탭인지 여부. 비활성 탭은 선택 이벤트를 컨텍스트에 덮어쓰지 않는다. */
	bool bIsActiveTab = false;

	FLinearColor LastAppliedTint = FLinearColor::Transparent;
	FDelegateHandle ExternalPropertyChangedHandle;
	FDelegateHandle ThemeChangedHandle;
	FDelegateHandle ContextDataEditedHandle;
};

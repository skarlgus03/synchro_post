#include "Panels/SFancyMasterDetailPanel.h"

#include "Core/FancyDetailsContext.h"
#include "Core/FancyTheme.h"
#include "DetailCategoryBuilder.h"
#include "DetailLayoutBuilder.h"
#include "DetailWidgetRow.h"
#include "DetailsViewStyleKey.h"
#include "Editor.h"
#include "IDetailCustomization.h"
#include "IDetailsView.h"
#include "Modules/ModuleManager.h"
#include "PropertyEditorModule.h"
#include "PropertyHandle.h"
#include "Styling/AppStyle.h"
#include "UObject/UObjectGlobals.h"
#include "UObject/UnrealType.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SSearchBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SSplitter.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Views/SListView.h"
#include "Widgets/Views/STableRow.h"

#define LOCTEXT_NAMESPACE "SFancyMasterDetailPanel"

namespace SFancyMasterDetailPanelPrivate
{
	TSharedPtr<IPropertyHandle> ResolveContainerHandle(IDetailLayoutBuilder& DetailBuilder, const UClass* TargetClass, const FFancyPropertyChain& Chain)
	{
		if (Chain.IsValid() == false)
		{
			return nullptr;
		}

		// 상속된 프로퍼티(C++ 서브클래스 DA, BP 파생 DA, Data-Only BP CDO)는
		// PropertyMap에 실제 선언 클래스(OwnerStruct) 키로 등록되므로 ClassOutermost를 명시한다 (DetailLayoutBuilderImpl.cpp:746).
		const UStruct* OwnerStruct = nullptr;
		if (TargetClass != nullptr)
		{
			if (const FProperty* RootProp = TargetClass->FindPropertyByName(Chain.SegmentNames[0]))
			{
				OwnerStruct = RootProp->GetOwnerStruct();
			}
		}

		TSharedPtr<IPropertyHandle> CurrentHandle = DetailBuilder.GetProperty(Chain.SegmentNames[0], OwnerStruct);
		if (CurrentHandle.IsValid() == false || CurrentHandle->IsValidHandle() == false)
		{
			CurrentHandle = DetailBuilder.GetProperty(Chain.SegmentNames[0]);
		}

		if (CurrentHandle.IsValid() && CurrentHandle->IsValidHandle())
		{
			for (int32 SegmentIndex = 1; SegmentIndex < Chain.SegmentNames.Num(); ++SegmentIndex)
			{
				CurrentHandle = CurrentHandle->GetChildHandle(Chain.SegmentNames[SegmentIndex]);
				if (CurrentHandle.IsValid() == false || CurrentHandle->IsValidHandle() == false)
				{
					CurrentHandle.Reset();
					break;
				}
			}
		}
		else
		{
			CurrentHandle.Reset();
		}

		if (CurrentHandle.IsValid() == false)
		{
			TSharedPtr<IPropertyHandle> FallbackHandle = DetailBuilder.GetProperty(FName(*Chain.ToPathString()), OwnerStruct);
			if (FallbackHandle.IsValid() && FallbackHandle->IsValidHandle())
			{
				CurrentHandle = FallbackHandle;
			}
		}

		return CurrentHandle;
	}

	uint32 GetHandleElementCount(const TSharedPtr<IPropertyHandle>& ContainerHandle, EFancyContainerKind Kind)
	{
		if (ContainerHandle.IsValid() == false || ContainerHandle->IsValidHandle() == false)
		{
			return 0;
		}

		uint32 NumElements = 0;
		if (Kind == EFancyContainerKind::Array)
		{
			TSharedPtr<IPropertyHandleArray> ArrayHandle = ContainerHandle->AsArray();
			if (ArrayHandle.IsValid())
			{
				ArrayHandle->GetNumElements(NumElements);
			}
		}
		else if (Kind == EFancyContainerKind::Map)
		{
			TSharedPtr<IPropertyHandleMap> MapHandle = ContainerHandle->AsMap();
			if (MapHandle.IsValid())
			{
				MapHandle->GetNumElements(NumElements);
			}
		}
		return NumElements;
	}

	TSharedPtr<IPropertyHandle> GetHandleElementAt(const TSharedPtr<IPropertyHandle>& ContainerHandle, EFancyContainerKind Kind, int32 Index)
	{
		if (Index < 0)
		{
			return nullptr;
		}

		const uint32 NumElements = GetHandleElementCount(ContainerHandle, Kind);
		if (static_cast<uint32>(Index) >= NumElements)
		{
			return nullptr;
		}

		if (Kind == EFancyContainerKind::Array)
		{
			TSharedPtr<IPropertyHandleArray> ArrayHandle = ContainerHandle->AsArray();
			if (ArrayHandle.IsValid())
			{
				return ArrayHandle->GetElement(Index);
			}
		}
		else if (Kind == EFancyContainerKind::Map)
		{
			TSharedPtr<IPropertyHandleMap> MapHandle = ContainerHandle->AsMap();
			if (MapHandle.IsValid())
			{
				return MapHandle->GetElement(Index);
			}
		}
		return nullptr;
	}

	FString ReadHandleDisplayString(const TSharedPtr<IPropertyHandle>& PropertyHandle)
	{
		if (PropertyHandle.IsValid() == false || PropertyHandle->IsValidHandle() == false)
		{
			return FString();
		}

		FString FormattedValue;
		if (PropertyHandle->GetValueAsDisplayString(FormattedValue) == FPropertyAccess::Success && FormattedValue.IsEmpty() == false)
		{
			return FormattedValue;
		}

		if (PropertyHandle->GetValueAsFormattedString(FormattedValue) == FPropertyAccess::Success && FormattedValue.IsEmpty() == false)
		{
			return FormattedValue;
		}

		return FString();
	}

	class FFancySingleElementDetailCustomization : public IDetailCustomization
	{
	public:
		FFancySingleElementDetailCustomization(TWeakPtr<SFancyMasterDetailPanel> InOwnerPanel, const FFancyContainerSpec& InContainerSpec)
			: OwnerPanelWeak(InOwnerPanel)
			, ContainerSpec(InContainerSpec)
		{
		}

		virtual void CustomizeDetails(IDetailLayoutBuilder& DetailBuilder) override
		{
			TArray<FName> ExistingCategories;
			DetailBuilder.GetCategoryNames(ExistingCategories);
			for (const FName CategoryName : ExistingCategories)
			{
				DetailBuilder.HideCategory(CategoryName);
			}

			const UClass* TargetClass = nullptr;
			TArray<TWeakObjectPtr<UObject>> CustomizedObjects;
			DetailBuilder.GetObjectsBeingCustomized(CustomizedObjects);
			if (CustomizedObjects.Num() > 0 && CustomizedObjects[0].IsValid())
			{
				TargetClass = CustomizedObjects[0]->GetClass();
			}

			TSharedPtr<IPropertyHandle> ContainerHandle = ResolveContainerHandle(DetailBuilder, TargetClass, ContainerSpec.PropertyChain);
			TSharedPtr<SFancyMasterDetailPanel> OwnerPanel = OwnerPanelWeak.Pin();
			if (OwnerPanel.IsValid())
			{
				OwnerPanel->HandleContainerHandleResolved(ContainerHandle);
			}

			const int32 TargetIndex = OwnerPanel.IsValid() ? OwnerPanel->GetSelectedIndex() : INDEX_NONE;
			TSharedPtr<IPropertyHandle> ElementHandle = GetHandleElementAt(ContainerHandle, ContainerSpec.Kind, TargetIndex);

			const FText CategoryDisplayName = FText::Format(
				LOCTEXT("SelectedEntryCategoryFmt", "{0} [{1}]"),
				ContainerSpec.DisplayName,
				TargetIndex >= 0 ? FText::AsNumber(TargetIndex) : LOCTEXT("NoSelection", "None"));

			IDetailCategoryBuilder& EntryCategory = DetailBuilder.EditCategory(
				FName(TEXT("FancySelectedEntry")),
				CategoryDisplayName,
				ECategoryPriority::Important);

			if (OwnerPanel.IsValid())
			{
				EntryCategory.SetColor(OwnerPanel->GetCategoryHeaderTintColor());
			}

			if (ElementHandle.IsValid() == false || ElementHandle->IsValidHandle() == false)
			{
				EntryCategory.AddCustomRow(LOCTEXT("EmptySelectionFilter", "No Selection"))
					.WholeRowContent()
					[
						SNew(STextBlock)
						.Text(LOCTEXT("EmptySelectionMsg", "Select an item on the left or click [+ Add] to create one."))
						.ColorAndOpacity(FSlateColor::UseSubduedForeground())
					];
				return;
			}

			if (ContainerSpec.Kind == EFancyContainerKind::Map)
			{
				TSharedPtr<IPropertyHandle> KeyHandle = ElementHandle->GetKeyHandle();
				if (KeyHandle.IsValid() && KeyHandle->IsValidHandle())
				{
					EntryCategory.AddProperty(KeyHandle)
						.DisplayName(LOCTEXT("MapKeyDisplayName", "Key"));
				}
			}

			if (ContainerSpec.bValueIsStruct && ElementHandle->IsCustomized() == false)
			{
				uint32 NumChildren = 0;
				if (ElementHandle->GetNumChildren(NumChildren) == FPropertyAccess::Success && NumChildren > 0)
				{
					for (uint32 ChildIdx = 0; ChildIdx < NumChildren; ++ChildIdx)
					{
						TSharedPtr<IPropertyHandle> ChildHandle = ElementHandle->GetChildHandle(ChildIdx);
						if (ChildHandle.IsValid() && ChildHandle->IsValidHandle())
						{
							EntryCategory.AddProperty(ChildHandle);
						}
					}
					return;
				}
			}

			if (ContainerSpec.bValueIsInstancedObject)
			{
				// Instanced UObject* 항목은 클래스 선택 드롭다운과 내부 프로퍼티가 펼쳐진 상태로 바로 편집되게 한다.
				EntryCategory.AddProperty(ElementHandle).ShouldAutoExpand(true);
				return;
			}

			EntryCategory.AddProperty(ElementHandle);
		}

	private:
		TWeakPtr<SFancyMasterDetailPanel> OwnerPanelWeak;
		FFancyContainerSpec ContainerSpec;
	};
}

SFancyMasterDetailPanel::~SFancyMasterDetailPanel()
{
	if (GEditor != nullptr)
	{
		GEditor->UnregisterForUndo(this);
	}

	if (ExternalPropertyChangedHandle.IsValid())
	{
		FCoreUObjectDelegates::OnObjectPropertyChanged.Remove(ExternalPropertyChangedHandle);
		ExternalPropertyChangedHandle.Reset();
	}

	if (Context.IsValid())
	{
		if (ThemeChangedHandle.IsValid())
		{
			Context->OnThemeChangedEvent.Remove(ThemeChangedHandle);
			ThemeChangedHandle.Reset();
		}
		if (ContextDataEditedHandle.IsValid())
		{
			Context->OnDataEditedEvent.Remove(ContextDataEditedHandle);
			ContextDataEditedHandle.Reset();
		}
	}
}

void SFancyMasterDetailPanel::Construct(const FArguments& InArgs)
{
	StandaloneTargetObject = InArgs._TargetObject;
	ContainerSpec = InArgs._ContainerSpec;
	Context = InArgs._Context;

	if (Context.IsValid())
	{
		LastAppliedTint = Context->GetTheme().CategoryHeaderTint;
	}

	FPropertyEditorModule& PropertyEditorModule = FModuleManager::LoadModuleChecked<FPropertyEditorModule>(TEXT("PropertyEditor"));

	FDetailsViewArgs DetailsViewArgs;
	DetailsViewArgs.bUpdatesFromSelection = false;
	DetailsViewArgs.bLockable = false;
	DetailsViewArgs.bAllowSearch = true;
	DetailsViewArgs.bHideSelectionTip = true;
	DetailsViewArgs.NameAreaSettings = FDetailsViewArgs::HideNameArea;
	DetailsViewArgs.bShowOptions = true;
	DetailsViewArgs.bShowModifiedPropertiesOption = true;

	const bool bUseCard = Context.IsValid() && Context->GetUseCardStyle();
	DetailsViewArgs.StyleKey = MakeShared<FDetailsViewStyleKey>(
		bUseCard ? FDetailsViewStyleKeys::Card() : FDetailsViewStyleKeys::Classic());

	DetailView = PropertyEditorModule.CreateDetailView(DetailsViewArgs);
	DetailView->OnFinishedChangingProperties().AddSP(this, &SFancyMasterDetailPanel::HandleFinishedChangingProperties);

	ChildSlot
	[
		SNew(SSplitter)
		.Orientation(Orient_Horizontal)

		+ SSplitter::Slot()
		.Value(0.32f)
		[
			SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
			.BorderBackgroundColor(this, &SFancyMasterDetailPanel::GetPanelBackgroundColor)
			.Padding(6.0f)
			[
				SNew(SVerticalBox)

				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.0f, 0.0f, 0.0f, 4.0f)
				[
					SNew(SHorizontalBox)

					+ SHorizontalBox::Slot()
					.AutoWidth()
					.Padding(0.0f, 0.0f, 2.0f, 0.0f)
					[
						SNew(SButton)
						.Text(LOCTEXT("AddBtn", "+ Add"))
						.IsEnabled(this, &SFancyMasterDetailPanel::CanAddElement)
						.OnClicked(this, &SFancyMasterDetailPanel::HandleAddClicked)
					]

					+ SHorizontalBox::Slot()
					.AutoWidth()
					.Padding(0.0f, 0.0f, 2.0f, 0.0f)
					[
						SNew(SButton)
						.Text(LOCTEXT("DupBtn", "Dup"))
						.ToolTipText(this, &SFancyMasterDetailPanel::GetDuplicateButtonToolTip)
						.IsEnabled(this, &SFancyMasterDetailPanel::CanDuplicateSelected)
						.OnClicked(this, &SFancyMasterDetailPanel::HandleDuplicateClicked)
					]

					+ SHorizontalBox::Slot()
					.AutoWidth()
					.Padding(0.0f, 0.0f, 2.0f, 0.0f)
					[
						SNew(SButton)
						.Text(LOCTEXT("DelBtn", "Del"))
						.IsEnabled(this, &SFancyMasterDetailPanel::CanDeleteSelected)
						.OnClicked(this, &SFancyMasterDetailPanel::HandleDeleteClicked)
					]

					+ SHorizontalBox::Slot()
					.AutoWidth()
					.Padding(0.0f, 0.0f, 2.0f, 0.0f)
					[
						SNew(SButton)
						.Text(LOCTEXT("MoveUpBtn", "Up"))
						.IsEnabled(this, &SFancyMasterDetailPanel::CanMoveSelected, -1)
						.OnClicked(this, &SFancyMasterDetailPanel::HandleMoveUpClicked)
					]

					+ SHorizontalBox::Slot()
					.AutoWidth()
					[
						SNew(SButton)
						.Text(LOCTEXT("MoveDownBtn", "Down"))
						.IsEnabled(this, &SFancyMasterDetailPanel::CanMoveSelected, 1)
						.OnClicked(this, &SFancyMasterDetailPanel::HandleMoveDownClicked)
					]
				]

				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.0f, 0.0f, 0.0f, 4.0f)
				[
					SAssignNew(SearchBox, SSearchBox)
					.HintText(LOCTEXT("SearchHint", "Search entries..."))
					.OnTextChanged(this, &SFancyMasterDetailPanel::HandleSearchTextChanged)
				]

				+ SVerticalBox::Slot()
				.FillHeight(1.0f)
				[
					SAssignNew(MasterListView, SListView<TSharedPtr<FFancyMasterListItem>>)
					.ListItemsSource(&FilteredItems)
					.SelectionMode(ESelectionMode::Single)
					.OnGenerateRow(this, &SFancyMasterDetailPanel::HandleGenerateMasterRow)
					.OnSelectionChanged(this, &SFancyMasterDetailPanel::HandleMasterSelectionChanged)
				]
			]
		]

		+ SSplitter::Slot()
		.Value(0.68f)
		[
			DetailView.ToSharedRef()
		]
	];

	if (GEditor != nullptr)
	{
		GEditor->RegisterForUndo(this);
	}

	ExternalPropertyChangedHandle = FCoreUObjectDelegates::OnObjectPropertyChanged.AddSP(
		this,
		&SFancyMasterDetailPanel::HandleExternalObjectPropertyChanged);

	if (Context.IsValid())
	{
		ThemeChangedHandle = Context->OnThemeChangedEvent.AddSP(this, &SFancyMasterDetailPanel::HandleThemeChanged);
		ContextDataEditedHandle = Context->OnDataEditedEvent.AddSP(this, &SFancyMasterDetailPanel::HandleContextDataEdited);
	}

	BindObjectDetailsView();
}

void SFancyMasterDetailPanel::PostUndo(bool bSuccess)
{
	RefreshFromObject();
	NotifySelectionToContext(/*bForceNotify*/ true);
}

void SFancyMasterDetailPanel::PostRedo(bool bSuccess)
{
	RefreshFromObject();
	NotifySelectionToContext(/*bForceNotify*/ true);
}

int32 SFancyMasterDetailPanel::GetElementCount() const
{
	return static_cast<int32>(SFancyMasterDetailPanelPrivate::GetHandleElementCount(CachedContainerHandle, ContainerSpec.Kind));
}

void SFancyMasterDetailPanel::SelectIndex(int32 NewIndex)
{
	const int32 Count = GetElementCount();
	if (Count <= 0)
	{
		NewIndex = INDEX_NONE;
	}
	else
	{
		NewIndex = FMath::Clamp(NewIndex, 0, Count - 1);
	}

	if (SelectedIndex == NewIndex)
	{
		UpdateSelectionInListView();
		return;
	}

	SelectedIndex = NewIndex;
	UpdateSelectionInListView();
	NotifySelectionToContext(/*bForceNotify*/ false);

	if (DetailView.IsValid() && bIsRefreshingDetails == false)
	{
		bIsRefreshingDetails = true;
		DetailView->ForceRefresh();
		bIsRefreshingDetails = false;
	}
}

TSharedPtr<IPropertyHandle> SFancyMasterDetailPanel::GetSelectedElementHandle() const
{
	return SFancyMasterDetailPanelPrivate::GetHandleElementAt(CachedContainerHandle, ContainerSpec.Kind, SelectedIndex);
}

bool SFancyMasterDetailPanel::AddElement()
{
	if (CanAddElement() == false)
	{
		return false;
	}

	FPropertyHandleItemAddResult AddResult;
	if (ContainerSpec.Kind == EFancyContainerKind::Array)
	{
		TSharedPtr<IPropertyHandleArray> ArrayHandle = CachedContainerHandle->AsArray();
		if (ArrayHandle.IsValid() == false)
		{
			return false;
		}
		AddResult = ArrayHandle->AddItem();
	}
	else
	{
		TSharedPtr<IPropertyHandleMap> MapHandle = CachedContainerHandle->AsMap();
		if (MapHandle.IsValid() == false)
		{
			return false;
		}
		AddResult = MapHandle->AddItem();
	}

	if (AddResult.GetAccessResult() != FPropertyAccess::Success)
	{
		return false;
	}

	const int32 NewCount = GetElementCount();
	SelectedIndex = (AddResult.GetIndex() >= 0 && AddResult.GetIndex() < NewCount)
		? AddResult.GetIndex()
		: (NewCount - 1);

	RefreshFromObject();
	NotifySelectionToContext(/*bForceNotify*/ true);
	NotifyDataEdited();
	return true;
}

bool SFancyMasterDetailPanel::DuplicateSelectedElement()
{
	if (CanDuplicateSelected() == false)
	{
		return false;
	}

	// v0.1에서는 TArray 네이티브 DuplicateItem만 지원한다 (TMap 복제는 CanDuplicateSelected에서 비활성화).
	TSharedPtr<IPropertyHandleArray> ArrayHandle = CachedContainerHandle->AsArray();
	if (ArrayHandle.IsValid() == false)
	{
		return false;
	}

	if (ArrayHandle->DuplicateItem(SelectedIndex) != FPropertyAccess::Success)
	{
		return false;
	}

	SelectedIndex = FMath::Min(SelectedIndex + 1, GetElementCount() - 1);
	RefreshFromObject();
	NotifySelectionToContext(/*bForceNotify*/ true);
	NotifyDataEdited();
	return true;
}

bool SFancyMasterDetailPanel::DeleteSelectedElement()
{
	if (CanDeleteSelected() == false)
	{
		return false;
	}

	FPropertyAccess::Result DeleteResult = FPropertyAccess::Fail;
	if (ContainerSpec.Kind == EFancyContainerKind::Array)
	{
		TSharedPtr<IPropertyHandleArray> ArrayHandle = CachedContainerHandle->AsArray();
		if (ArrayHandle.IsValid())
		{
			DeleteResult = ArrayHandle->DeleteItem(SelectedIndex);
		}
	}
	else
	{
		TSharedPtr<IPropertyHandleMap> MapHandle = CachedContainerHandle->AsMap();
		if (MapHandle.IsValid())
		{
			DeleteResult = MapHandle->DeleteItem(SelectedIndex);
		}
	}

	if (DeleteResult != FPropertyAccess::Success)
	{
		return false;
	}

	const int32 NewCount = GetElementCount();
	if (NewCount <= 0)
	{
		SelectedIndex = INDEX_NONE;
	}
	else
	{
		SelectedIndex = FMath::Clamp(SelectedIndex, 0, NewCount - 1);
	}

	RefreshFromObject();
	// 삭제 후 같은 인덱스(예: 0번)에 다음 항목이 올라오므로 강제로 선택·내용 변경 이벤트를 발행한다.
	NotifySelectionToContext(/*bForceNotify*/ true);
	NotifyDataEdited();
	return true;
}

bool SFancyMasterDetailPanel::MoveSelectedElement(int32 Delta)
{
	if (CanMoveSelected(Delta) == false)
	{
		return false;
	}

	TSharedPtr<IPropertyHandleArray> ArrayHandle = CachedContainerHandle->AsArray();
	if (ArrayHandle.IsValid() == false)
	{
		return false;
	}

	const int32 TargetIndex = SelectedIndex + Delta;
	if (ArrayHandle->SwapItems(SelectedIndex, TargetIndex) != FPropertyAccess::Success)
	{
		return false;
	}

	SelectedIndex = TargetIndex;
	RefreshFromObject();
	NotifySelectionToContext(/*bForceNotify*/ true);
	NotifyDataEdited();
	return true;
}

FString SFancyMasterDetailPanel::GetDisplayLabelForIndex(int32 Index) const
{
	if (AllItems.IsValidIndex(Index))
	{
		return AllItems[Index]->DisplayLabel;
	}
	return FString();
}

void SFancyMasterDetailPanel::SetSearchFilterText(const FString& InFilter)
{
	SearchFilterText = InFilter;
	RebuildMasterList();
}

void SFancyMasterDetailPanel::RefreshFromObject()
{
	if (DetailView.IsValid() == false || bIsRefreshingDetails)
	{
		return;
	}

	bIsRefreshingDetails = true;
	DetailView->ForceRefresh();
	bIsRefreshingDetails = false;

	RebuildMasterList();
}

void SFancyMasterDetailPanel::HandleContainerHandleResolved(const TSharedPtr<IPropertyHandle>& InContainerHandle)
{
	CachedContainerHandle = InContainerHandle;

	const int32 PrevSelectedIndex = SelectedIndex;
	const int32 Count = GetElementCount();
	if (Count <= 0)
	{
		SelectedIndex = INDEX_NONE;
	}
	else if (SelectedIndex < 0 || SelectedIndex >= Count)
	{
		SelectedIndex = 0;
	}

	RebuildMasterList();
	if (SelectedIndex != PrevSelectedIndex)
	{
		NotifySelectionToContext(/*bForceNotify*/ false);
	}
}

void SFancyMasterDetailPanel::SetTabActive(bool bInIsActive)
{
	bIsActiveTab = bInIsActive;
	if (bIsActiveTab)
	{
		NotifySelectionToContext(/*bForceNotify*/ true);
	}
}

void SFancyMasterDetailPanel::NotifyActiveSelection(bool bForceNotify)
{
	NotifySelectionToContext(bForceNotify);
}

FLinearColor SFancyMasterDetailPanel::GetCategoryHeaderTintColor() const
{
	if (Context.IsValid())
	{
		return Context->GetTheme().CategoryHeaderTint;
	}
	return FFancyThemeData::MakeDefaultDark().CategoryHeaderTint;
}

UObject* SFancyMasterDetailPanel::GetTargetObject() const
{
	if (Context.IsValid())
	{
		return Context->GetTargetObject();
	}
	return StandaloneTargetObject.Get();
}

bool SFancyMasterDetailPanel::IsContainerEditable() const
{
	if (CachedContainerHandle.IsValid() == false || CachedContainerHandle->IsValidHandle() == false)
	{
		return false;
	}

	if (CachedContainerHandle->IsEditable() == false)
	{
		return false;
	}

	const FProperty* Prop = CachedContainerHandle->GetProperty();
	if (Prop == nullptr || Prop->HasAnyPropertyFlags(CPF_EditConst))
	{
		return false;
	}

	return true;
}

bool SFancyMasterDetailPanel::IsContainerSizeFixed() const
{
	if (CachedContainerHandle.IsValid() == false || CachedContainerHandle->IsValidHandle() == false)
	{
		return true;
	}

	const FProperty* Prop = CachedContainerHandle->GetProperty();
	return Prop == nullptr || Prop->HasAnyPropertyFlags(CPF_EditFixedSize);
}

void SFancyMasterDetailPanel::BindObjectDetailsView()
{
	UObject* Target = GetTargetObject();
	if (IsValid(Target) == false || DetailView.IsValid() == false)
	{
		return;
	}

	Target->SetFlags(RF_Transactional);

	TWeakPtr<SFancyMasterDetailPanel> SelfWeak = StaticCastSharedRef<SFancyMasterDetailPanel>(AsShared());
	const FFancyContainerSpec SpecCopy = ContainerSpec;

	DetailView->RegisterInstancedCustomPropertyLayout(
		Target->GetClass(),
		FOnGetDetailCustomizationInstance::CreateLambda([SelfWeak, SpecCopy]() -> TSharedRef<IDetailCustomization>
		{
			return MakeShared<SFancyMasterDetailPanelPrivate::FFancySingleElementDetailCustomization>(SelfWeak, SpecCopy);
		}));

	SelectedIndex = 0;

	bIsRefreshingDetails = true;
	DetailView->SetObject(Target, /*bForceRefresh*/ true);
	bIsRefreshingDetails = false;

	RebuildMasterList();
	NotifySelectionToContext(/*bForceNotify*/ false);
}

void SFancyMasterDetailPanel::RebuildMasterList()
{
	AllItems.Reset();
	FilteredItems.Reset();

	const int32 Count = GetElementCount();
	AllItems.Reserve(Count);
	FilteredItems.Reserve(Count);

	const FString TrimmedFilter = SearchFilterText.TrimStartAndEnd();
	for (int32 Index = 0; Index < Count; ++Index)
	{
		TSharedPtr<IPropertyHandle> ElementHandle = SFancyMasterDetailPanelPrivate::GetHandleElementAt(CachedContainerHandle, ContainerSpec.Kind, Index);
		TSharedPtr<FFancyMasterListItem> Item = MakeShared<FFancyMasterListItem>();
		Item->ElementIndex = Index;
		Item->DisplayLabel = BuildDisplayLabel(ElementHandle, Index);
		AllItems.Add(Item);

		if (TrimmedFilter.IsEmpty() || Item->DisplayLabel.Contains(TrimmedFilter, ESearchCase::IgnoreCase))
		{
			FilteredItems.Add(Item);
		}
	}

	if (MasterListView.IsValid())
	{
		MasterListView->RequestListRefresh();
		UpdateSelectionInListView();
	}
}

FString SFancyMasterDetailPanel::BuildDisplayLabel(const TSharedPtr<IPropertyHandle>& ElementHandle, int32 Index) const
{
	const FString IndexPrefix = FString::Printf(TEXT("[%d] "), Index);
	if (ElementHandle.IsValid() == false || ElementHandle->IsValidHandle() == false)
	{
		return IndexPrefix;
	}

	if (ContainerSpec.Kind == EFancyContainerKind::Map)
	{
		TSharedPtr<IPropertyHandle> KeyHandle = ElementHandle->GetKeyHandle();
		const FString KeyText = SFancyMasterDetailPanelPrivate::ReadHandleDisplayString(KeyHandle);
		if (KeyText.IsEmpty() == false)
		{
			return IndexPrefix + KeyText;
		}
	}

	if (ContainerSpec.bValueIsInstancedObject)
	{
		UObject* ElemObj = nullptr;
		if (ElementHandle->GetValue(ElemObj) == FPropertyAccess::Success)
		{
			if (IsValid(ElemObj))
			{
				const FString ClassLabel = ElemObj->GetClass()->GetDisplayNameText().ToString();
				return IndexPrefix + (ClassLabel.IsEmpty() ? ElemObj->GetClass()->GetName() : ClassLabel);
			}
			return IndexPrefix + TEXT("None");
		}
	}

	if (ContainerSpec.TitlePropertyName.IsNone() == false)
	{
		TSharedPtr<IPropertyHandle> TitleHandle = ElementHandle->GetChildHandle(ContainerSpec.TitlePropertyName);
		const FString TitleText = SFancyMasterDetailPanelPrivate::ReadHandleDisplayString(TitleHandle);
		if (TitleText.IsEmpty() == false)
		{
			return IndexPrefix + TitleText;
		}
	}

	const FString DirectText = SFancyMasterDetailPanelPrivate::ReadHandleDisplayString(ElementHandle);
	if (DirectText.IsEmpty() == false && DirectText.StartsWith(TEXT("(")) == false)
	{
		return IndexPrefix + DirectText;
	}

	return FString::Printf(TEXT("[%d] Entry"), Index);
}

void SFancyMasterDetailPanel::UpdateSelectionInListView()
{
	if (MasterListView.IsValid() == false || bIsSyncingSelection)
	{
		return;
	}

	bIsSyncingSelection = true;

	TSharedPtr<FFancyMasterListItem> MatchingItem;
	for (const TSharedPtr<FFancyMasterListItem>& Item : FilteredItems)
	{
		if (Item.IsValid() && Item->ElementIndex == SelectedIndex)
		{
			MatchingItem = Item;
			break;
		}
	}

	if (MatchingItem.IsValid())
	{
		MasterListView->SetSelection(MatchingItem, ESelectInfo::Direct);
	}
	else
	{
		MasterListView->ClearSelection();
	}

	bIsSyncingSelection = false;
}

void SFancyMasterDetailPanel::NotifySelectionToContext(bool bForceNotify)
{
	// 비활성 탭의 Undo·외부 편집·핸들 갱신이 현재 활성 탭의 선택 상태를 덮어쓰지 않도록 막는다.
	if (bIsActiveTab == false || Context.IsValid() == false)
	{
		return;
	}

	Context->NotifyContainerSelection(FName(*ContainerSpec.PropertyChain.ToPathString()), SelectedIndex, bForceNotify);
}

void SFancyMasterDetailPanel::NotifyDataEdited()
{
	if (bIsNotifyingDataEdited)
	{
		return;
	}

	bIsNotifyingDataEdited = true;
	if (Context.IsValid())
	{
		Context->NotifyTargetEdited();
	}
	OnDataEditedEvent.ExecuteIfBound();
	bIsNotifyingDataEdited = false;
}

TSharedRef<ITableRow> SFancyMasterDetailPanel::HandleGenerateMasterRow(
	TSharedPtr<FFancyMasterListItem> Item,
	const TSharedRef<STableViewBase>& OwnerTable)
{
	const FString LabelText = Item.IsValid() ? Item->DisplayLabel : FString();
	return SNew(STableRow<TSharedPtr<FFancyMasterListItem>>, OwnerTable)
		.Padding(FMargin(6.0f, 3.0f))
		[
			SNew(STextBlock)
			.Text(FText::FromString(LabelText))
			.ColorAndOpacity(this, &SFancyMasterDetailPanel::GetRowTextColor)
		];
}

void SFancyMasterDetailPanel::HandleMasterSelectionChanged(TSharedPtr<FFancyMasterListItem> NewSelection, ESelectInfo::Type SelectInfo)
{
	if (bIsSyncingSelection)
	{
		return;
	}

	if (NewSelection.IsValid())
	{
		SelectIndex(NewSelection->ElementIndex);
	}
}

void SFancyMasterDetailPanel::HandleSearchTextChanged(const FText& NewText)
{
	SetSearchFilterText(NewText.ToString());
}

void SFancyMasterDetailPanel::HandleFinishedChangingProperties(const FPropertyChangedEvent& PropertyChangedEvent)
{
	RebuildMasterList();
	NotifySelectionToContext(/*bForceNotify*/ true);
	NotifyDataEdited();
}

void SFancyMasterDetailPanel::HandleExternalObjectPropertyChanged(UObject* InObject, FPropertyChangedEvent& InPropertyChangedEvent)
{
	UObject* Target = GetTargetObject();
	if (InObject == nullptr || IsValid(Target) == false)
	{
		return;
	}

	// 루트 대상뿐 아니라 내부 Instanced 서브오브젝트(예: Presentation.Steps) 편집도 동기화한다.
	if (InObject != Target && InObject->IsIn(Target) == false)
	{
		return;
	}

	if (bIsRefreshingDetails)
	{
		return;
	}

	const int32 CurrentCount = GetElementCount();
	if (CurrentCount != AllItems.Num())
	{
		RefreshFromObject();
	}
	else
	{
		RebuildMasterList();
	}
	NotifySelectionToContext(/*bForceNotify*/ true);
}

void SFancyMasterDetailPanel::HandleThemeChanged(const FFancyThemeData& NewTheme)
{
	if (NewTheme.CategoryHeaderTint.Equals(LastAppliedTint))
	{
		return;
	}
	LastAppliedTint = NewTheme.CategoryHeaderTint;
	RefreshFromObject();
}

void SFancyMasterDetailPanel::HandleContextDataEdited()
{
	if (bIsNotifyingDataEdited || bIsRefreshingDetails)
	{
		return;
	}

	// CallInEditor 액션 등 컨텍스트를 통해 대상이 변경된 경우 Master 목록을 갱신한다.
	RefreshFromObject();
	NotifySelectionToContext(/*bForceNotify*/ true);
}

FSlateColor SFancyMasterDetailPanel::GetPanelBackgroundColor() const
{
	if (Context.IsValid())
	{
		return FSlateColor(Context->GetTheme().PanelBackgroundColor);
	}
	return FSlateColor(FFancyThemeData::MakeDefaultDark().PanelBackgroundColor);
}

FSlateColor SFancyMasterDetailPanel::GetRowTextColor() const
{
	if (Context.IsValid())
	{
		return FSlateColor(Context->GetTheme().TextPrimaryColor);
	}
	return FSlateColor(FFancyThemeData::MakeDefaultDark().TextPrimaryColor);
}

FText SFancyMasterDetailPanel::GetDuplicateButtonToolTip() const
{
	if (ContainerSpec.Kind == EFancyContainerKind::Map)
	{
		return LOCTEXT("MapDupDisabledTip", "Map duplication is disabled in v0.1 for Instanced/Template safety.");
	}
	if (IsContainerEditable() == false)
	{
		return LOCTEXT("ReadOnlyContainerTip", "This container is read-only.");
	}
	if (IsContainerSizeFixed())
	{
		return LOCTEXT("FixedSizeContainerTip", "This container has EditFixedSize.");
	}
	return LOCTEXT("ArrayDupTip", "Duplicate the selected array element.");
}

FReply SFancyMasterDetailPanel::HandleAddClicked()
{
	AddElement();
	return FReply::Handled();
}

FReply SFancyMasterDetailPanel::HandleDuplicateClicked()
{
	DuplicateSelectedElement();
	return FReply::Handled();
}

FReply SFancyMasterDetailPanel::HandleDeleteClicked()
{
	DeleteSelectedElement();
	return FReply::Handled();
}

FReply SFancyMasterDetailPanel::HandleMoveUpClicked()
{
	MoveSelectedElement(-1);
	return FReply::Handled();
}

FReply SFancyMasterDetailPanel::HandleMoveDownClicked()
{
	MoveSelectedElement(1);
	return FReply::Handled();
}

bool SFancyMasterDetailPanel::CanAddElement() const
{
	return IsContainerEditable() && IsContainerSizeFixed() == false;
}

bool SFancyMasterDetailPanel::CanDuplicateSelected() const
{
	if (ContainerSpec.Kind == EFancyContainerKind::Map)
	{
		return false;
	}
	return IsContainerEditable()
		&& IsContainerSizeFixed() == false
		&& SelectedIndex >= 0
		&& SelectedIndex < GetElementCount();
}

bool SFancyMasterDetailPanel::CanDeleteSelected() const
{
	return IsContainerEditable()
		&& IsContainerSizeFixed() == false
		&& SelectedIndex >= 0
		&& SelectedIndex < GetElementCount();
}

bool SFancyMasterDetailPanel::CanMoveSelected(int32 Delta) const
{
	if (ContainerSpec.Kind != EFancyContainerKind::Array)
	{
		return false;
	}
	if (IsContainerEditable() == false)
	{
		return false;
	}
	if (const FProperty* Prop = CachedContainerHandle->GetProperty())
	{
		if (Prop->HasMetaData(TEXT("EditFixedOrder")))
		{
			return false;
		}
	}
	const int32 TargetIndex = SelectedIndex + Delta;
	return SelectedIndex >= 0 && TargetIndex >= 0 && TargetIndex < GetElementCount();
}

#undef LOCTEXT_NAMESPACE

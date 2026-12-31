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
#include "Input/DragAndDrop.h"
#include "Input/Events.h"
#include "Modules/ModuleManager.h"
#include "PropertyEditorModule.h"
#include "PropertyHandle.h"
#include "Style/FancyUIPrimitives.h"
#include "Styling/AppStyle.h"
#include "UObject/UObjectGlobals.h"
#include "UObject/UnrealType.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SSearchBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SSplitter.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SNullWidget.h"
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

	/** 2줄 행의 보조 요약 문자열(첫 1~2개의 짧은 스칼라/태그/오브젝트 필드)을 추론한다. */
	FString BuildSecondarySummaryFromChildren(const TSharedPtr<IPropertyHandle>& ElementHandle, FName SkipPropertyName)
	{
		if (ElementHandle.IsValid() == false || ElementHandle->IsValidHandle() == false)
		{
			return FString();
		}

		uint32 NumChildren = 0;
		if (ElementHandle->GetNumChildren(NumChildren) != FPropertyAccess::Success || NumChildren == 0)
		{
			return FString();
		}

		TArray<FString> Parts;
		for (uint32 ChildIdx = 0; ChildIdx < NumChildren && Parts.Num() < 2; ++ChildIdx)
		{
			TSharedPtr<IPropertyHandle> ChildHandle = ElementHandle->GetChildHandle(ChildIdx);
			if (ChildHandle.IsValid() == false || ChildHandle->IsValidHandle() == false)
			{
				continue;
			}
			const FProperty* ChildProp = ChildHandle->GetProperty();
			if (ChildProp == nullptr || ChildProp->GetFName() == SkipPropertyName)
			{
				continue;
			}
			if (CastField<FArrayProperty>(ChildProp) != nullptr || CastField<FMapProperty>(ChildProp) != nullptr || CastField<FSetProperty>(ChildProp) != nullptr)
			{
				continue;
			}

			FString ValText = ReadHandleDisplayString(ChildHandle).TrimStartAndEnd();
			if (ValText.IsEmpty() || ValText.StartsWith(TEXT("(")) || ValText.Equals(TEXT("None"), ESearchCase::IgnoreCase))
			{
				continue;
			}
			if (ValText.Len() > 26)
			{
				ValText = ValText.Left(25) + TEXT("...");
			}
			Parts.Add(FString::Printf(TEXT("%s: %s"), *ChildProp->GetDisplayNameText().ToString(), *ValText));
		}

		return FString::Join(Parts, TEXT(" · "));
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

			TSharedPtr<FFancyUIThemeBrushes> OwnerBrushes = OwnerPanel.IsValid() ? OwnerPanel->GetThemeBrushes() : nullptr;

			if (ContainerSpec.Kind == EFancyContainerKind::Map)
			{
				TSharedPtr<IPropertyHandle> KeyHandle = ElementHandle->GetKeyHandle();
				if (KeyHandle.IsValid() && KeyHandle->IsValidHandle())
				{
					IDetailPropertyRow& KeyRow = EntryCategory.AddProperty(KeyHandle)
						.DisplayName(LOCTEXT("MapKeyDisplayName", "Key"));
					if (OwnerBrushes.IsValid())
					{
						FancyUI::ApplyFancyPropertyRowStyle(KeyRow, KeyHandle, OwnerBrushes.ToSharedRef(), LOCTEXT("MapKeyDisplayName", "Key"));
					}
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
							IDetailPropertyRow& ChildRow = EntryCategory.AddProperty(ChildHandle);
							if (OwnerBrushes.IsValid())
							{
								FancyUI::ApplyFancyPropertyRowStyle(
									ChildRow,
									ChildHandle,
									OwnerBrushes.ToSharedRef(),
									FText::GetEmpty(),
									/*bDoAutoExpandNestedStruct*/ true);
							}
						}
					}
					return;
				}
			}

			if (ContainerSpec.bValueIsInstancedObject)
			{
				// None 상태이거나 TMap 값 등 폴백 뷰에서는 클래스 선택 드롭다운과 내부 프로퍼티가 펼쳐진 상태로 편집되게 한다.
				EntryCategory.AddProperty(ElementHandle).ShouldAutoExpand(true);
				return;
			}

			IDetailPropertyRow& ValueRow = EntryCategory.AddProperty(ElementHandle);
			if (OwnerBrushes.IsValid())
			{
				FancyUI::ApplyFancyPropertyRowStyle(
					ValueRow,
					ElementHandle,
					OwnerBrushes.ToSharedRef(),
					FText::GetEmpty(),
					/*bDoAutoExpandNestedStruct*/ true);
			}
		}

	private:
		TWeakPtr<SFancyMasterDetailPanel> OwnerPanelWeak;
		FFancyContainerSpec ContainerSpec;
	};

	/**
	 * Instanced UObject* 항목을 직접 바인딩한 전용 IDetailsView에 FancyDetails 카테고리 틴트와
	 * 커스텀 라벨 스타일·1단계 중첩 구조체 자동 펼침을 적용하는 커스터마이저.
	 */
	class FFancyInstancedObjectCustomization : public IDetailCustomization
	{
	public:
		explicit FFancyInstancedObjectCustomization(TWeakPtr<SFancyMasterDetailPanel> InOwnerPanel)
			: OwnerPanelWeak(InOwnerPanel)
		{
		}

		virtual void CustomizeDetails(IDetailLayoutBuilder& DetailBuilder) override
		{
			TSharedPtr<SFancyMasterDetailPanel> OwnerPanel = OwnerPanelWeak.Pin();
			if (OwnerPanel.IsValid() == false)
			{
				return;
			}

			const FLinearColor TintColor = OwnerPanel->GetCategoryHeaderTintColor();
			TSharedPtr<FFancyUIThemeBrushes> OwnerBrushes = OwnerPanel->GetThemeBrushes();

			TArray<FName> CategoryNames;
			DetailBuilder.GetCategoryNames(CategoryNames);
			for (const FName CategoryName : CategoryNames)
			{
				IDetailCategoryBuilder& Category = DetailBuilder.EditCategory(CategoryName);
				Category.SetColor(TintColor);

				if (OwnerBrushes.IsValid())
				{
					TArray<TSharedRef<IPropertyHandle>> DefaultProps;
					Category.GetDefaultProperties(DefaultProps, /*bSimpleProperties*/ true, /*bAdvancedProperties*/ true);
					for (const TSharedRef<IPropertyHandle>& PropHandle : DefaultProps)
					{
						if (IDetailPropertyRow* Row = DetailBuilder.EditDefaultProperty(PropHandle))
						{
							FancyUI::ApplyFancyPropertyRowStyle(
								*Row,
								PropHandle,
								OwnerBrushes.ToSharedRef(),
								FText::GetEmpty(),
								/*bDoAutoExpandNestedStruct*/ true);
						}
					}
				}
			}
		}

	private:
		TWeakPtr<SFancyMasterDetailPanel> OwnerPanelWeak;
	};

	/** Master 리스트 TArray 행 드래그 앤 드롭 재정렬 오퍼레이션. */
	class FFancyMasterRowDragDropOp : public FDragDropOperation
	{
	public:
		DRAG_DROP_OPERATOR_TYPE(FFancyMasterRowDragDropOp, FDragDropOperation)

		static TSharedRef<FFancyMasterRowDragDropOp> New(
			const TWeakPtr<SFancyMasterDetailPanel>& InOwnerPanel,
			int32 InSourceIndex,
			const FString& InLabel,
			const TSharedPtr<FFancyUIThemeBrushes>& InBrushes)
		{
			TSharedRef<FFancyMasterRowDragDropOp> Op = MakeShared<FFancyMasterRowDragDropOp>();
			Op->OwnerPanelWeak = InOwnerPanel;
			Op->SourceIndex = InSourceIndex;
			Op->Label = InLabel;
			Op->Brushes = InBrushes;
			Op->Construct();
			return Op;
		}

		virtual TSharedPtr<SWidget> GetDefaultDecorator() const override
		{
			if (Brushes.IsValid() == false)
			{
				return FDragDropOperation::GetDefaultDecorator();
			}

			TSharedRef<FFancyUIThemeBrushes> ThemeRef = Brushes.ToSharedRef();
			return SNew(SBorder)
				.BorderImage(&ThemeRef->ElevatedChipBrush)
				.Padding(FMargin(8.0f, 4.0f))
				[
					SNew(SHorizontalBox)

					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					.Padding(0.0f, 0.0f, 6.0f, 0.0f)
					[
						SNew(SBorder)
						.BorderImage(&ThemeRef->IndexChipSelectedBrush)
						.Padding(FMargin(5.0f, 1.0f))
						[
							SNew(STextBlock)
							.Text(FText::FromString(FString::Printf(TEXT("#%d"), SourceIndex)))
							.Font(ThemeRef->GetMonoBadgeFont())
							.ColorAndOpacity(FLinearColor::White)
						]
					]

					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					[
						SNew(STextBlock)
						.Text(FText::FromString(Label))
						.Font(ThemeRef->GetBodyFont(/*bIsBold*/ true))
						.ColorAndOpacity(FSlateColor(ThemeRef->CachedTheme.TextPrimaryColor))
					]
				];
		}

		TWeakPtr<SFancyMasterDetailPanel> OwnerPanelWeak;
		int32 SourceIndex = INDEX_NONE;
		FString Label;
		TSharedPtr<FFancyUIThemeBrushes> Brushes;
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
	ThemeBrushes = InArgs._ThemeBrushes;

	if (ThemeBrushes.IsValid() == false)
	{
		bOwnsThemeBrushes = true;
		const FFancyThemeData InitialTheme = Context.IsValid() ? Context->GetTheme() : FFancyThemeData::MakeDefaultDark();
		ThemeBrushes = MakeShared<FFancyUIThemeBrushes>(InitialTheme);
	}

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

	const bool bUseCard = Context.IsValid() ? Context->GetUseCardStyle() : true;
	DetailsViewArgs.StyleKey = MakeShared<FDetailsViewStyleKey>(
		bUseCard ? FDetailsViewStyleKeys::Card() : FDetailsViewStyleKeys::Classic());

	DetailView = PropertyEditorModule.CreateDetailView(DetailsViewArgs);
	FancyUI::ApplyDetailsViewStyleFilter(DetailView.ToSharedRef(), Context, bUseCard);
	DetailView->OnFinishedChangingProperties().AddSP(this, &SFancyMasterDetailPanel::HandleFinishedChangingProperties);

	InstancedObjectDetailView = PropertyEditorModule.CreateDetailView(DetailsViewArgs);
	FancyUI::ApplyDetailsViewStyleFilter(InstancedObjectDetailView.ToSharedRef(), Context, bUseCard);
	InstancedObjectDetailView->OnFinishedChangingProperties().AddSP(this, &SFancyMasterDetailPanel::HandleInstancedObjectFinishedChangingProperties);

	TSharedRef<FFancyUIThemeBrushes> Brushes = ThemeBrushes.ToSharedRef();

	ChildSlot
	[
		SNew(SSplitter)
		.Orientation(Orient_Horizontal)
		.PhysicalSplitterHandleSize(5.0f)

		+ SSplitter::Slot()
		.Value(0.30f)
		.MinSize(145.0f)
		[
			SNew(SBorder)
			.BorderImage(&Brushes->HeaderBrush)
			.Padding(0.0f)
			[
				SNew(SVerticalBox)

				// 상단 액션 바: 좌 [+ Add] Primary / 우 [Dup / Up / Down / Del] Icon-Only + Danger
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(8.0f, 6.0f)
				[
					SNew(SHorizontalBox)

					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					[
						SNew(SBox)
						.HeightOverride(24.0f)
						[
							SNew(SButton)
							.ButtonStyle(&Brushes->PrimaryButtonStyle)
							.ToolTipText(LOCTEXT("AddBtnTip", "Add a new entry to this container."))
							.IsEnabled(this, &SFancyMasterDetailPanel::CanAddElement)
							.OnClicked(this, &SFancyMasterDetailPanel::HandleAddClicked)
							[
								SNew(SHorizontalBox)

								+ SHorizontalBox::Slot()
								.AutoWidth()
								.VAlign(VAlign_Center)
								.Padding(0.0f, 0.0f, 4.0f, 0.0f)
								[
									SNew(SImage)
									.Image(FAppStyle::GetBrush(TEXT("Icons.Plus")))
									.DesiredSizeOverride(FVector2D(12.0f, 12.0f))
									.ColorAndOpacity(FLinearColor::White)
								]

								+ SHorizontalBox::Slot()
								.AutoWidth()
								.VAlign(VAlign_Center)
								[
									SNew(STextBlock)
									.Text(LOCTEXT("AddBtn", "Add"))
									.Font_Lambda([Brushes]() { return Brushes->GetBodyFont(/*bIsBold*/ true); })
									.ColorAndOpacity(FLinearColor::White)
								]
							]
						]
					]

					+ SHorizontalBox::Slot()
					.FillWidth(1.0f)
					.VAlign(VAlign_Center)
					.HAlign(HAlign_Right)
					.Padding(6.0f, 0.0f)
					[
						FancyUI::MakeCountChip(
							Brushes,
							TAttribute<FText>::CreateSP(this, &SFancyMasterDetailPanel::GetCountChipText))
					]

					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					.Padding(0.0f, 0.0f, 2.0f, 0.0f)
					[
						FancyUI::MakeIconButton(
							Brushes,
							FName(TEXT("Icons.Duplicate")),
							TAttribute<FText>::CreateSP(this, &SFancyMasterDetailPanel::GetDuplicateButtonToolTip),
							TAttribute<bool>::CreateSP(this, &SFancyMasterDetailPanel::CanDuplicateSelected),
							FOnClicked::CreateSP(this, &SFancyMasterDetailPanel::HandleDuplicateClicked))
					]

					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					.Padding(0.0f, 0.0f, 2.0f, 0.0f)
					[
						FancyUI::MakeIconButton(
							Brushes,
							FName(TEXT("Icons.ChevronUp")),
							LOCTEXT("MoveUpTip", "Move selected entry up (Alt+Up)."),
							TAttribute<bool>::CreateSP(this, &SFancyMasterDetailPanel::CanMoveSelected, -1),
							FOnClicked::CreateSP(this, &SFancyMasterDetailPanel::HandleMoveUpClicked))
					]

					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					.Padding(0.0f, 0.0f, 2.0f, 0.0f)
					[
						FancyUI::MakeIconButton(
							Brushes,
							FName(TEXT("Icons.ChevronDown")),
							LOCTEXT("MoveDownTip", "Move selected entry down (Alt+Down)."),
							TAttribute<bool>::CreateSP(this, &SFancyMasterDetailPanel::CanMoveSelected, 1),
							FOnClicked::CreateSP(this, &SFancyMasterDetailPanel::HandleMoveDownClicked))
					]

					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					[
						FancyUI::MakeIconButton(
							Brushes,
							FName(TEXT("Icons.Delete")),
							LOCTEXT("DeleteTip", "Delete selected entry (Delete)."),
							TAttribute<bool>::CreateSP(this, &SFancyMasterDetailPanel::CanDeleteSelected),
							FOnClicked::CreateSP(this, &SFancyMasterDetailPanel::HandleDeleteClicked),
							/*bIsDanger*/ true)
					]
				]

				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					FancyUI::MakeHorizontalDivider(Brushes)
				]

				// 검색 박스
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(8.0f, 6.0f)
				[
					SAssignNew(SearchBox, SSearchBox)
					.HintText(LOCTEXT("SearchHint", "Search entries..."))
					.OnTextChanged(this, &SFancyMasterDetailPanel::HandleSearchTextChanged)
				]

				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					FancyUI::MakeHorizontalDivider(Brushes)
				]

				// 빈 상태 안내
				+ SVerticalBox::Slot()
				.FillHeight(1.0f)
				.Padding(12.0f, 20.0f)
				[
					SNew(SBox)
					.Visibility(this, &SFancyMasterDetailPanel::GetEmptyStateVisibility)
					.HAlign(HAlign_Center)
					.VAlign(VAlign_Top)
					[
						SNew(STextBlock)
						.AutoWrapText(true)
						.Justification(ETextJustify::Center)
						.Text(LOCTEXT("EmptyListMsg", "No entries.\nClick [+ Add] to create one."))
						.Font_Lambda([Brushes]() { return Brushes->GetBodyFont(); })
						.ColorAndOpacity_Lambda([Brushes]()
						{
							return FSlateColor(Brushes->CachedTheme.TextMutedColor);
						})
					]
				]

				// 2줄 커스텀 리스트
				+ SVerticalBox::Slot()
				.FillHeight(1.0f)
				.Padding(5.0f, 5.0f)
				[
					SAssignNew(MasterListView, SListView<TSharedPtr<FFancyMasterListItem>>)
					.Visibility(this, &SFancyMasterDetailPanel::GetListVisibility)
					.ListItemsSource(&FilteredItems)
					.SelectionMode(ESelectionMode::Single)
					.OnGenerateRow(this, &SFancyMasterDetailPanel::HandleGenerateMasterRow)
					.OnSelectionChanged(this, &SFancyMasterDetailPanel::HandleMasterSelectionChanged)
				]
			]
		]

		+ SSplitter::Slot()
		.Value(0.70f)
		.MinSize(220.0f)
		[
			SNew(SVerticalBox)

			// 우측 Detail 상단 선택 항목 컨텍스트 헤더 (좌측 Master 리스트와 시각 연결)
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(SBorder)
				.BorderImage(&Brushes->HeaderBrush)
				.Padding(FMargin(10.0f, 7.0f))
				[
					SNew(SHorizontalBox)

					+ SHorizontalBox::Slot()
					.AutoWidth()
					.Padding(0.0f, 2.0f, 8.0f, 2.0f)
					[
						SNew(SBox)
						.WidthOverride(3.0f)
						[
							SNew(SBorder)
							.BorderImage(&Brushes->AccentBarBrush)
							.Padding(0.0f)
						]
					]

					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					.Padding(0.0f, 0.0f, 8.0f, 0.0f)
					[
						SNew(SBorder)
						.BorderImage(&Brushes->IndexChipSelectedBrush)
						.Padding(FMargin(6.0f, 1.5f))
						[
							SNew(STextBlock)
							.Text(this, &SFancyMasterDetailPanel::GetSelectedHeaderIndexText)
							.Font_Lambda([Brushes]() { return Brushes->GetMonoBadgeFont(); })
							.ColorAndOpacity(FLinearColor::White)
						]
					]

					+ SHorizontalBox::Slot()
					.FillWidth(1.0f)
					.VAlign(VAlign_Center)
					[
						SNew(SVerticalBox)

						+ SVerticalBox::Slot()
						.AutoHeight()
						[
							SNew(STextBlock)
							.Text(this, &SFancyMasterDetailPanel::GetSelectedHeaderTitleText)
							.Font_Lambda([Brushes]() { return Brushes->GetBodyFont(/*bIsBold*/ true); })
							.ColorAndOpacity_Lambda([Brushes]()
							{
								return FSlateColor(Brushes->CachedTheme.TextPrimaryColor);
							})
							.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
						]

						+ SVerticalBox::Slot()
						.AutoHeight()
						[
							SNew(STextBlock)
							.Visibility(this, &SFancyMasterDetailPanel::GetSelectedHeaderSubtitleVisibility)
							.Text(this, &SFancyMasterDetailPanel::GetSelectedHeaderSubtitleText)
							.Font_Lambda([Brushes]() { return Brushes->GetSubtextFont(); })
							.ColorAndOpacity_Lambda([Brushes]()
							{
								return FSlateColor(Brushes->CachedTheme.TextMutedColor);
							})
							.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
						]
					]

					// Instanced UObject* 배열 항목은 컨텍스트 헤더에서 바로 클래스를 교체/해제할 수 있게 한다.
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					.Padding(8.0f, 0.0f, 0.0f, 0.0f)
					[
						SAssignNew(InstancedClassPickerHost, SBox)
						.Visibility(this, &SFancyMasterDetailPanel::GetInstancedClassPickerVisibility)
						.MinDesiredWidth(150.0f)
						.MaxDesiredWidth(240.0f)
					]

					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					.Padding(8.0f, 0.0f, 0.0f, 0.0f)
					[
						SNew(SBorder)
						.BorderImage(&Brushes->ElevatedChipBrush)
						.Padding(FMargin(7.0f, 2.0f))
						[
							SNew(STextBlock)
							.Text(ContainerSpec.DisplayName)
							.Font_Lambda([Brushes]() { return Brushes->GetMonoBadgeFont(); })
							.ColorAndOpacity_Lambda([Brushes]()
							{
								return FSlateColor(Brushes->CachedTheme.TextMutedColor);
							})
						]
					]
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
				SAssignNew(DetailAreaSwitcher, SWidgetSwitcher)
				.WidgetIndex(0)

				+ SWidgetSwitcher::Slot()
				[
					DetailView.ToSharedRef()
				]

				+ SWidgetSwitcher::Slot()
				[
					InstancedObjectDetailView.ToSharedRef()
				]
			]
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

FReply SFancyMasterDetailPanel::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	// SListView 클릭 시 포커스는 ListView 자체(HasKeyboardFocus) 또는 행(HasFocusedDescendants)에 놓인다.
	if (MasterListView.IsValid()
		&& (MasterListView->HasKeyboardFocus() || MasterListView->HasFocusedDescendants())
		&& FancyUI::IsEditableTextFocused() == false)
	{
		if (HandleShortcutKey(InKeyEvent))
		{
			return FReply::Handled();
		}
	}

	return SCompoundWidget::OnKeyDown(MyGeometry, InKeyEvent);
}

bool SFancyMasterDetailPanel::HandleShortcutKey(const FKeyEvent& InKeyEvent)
{
	const FKey Key = InKeyEvent.GetKey();
	if (Key == EKeys::Delete && CanDeleteSelected())
	{
		return DeleteSelectedElement();
	}
	if (InKeyEvent.IsControlDown() && InKeyEvent.IsShiftDown() == false && Key == EKeys::D && CanDuplicateSelected())
	{
		return DuplicateSelectedElement();
	}
	if (InKeyEvent.IsAltDown() && Key == EKeys::Up && CanMoveSelected(-1))
	{
		return MoveSelectedElement(-1);
	}
	if (InKeyEvent.IsAltDown() && Key == EKeys::Down && CanMoveSelected(1))
	{
		return MoveSelectedElement(1);
	}
	return false;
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

	SyncInstancedObjectDetailView(/*bForceRefresh*/ false);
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

bool SFancyMasterDetailPanel::MoveElementToIndex(int32 SourceIndex, int32 TargetIndex)
{
	if (CanReorderElements() == false)
	{
		return false;
	}

	const int32 Count = GetElementCount();
	if (SourceIndex < 0 || SourceIndex >= Count || TargetIndex < 0 || TargetIndex >= Count || SourceIndex == TargetIndex)
	{
		return false;
	}

	TSharedPtr<IPropertyHandleArray> ArrayHandle = CachedContainerHandle->AsArray();
	if (ArrayHandle.IsValid() == false)
	{
		return false;
	}

	// UE 5.9 FPropertyHandleArray::MoveElementTo(OriginalIndex, NewIndex)는 NewIndex를 최종 위치로 처리한다(PropertyHandleImpl.cpp:2024).
	if (ArrayHandle->MoveElementTo(SourceIndex, TargetIndex) != FPropertyAccess::Success)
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
	SyncInstancedObjectDetailView(/*bForceRefresh*/ true);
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
	if (bIsRefreshingDetails == false)
	{
		SyncInstancedObjectDetailView(/*bForceRefresh*/ false);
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
	SyncInstancedObjectDetailView(/*bForceRefresh*/ true);
	NotifySelectionToContext(/*bForceNotify*/ false);
}

void SFancyMasterDetailPanel::SyncInstancedObjectDetailView(bool bForceRefresh)
{
	if (bIsSyncingInstancedView || DetailAreaSwitcher.IsValid() == false)
	{
		return;
	}

	bIsSyncingInstancedView = true;

	const bool bSupportsDirectUnwrap = ContainerSpec.bValueIsInstancedObject && ContainerSpec.Kind == EFancyContainerKind::Array;
	if (bSupportsDirectUnwrap == false || InstancedObjectDetailView.IsValid() == false)
	{
		bShowingInstancedObjectView = false;
		LastBoundInstancedObject.Reset();
		LastClassPickerElementHandle.Reset();
		DetailAreaSwitcher->SetActiveWidgetIndex(0);
		bIsSyncingInstancedView = false;
		return;
	}

	TSharedPtr<IPropertyHandle> ElementHandle = GetSelectedElementHandle();
	if (ElementHandle != LastClassPickerElementHandle)
	{
		LastClassPickerElementHandle = ElementHandle;
		if (InstancedClassPickerHost.IsValid())
		{
			if (ElementHandle.IsValid() && ElementHandle->IsValidHandle())
			{
				// 기본 배열 원소 버튼(삽입/삭제/복제)은 좌측 툴바에 이미 있으므로 클래스 선택기만 헤더에 배치한다(PropertyHandle.h:659).
				InstancedClassPickerHost->SetContent(ElementHandle->CreatePropertyValueWidget(/*bDisplayDefaultPropertyButtons*/ false));
			}
			else
			{
				InstancedClassPickerHost->SetContent(SNullWidget::NullWidget);
			}
		}
	}

	UObject* ElemObj = nullptr;
	const bool bHasValidElemObj = ElementHandle.IsValid()
		&& ElementHandle->IsValidHandle()
		&& ElementHandle->GetValue(ElemObj) == FPropertyAccess::Success
		&& IsValid(ElemObj);

	if (bHasValidElemObj)
	{
		ElemObj->SetFlags(RF_Transactional);

		UClass* ElemClass = ElemObj->GetClass();
		if (ElemClass != nullptr && RegisteredInstancedClasses.Contains(ElemClass) == false)
		{
			RegisteredInstancedClasses.Add(ElemClass);
			TWeakPtr<SFancyMasterDetailPanel> SelfWeak = StaticCastSharedRef<SFancyMasterDetailPanel>(AsShared());
			InstancedObjectDetailView->RegisterInstancedCustomPropertyLayout(
				ElemClass,
				FOnGetDetailCustomizationInstance::CreateLambda([SelfWeak]() -> TSharedRef<IDetailCustomization>
				{
					return MakeShared<SFancyMasterDetailPanelPrivate::FFancyInstancedObjectCustomization>(SelfWeak);
				}));
		}

		if (bForceRefresh || LastBoundInstancedObject.Get() != ElemObj)
		{
			LastBoundInstancedObject = ElemObj;
			InstancedObjectDetailView->SetObject(ElemObj, /*bForceRefresh*/ true);
		}

		bShowingInstancedObjectView = true;
		DetailAreaSwitcher->SetActiveWidgetIndex(1);
	}
	else
	{
		if (LastBoundInstancedObject.IsValid())
		{
			InstancedObjectDetailView->SetObject(nullptr);
		}
		LastBoundInstancedObject.Reset();
		bShowingInstancedObjectView = false;
		DetailAreaSwitcher->SetActiveWidgetIndex(0);
	}

	bIsSyncingInstancedView = false;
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
		BuildEntryDisplayTexts(ElementHandle, Index, Item->PrimaryTitle, Item->Subtitle);
		Item->DisplayLabel = FString::Printf(TEXT("[%d] %s"), Index, *Item->PrimaryTitle);
		AllItems.Add(Item);

		if (TrimmedFilter.IsEmpty()
			|| Item->DisplayLabel.Contains(TrimmedFilter, ESearchCase::IgnoreCase)
			|| Item->Subtitle.Contains(TrimmedFilter, ESearchCase::IgnoreCase))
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

void SFancyMasterDetailPanel::BuildEntryDisplayTexts(
	const TSharedPtr<IPropertyHandle>& ElementHandle,
	int32 Index,
	FString& OutPrimaryTitle,
	FString& OutSubtitle) const
{
	OutPrimaryTitle = TEXT("Entry");
	OutSubtitle.Reset();

	if (ElementHandle.IsValid() == false || ElementHandle->IsValidHandle() == false)
	{
		return;
	}

	if (ContainerSpec.Kind == EFancyContainerKind::Map)
	{
		TSharedPtr<IPropertyHandle> KeyHandle = ElementHandle->GetKeyHandle();
		const FString KeyText = SFancyMasterDetailPanelPrivate::ReadHandleDisplayString(KeyHandle);
		if (KeyText.IsEmpty() == false)
		{
			OutPrimaryTitle = KeyText;
			OutSubtitle = SFancyMasterDetailPanelPrivate::BuildSecondarySummaryFromChildren(ElementHandle, NAME_None);
			return;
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
				OutPrimaryTitle = ClassLabel.IsEmpty() ? ElemObj->GetClass()->GetName() : ClassLabel;
				OutSubtitle = SFancyMasterDetailPanelPrivate::BuildSecondarySummaryFromChildren(ElementHandle, NAME_None);
				if (OutSubtitle.IsEmpty())
				{
					OutSubtitle = ElemObj->GetClass()->GetName();
				}
			}
			else
			{
				OutPrimaryTitle = TEXT("None");
				OutSubtitle = TEXT("Empty instanced object");
			}
			return;
		}
	}

	if (ContainerSpec.TitlePropertyName.IsNone() == false)
	{
		TSharedPtr<IPropertyHandle> TitleHandle = ElementHandle->GetChildHandle(ContainerSpec.TitlePropertyName);
		const FString TitleText = SFancyMasterDetailPanelPrivate::ReadHandleDisplayString(TitleHandle);
		if (TitleText.IsEmpty() == false)
		{
			OutPrimaryTitle = TitleText;
			OutSubtitle = SFancyMasterDetailPanelPrivate::BuildSecondarySummaryFromChildren(ElementHandle, ContainerSpec.TitlePropertyName);
			return;
		}
	}

	const FString DirectText = SFancyMasterDetailPanelPrivate::ReadHandleDisplayString(ElementHandle);
	if (DirectText.IsEmpty() == false && DirectText.StartsWith(TEXT("(")) == false)
	{
		OutPrimaryTitle = DirectText;
		return;
	}

	OutSubtitle = SFancyMasterDetailPanelPrivate::BuildSecondarySummaryFromChildren(ElementHandle, NAME_None);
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
	TSharedRef<FFancyUIThemeBrushes> Brushes = ThemeBrushes.ToSharedRef();
	const int32 ItemIndex = Item.IsValid() ? Item->ElementIndex : INDEX_NONE;
	const FString TitleStr = Item.IsValid() ? Item->PrimaryTitle : FString();
	const FString SubStr = Item.IsValid() ? Item->Subtitle : FString();
	const FText IndexChipText = FText::FromString(FString::Printf(TEXT("#%d"), ItemIndex));

	return SNew(STableRow<TSharedPtr<FFancyMasterListItem>>, OwnerTable)
		.ShowSelection(false)
		.Padding(FMargin(0.0f, 1.5f))
		.OnDragDetected(this, &SFancyMasterDetailPanel::HandleRowDragDetected, ItemIndex)
		.OnCanAcceptDrop(this, &SFancyMasterDetailPanel::HandleRowCanAcceptDrop)
		.OnAcceptDrop(this, &SFancyMasterDetailPanel::HandleRowAcceptDrop)
		[
			SNew(SBorder)
			.BorderImage_Lambda([this, Brushes, ItemIndex]() -> const FSlateBrush*
			{
				return (SelectedIndex == ItemIndex) ? &Brushes->SelectedRowBrush : &Brushes->TransparentBrush;
			})
			.Padding(FMargin(0.0f))
			[
				SNew(SHorizontalBox)

				// 좌측 3px 선택 액센트 바
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.Padding(0.0f, 4.0f, 6.0f, 4.0f)
				[
					SNew(SBox)
					.WidthOverride(3.0f)
					[
						SNew(SBorder)
						.BorderImage_Lambda([this, Brushes, ItemIndex]() -> const FSlateBrush*
						{
							return (SelectedIndex == ItemIndex) ? &Brushes->AccentBarBrush : &Brushes->TransparentBrush;
						})
						.Padding(0.0f)
					]
				]

				// #N 모노스페이스 인덱스 필
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Top)
				.Padding(0.0f, 7.0f, 7.0f, 6.0f)
				[
					SNew(SBorder)
					.BorderImage_Lambda([this, Brushes, ItemIndex]() -> const FSlateBrush*
					{
						return (SelectedIndex == ItemIndex) ? &Brushes->IndexChipSelectedBrush : &Brushes->IndexChipBrush;
					})
					.Padding(FMargin(5.0f, 1.0f))
					[
						SNew(STextBlock)
						.Text(IndexChipText)
						.Font_Lambda([Brushes]() { return Brushes->GetMonoBadgeFont(); })
						.ColorAndOpacity_Lambda([this, Brushes, ItemIndex]()
						{
							return FSlateColor((SelectedIndex == ItemIndex)
								? FLinearColor::White
								: Brushes->CachedTheme.TextMutedColor);
						})
					]
				]

				// 2줄 텍스트 (굵은 타이틀 + 보조 요약)
				+ SHorizontalBox::Slot()
				.FillWidth(1.0f)
				.VAlign(VAlign_Center)
				.Padding(0.0f, 5.0f, 8.0f, 5.0f)
				[
					SNew(SVerticalBox)

					+ SVerticalBox::Slot()
					.AutoHeight()
					[
						SNew(STextBlock)
						.Text(FText::FromString(TitleStr))
						.Font_Lambda([this, Brushes, ItemIndex]()
						{
							return Brushes->GetBodyFont(SelectedIndex == ItemIndex);
						})
						.ColorAndOpacity_Lambda([Brushes]()
						{
							return FSlateColor(Brushes->CachedTheme.TextPrimaryColor);
						})
						.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
					]

					+ SVerticalBox::Slot()
					.AutoHeight()
					.Padding(0.0f, 1.0f, 0.0f, 0.0f)
					[
						SNew(STextBlock)
						.Visibility(SubStr.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible)
						.Text(FText::FromString(SubStr))
						.Font_Lambda([Brushes]() { return Brushes->GetSubtextFont(); })
						.ColorAndOpacity_Lambda([Brushes]()
						{
							return FSlateColor(Brushes->CachedTheme.TextMutedColor);
						})
						.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
					]
				]
			]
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
	SyncInstancedObjectDetailView(/*bForceRefresh*/ false);
	NotifySelectionToContext(/*bForceNotify*/ true);
	NotifyDataEdited();
}

void SFancyMasterDetailPanel::HandleInstancedObjectFinishedChangingProperties(const FPropertyChangedEvent& PropertyChangedEvent)
{
	if (UObject* Target = GetTargetObject())
	{
		if (Target->IsAsset())
		{
			Target->MarkPackageDirty();
		}
	}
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

	if (bIsRefreshingDetails || bIsSyncingInstancedView)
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
		SyncInstancedObjectDetailView(/*bForceRefresh*/ false);
	}
	NotifySelectionToContext(/*bForceNotify*/ true);
}

void SFancyMasterDetailPanel::HandleThemeChanged(const FFancyThemeData& NewTheme)
{
	if (bOwnsThemeBrushes && ThemeBrushes.IsValid())
	{
		ThemeBrushes->UpdateFromTheme(NewTheme);
	}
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
	return LOCTEXT("ArrayDupTip", "Duplicate the selected array element (Ctrl+D).");
}

FText SFancyMasterDetailPanel::GetCountChipText() const
{
	if (FilteredItems.Num() == AllItems.Num())
	{
		return FText::AsNumber(AllItems.Num());
	}
	return FText::Format(
		LOCTEXT("MasterFilteredCountFmt", "{0}/{1}"),
		FText::AsNumber(FilteredItems.Num()),
		FText::AsNumber(AllItems.Num()));
}

FText SFancyMasterDetailPanel::GetSelectedHeaderIndexText() const
{
	if (SelectedIndex >= 0 && AllItems.IsValidIndex(SelectedIndex))
	{
		return FText::FromString(FString::Printf(TEXT("#%d"), SelectedIndex));
	}
	return LOCTEXT("SelectedHeaderNoneIdx", "--");
}

FText SFancyMasterDetailPanel::GetSelectedHeaderTitleText() const
{
	if (AllItems.IsValidIndex(SelectedIndex) && AllItems[SelectedIndex].IsValid())
	{
		return FText::FromString(AllItems[SelectedIndex]->PrimaryTitle);
	}
	return LOCTEXT("SelectedHeaderNoneTitle", "No Entry Selected");
}

FText SFancyMasterDetailPanel::GetSelectedHeaderSubtitleText() const
{
	if (AllItems.IsValidIndex(SelectedIndex) && AllItems[SelectedIndex].IsValid())
	{
		return FText::FromString(AllItems[SelectedIndex]->Subtitle);
	}
	return FText::GetEmpty();
}

EVisibility SFancyMasterDetailPanel::GetSelectedHeaderSubtitleVisibility() const
{
	if (AllItems.IsValidIndex(SelectedIndex) && AllItems[SelectedIndex].IsValid() && AllItems[SelectedIndex]->Subtitle.IsEmpty() == false)
	{
		return EVisibility::Visible;
	}
	return EVisibility::Collapsed;
}

FReply SFancyMasterDetailPanel::HandleRowDragDetected(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent, int32 RowIndex)
{
	// 필터링 중에는 표시 인덱스와 실제 배열 인덱스가 비연속이므로 실수 방지를 위해 드래그 재정렬을 막는다.
	if (MouseEvent.IsMouseButtonDown(EKeys::LeftMouseButton) == false
		|| CanReorderElements() == false
		|| SearchFilterText.TrimStartAndEnd().IsEmpty() == false)
	{
		return FReply::Unhandled();
	}

	if (AllItems.IsValidIndex(RowIndex) == false || AllItems[RowIndex].IsValid() == false)
	{
		return FReply::Unhandled();
	}

	TWeakPtr<SFancyMasterDetailPanel> SelfWeak = StaticCastSharedRef<SFancyMasterDetailPanel>(AsShared());
	TSharedRef<SFancyMasterDetailPanelPrivate::FFancyMasterRowDragDropOp> DragOp =
		SFancyMasterDetailPanelPrivate::FFancyMasterRowDragDropOp::New(
			SelfWeak,
			RowIndex,
			AllItems[RowIndex]->PrimaryTitle,
			ThemeBrushes);
	return FReply::Handled().BeginDragDrop(DragOp);
}

TOptional<EItemDropZone> SFancyMasterDetailPanel::HandleRowCanAcceptDrop(
	const FDragDropEvent& DragDropEvent,
	EItemDropZone DropZone,
	TSharedPtr<FFancyMasterListItem> TargetItem)
{
	if (CanReorderElements() == false || SearchFilterText.TrimStartAndEnd().IsEmpty() == false || TargetItem.IsValid() == false)
	{
		return TOptional<EItemDropZone>();
	}

	TSharedPtr<SFancyMasterDetailPanelPrivate::FFancyMasterRowDragDropOp> DragOp =
		DragDropEvent.GetOperationAs<SFancyMasterDetailPanelPrivate::FFancyMasterRowDragDropOp>();
	if (DragOp.IsValid() == false || DragOp->OwnerPanelWeak.Pin().Get() != this)
	{
		return TOptional<EItemDropZone>();
	}

	const int32 SourceIndex = DragOp->SourceIndex;
	const int32 TargetIndex = TargetItem->ElementIndex;
	if (SourceIndex == TargetIndex)
	{
		return TOptional<EItemDropZone>();
	}

	EItemDropZone EffectiveZone = DropZone;
	if (EffectiveZone == EItemDropZone::OntoItem)
	{
		EffectiveZone = (SourceIndex < TargetIndex) ? EItemDropZone::BelowItem : EItemDropZone::AboveItem;
	}

	const int32 DestIndex = ComputeDropTargetIndex(SourceIndex, TargetIndex, EffectiveZone);
	if (DestIndex == SourceIndex || DestIndex < 0 || DestIndex >= GetElementCount())
	{
		return TOptional<EItemDropZone>();
	}

	return EffectiveZone;
}

FReply SFancyMasterDetailPanel::HandleRowAcceptDrop(
	const FDragDropEvent& DragDropEvent,
	EItemDropZone DropZone,
	TSharedPtr<FFancyMasterListItem> TargetItem)
{
	if (CanReorderElements() == false || SearchFilterText.TrimStartAndEnd().IsEmpty() == false || TargetItem.IsValid() == false)
	{
		return FReply::Unhandled();
	}

	TSharedPtr<SFancyMasterDetailPanelPrivate::FFancyMasterRowDragDropOp> DragOp =
		DragDropEvent.GetOperationAs<SFancyMasterDetailPanelPrivate::FFancyMasterRowDragDropOp>();
	if (DragOp.IsValid() == false || DragOp->OwnerPanelWeak.Pin().Get() != this)
	{
		return FReply::Unhandled();
	}

	const int32 SourceIndex = DragOp->SourceIndex;
	const int32 TargetIndex = TargetItem->ElementIndex;
	const int32 DestIndex = ComputeDropTargetIndex(SourceIndex, TargetIndex, DropZone);
	if (MoveElementToIndex(SourceIndex, DestIndex))
	{
		return FReply::Handled();
	}

	return FReply::Unhandled();
}

int32 SFancyMasterDetailPanel::ComputeDropTargetIndex(int32 SourceIndex, int32 TargetIndex, EItemDropZone DropZone) const
{
	if (DropZone == EItemDropZone::AboveItem)
	{
		return (SourceIndex < TargetIndex) ? (TargetIndex - 1) : TargetIndex;
	}
	if (DropZone == EItemDropZone::BelowItem)
	{
		return (SourceIndex < TargetIndex) ? TargetIndex : (TargetIndex + 1);
	}
	return TargetIndex;
}

EVisibility SFancyMasterDetailPanel::GetInstancedClassPickerVisibility() const
{
	if (ContainerSpec.bValueIsInstancedObject
		&& ContainerSpec.Kind == EFancyContainerKind::Array
		&& SelectedIndex >= 0
		&& SelectedIndex < GetElementCount())
	{
		return EVisibility::Visible;
	}
	return EVisibility::Collapsed;
}

EVisibility SFancyMasterDetailPanel::GetEmptyStateVisibility() const
{
	return (FilteredItems.Num() == 0) ? EVisibility::Visible : EVisibility::Collapsed;
}

EVisibility SFancyMasterDetailPanel::GetListVisibility() const
{
	return (FilteredItems.Num() > 0) ? EVisibility::Visible : EVisibility::Collapsed;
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
	if (CanReorderElements() == false)
	{
		return false;
	}
	const int32 TargetIndex = SelectedIndex + Delta;
	return SelectedIndex >= 0 && TargetIndex >= 0 && TargetIndex < GetElementCount();
}

bool SFancyMasterDetailPanel::CanReorderElements() const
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
	return true;
}

#undef LOCTEXT_NAMESPACE

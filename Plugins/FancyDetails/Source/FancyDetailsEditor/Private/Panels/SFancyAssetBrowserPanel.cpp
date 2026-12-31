#include "Panels/SFancyAssetBrowserPanel.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "Core/FancyDetailsContext.h"
#include "Core/FancyTheme.h"
#include "Modules/ModuleManager.h"
#include "Style/FancyUIPrimitives.h"
#include "Styling/AppStyle.h"
#include "UObject/Package.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SSearchBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Views/SListView.h"
#include "Widgets/Views/STableRow.h"

#define LOCTEXT_NAMESPACE "SFancyAssetBrowserPanel"

SFancyAssetBrowserPanel::~SFancyAssetBrowserPanel()
{
	if (Context.IsValid())
	{
		if (TargetChangedHandle.IsValid())
		{
			Context->OnTargetChangedEvent.Remove(TargetChangedHandle);
			TargetChangedHandle.Reset();
		}
		if (DataEditedHandle.IsValid())
		{
			Context->OnDataEditedEvent.Remove(DataEditedHandle);
			DataEditedHandle.Reset();
		}
		if (ThemeChangedHandle.IsValid())
		{
			Context->OnThemeChangedEvent.Remove(ThemeChangedHandle);
			ThemeChangedHandle.Reset();
		}
	}
}

void SFancyAssetBrowserPanel::Construct(const FArguments& InArgs)
{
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
		TargetChangedHandle = Context->OnTargetChangedEvent.AddSP(this, &SFancyAssetBrowserPanel::HandleTargetChanged);
		DataEditedHandle = Context->OnDataEditedEvent.AddSP(this, &SFancyAssetBrowserPanel::HandleDataEdited);
		if (bOwnsThemeBrushes)
		{
			ThemeChangedHandle = Context->OnThemeChangedEvent.AddSP(this, &SFancyAssetBrowserPanel::HandleThemeChanged);
		}
	}

	TSharedRef<FFancyUIThemeBrushes> Brushes = ThemeBrushes.ToSharedRef();

	ChildSlot
	[
		SNew(SBorder)
		.BorderImage(&Brushes->CardBrush)
		.Padding(0.0f)
		[
			SNew(SVerticalBox)

			// 상단 섹션 헤더 + 에셋 카운트 칩
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(9.0f, 7.0f)
			[
				SNew(SHorizontalBox)

				+ SHorizontalBox::Slot()
				.FillWidth(1.0f)
				.VAlign(VAlign_Center)
				[
					FancyUI::MakeZoneTag(Brushes, LOCTEXT("BrowserTitle", "SAME CLASS"))
				]

				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				[
					FancyUI::MakeCountChip(
						Brushes,
						TAttribute<FText>::CreateSP(this, &SFancyAssetBrowserPanel::GetCountChipText))
				]
			]

			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				FancyUI::MakeHorizontalDivider(Brushes)
			]

			// 검색 + 클래스명 + Dirty 토글 필
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(8.0f, 7.0f)
			[
				SNew(SVerticalBox)

				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.0f, 0.0f, 0.0f, 6.0f)
				[
					SAssignNew(SearchBox, SSearchBox)
					.HintText(LOCTEXT("AssetSearchHint", "Filter assets..."))
					.OnTextChanged(this, &SFancyAssetBrowserPanel::HandleSearchTextChanged)
				]

				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SNew(SHorizontalBox)

					+ SHorizontalBox::Slot()
					.FillWidth(1.0f)
					.VAlign(VAlign_Center)
					.Padding(0.0f, 0.0f, 4.0f, 0.0f)
					[
						SNew(STextBlock)
						.Text(this, &SFancyAssetBrowserPanel::GetClassLabelText)
						.Font_Lambda([Brushes]() { return Brushes->GetSubtextFont(); })
						.ColorAndOpacity_Lambda([Brushes]()
						{
							return FSlateColor(Brushes->CachedTheme.TextMutedColor);
						})
						.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
					]

					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					[
						SNew(SButton)
						.ButtonStyle(&Brushes->GhostButtonStyle)
						.ContentPadding(FMargin(0.0f))
						.ToolTipText(LOCTEXT("DirtyOnlyTip", "Show only assets with unsaved changes."))
						.OnClicked(this, &SFancyAssetBrowserPanel::HandleDirtyToggleClicked)
						[
							SNew(SBorder)
							.BorderImage_Lambda([this, Brushes]() -> const FSlateBrush*
							{
								return bDirtyOnly ? &Brushes->DirtyPillBrush : &Brushes->ElevatedChipBrush;
							})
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
									.Text(LOCTEXT("DirtyOnlyLabel", "Dirty"))
									.Font_Lambda([Brushes]() { return Brushes->GetSubtextFont(); })
									.ColorAndOpacity_Lambda([this, Brushes]()
									{
										return FSlateColor(bDirtyOnly
											? Brushes->CachedTheme.TextPrimaryColor
											: Brushes->CachedTheme.TextMutedColor);
									})
								]
							]
						]
					]
				]
			]

			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				FancyUI::MakeHorizontalDivider(Brushes)
			]

			// 에셋 리스트
			+ SVerticalBox::Slot()
			.FillHeight(1.0f)
			.Padding(4.0f, 4.0f)
			[
				SAssignNew(AssetListView, SListView<TSharedPtr<FFancyAssetBrowserEntry>>)
				.ListItemsSource(&FilteredEntries)
				.SelectionMode(ESelectionMode::Single)
				.OnGenerateRow(this, &SFancyAssetBrowserPanel::HandleGenerateRow)
				.OnSelectionChanged(this, &SFancyAssetBrowserPanel::HandleSelectionChanged)
			]
		]
	];

	RefreshAssetList();
}

void SFancyAssetBrowserPanel::RefreshAssetList()
{
	AllEntries.Reset();
	if (Context.IsValid() == false || Context->IsTargetAsset() == false)
	{
		ApplyFilters();
		return;
	}

	UObject* DisplayObj = Context->GetDisplayObject();
	if (IsValid(DisplayObj) == false)
	{
		ApplyFilters();
		return;
	}

	FAssetRegistryModule& AssetRegistryModule = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry"));
	FARFilter Filter;
	Filter.ClassPaths.Add(DisplayObj->GetClass()->GetClassPathName());
	Filter.bRecursiveClasses = true;

	TArray<FAssetData> FoundAssets;
	AssetRegistryModule.Get().GetAssets(Filter, FoundAssets);

	FoundAssets.Sort([](const FAssetData& A, const FAssetData& B)
	{
		return A.AssetName.LexicalLess(B.AssetName);
	});

	for (const FAssetData& AssetData : FoundAssets)
	{
		TSharedPtr<FFancyAssetBrowserEntry> Entry = MakeShared<FFancyAssetBrowserEntry>();
		Entry->AssetData = AssetData;
		Entry->AssetName = AssetData.AssetName.ToString();

		if (UObject* LoadedObj = AssetData.FastGetAsset(false))
		{
			if (const UPackage* Pkg = LoadedObj->GetOutermost())
			{
				Entry->bIsDirty = Pkg->IsDirty();
			}
		}

		Entry->DisplayName = Entry->bIsDirty
			? (Entry->AssetName + TEXT("*"))
			: Entry->AssetName;

		AllEntries.Add(Entry);
	}

	ApplyFilters();
}

void SFancyAssetBrowserPanel::SetSearchFilterText(const FString& InFilter)
{
	SearchFilterText = InFilter;
	ApplyFilters();
}

void SFancyAssetBrowserPanel::SetDirtyOnlyFilter(bool bDoFilterDirtyOnly)
{
	bDirtyOnly = bDoFilterDirtyOnly;
	ApplyFilters();
}

void SFancyAssetBrowserPanel::ApplyFilters()
{
	FilteredEntries.Reset();

	const FString Trimmed = SearchFilterText.TrimStartAndEnd();
	for (const TSharedPtr<FFancyAssetBrowserEntry>& Entry : AllEntries)
	{
		if (Entry.IsValid() == false)
		{
			continue;
		}
		if (bDirtyOnly && Entry->bIsDirty == false)
		{
			continue;
		}
		if (Trimmed.IsEmpty() == false && Entry->DisplayName.Contains(Trimmed, ESearchCase::IgnoreCase) == false)
		{
			continue;
		}
		FilteredEntries.Add(Entry);
	}

	if (AssetListView.IsValid())
	{
		AssetListView->RequestListRefresh();

		if (Context.IsValid() && IsValid(Context->GetDisplayObject()))
		{
			bIsSyncingSelection = true;
			const FSoftObjectPath TargetPath(Context->GetDisplayObject());
			for (const TSharedPtr<FFancyAssetBrowserEntry>& Entry : FilteredEntries)
			{
				if (Entry.IsValid() && Entry->AssetData.GetSoftObjectPath() == TargetPath)
				{
					AssetListView->SetSelection(Entry, ESelectInfo::Direct);
					break;
				}
			}
			bIsSyncingSelection = false;
		}
	}
}

void SFancyAssetBrowserPanel::HandleTargetChanged(UObject* NewTarget)
{
	RefreshAssetList();
}

void SFancyAssetBrowserPanel::HandleDataEdited()
{
	// 편집으로 현재 대상 패키지가 Dirty로 바뀐 경우 도트 상태를 동기화한다.
	for (const TSharedPtr<FFancyAssetBrowserEntry>& Entry : AllEntries)
	{
		if (Entry.IsValid() == false)
		{
			continue;
		}
		if (UObject* LoadedObj = Entry->AssetData.FastGetAsset(false))
		{
			if (const UPackage* Pkg = LoadedObj->GetOutermost())
			{
				Entry->bIsDirty = Pkg->IsDirty();
				Entry->DisplayName = Entry->bIsDirty ? (Entry->AssetName + TEXT("*")) : Entry->AssetName;
			}
		}
	}
	ApplyFilters();
}

void SFancyAssetBrowserPanel::HandleThemeChanged(const FFancyThemeData& NewTheme)
{
	if (bOwnsThemeBrushes && ThemeBrushes.IsValid())
	{
		ThemeBrushes->UpdateFromTheme(NewTheme);
	}
}

void SFancyAssetBrowserPanel::HandleSearchTextChanged(const FText& NewText)
{
	SetSearchFilterText(NewText.ToString());
}

FReply SFancyAssetBrowserPanel::HandleDirtyToggleClicked()
{
	SetDirtyOnlyFilter(bDirtyOnly == false);
	return FReply::Handled();
}

TSharedRef<ITableRow> SFancyAssetBrowserPanel::HandleGenerateRow(
	TSharedPtr<FFancyAssetBrowserEntry> Item,
	const TSharedRef<STableViewBase>& OwnerTable)
{
	TSharedRef<FFancyUIThemeBrushes> Brushes = ThemeBrushes.ToSharedRef();
	const FString NameText = Item.IsValid() ? Item->AssetName : FString();

	return SNew(STableRow<TSharedPtr<FFancyAssetBrowserEntry>>, OwnerTable)
		.ShowSelection(false)
		.Padding(FMargin(0.0f, 1.0f))
		[
			SNew(SBorder)
			.BorderImage_Lambda([this, Brushes, Item]() -> const FSlateBrush*
			{
				return IsEntrySelected(Item) ? &Brushes->SelectedRowBrush : &Brushes->TransparentBrush;
			})
			.Padding(FMargin(0.0f))
			[
				SNew(SBox)
				.HeightOverride(28.0f)
				[
					SNew(SHorizontalBox)

					// 좌측 2px 선택 액센트 바
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.Padding(0.0f, 4.0f, 6.0f, 4.0f)
					[
						SNew(SBox)
						.WidthOverride(2.5f)
						[
							SNew(SBorder)
							.BorderImage_Lambda([this, Brushes, Item]() -> const FSlateBrush*
							{
								return IsEntrySelected(Item) ? &Brushes->AccentBarBrush : &Brushes->TransparentBrush;
							})
							.Padding(0.0f)
						]
					]

					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					.Padding(0.0f, 0.0f, 6.0f, 0.0f)
					[
						SNew(SImage)
						.Image(FAppStyle::GetBrush(TEXT("Icons.Details")))
						.DesiredSizeOverride(FVector2D(12.0f, 12.0f))
						.ColorAndOpacity_Lambda([this, Brushes, Item]()
						{
							return FSlateColor(IsEntrySelected(Item)
								? Brushes->CachedTheme.AccentColor
								: Brushes->CachedTheme.TextMutedColor);
						})
					]

					+ SHorizontalBox::Slot()
					.FillWidth(1.0f)
					.VAlign(VAlign_Center)
					.Padding(0.0f, 0.0f, 6.0f, 0.0f)
					[
						SNew(STextBlock)
						.Text(FText::FromString(NameText))
						.Font_Lambda([this, Brushes, Item]()
						{
							return Brushes->GetBodyFont(IsEntrySelected(Item));
						})
						.ColorAndOpacity(this, &SFancyAssetBrowserPanel::GetRowTextColor, Item)
						.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
					]

					// 우측 주황 Dirty 도트
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					.Padding(0.0f, 0.0f, 8.0f, 0.0f)
					[
						SNew(SBox)
						.WidthOverride(6.0f)
						.HeightOverride(6.0f)
						.Visibility_Lambda([Item]()
						{
							return (Item.IsValid() && Item->bIsDirty) ? EVisibility::Visible : EVisibility::Collapsed;
						})
						[
							SNew(SBorder)
							.BorderImage(&Brushes->DirtyDotBrush)
							.Padding(0.0f)
						]
					]
				]
			]
		];
}

void SFancyAssetBrowserPanel::HandleSelectionChanged(TSharedPtr<FFancyAssetBrowserEntry> NewSelection, ESelectInfo::Type SelectInfo)
{
	if (bIsSyncingSelection || NewSelection.IsValid() == false || Context.IsValid() == false)
	{
		return;
	}

	if (UObject* LoadedObj = NewSelection->AssetData.GetAsset())
	{
		if (LoadedObj != Context->GetDisplayObject())
		{
			Context->SetTargetObject(LoadedObj);
		}
	}
}

bool SFancyAssetBrowserPanel::IsEntrySelected(TSharedPtr<FFancyAssetBrowserEntry> Item) const
{
	if (Item.IsValid() == false || Context.IsValid() == false)
	{
		return false;
	}
	UObject* DisplayObj = Context->GetDisplayObject();
	if (IsValid(DisplayObj) == false)
	{
		return false;
	}
	return Item->AssetData.GetSoftObjectPath() == FSoftObjectPath(DisplayObj);
}

FText SFancyAssetBrowserPanel::GetCountChipText() const
{
	if (FilteredEntries.Num() == AllEntries.Num())
	{
		return FText::AsNumber(AllEntries.Num());
	}
	return FText::Format(
		LOCTEXT("FilteredCountFmt", "{0}/{1}"),
		FText::AsNumber(FilteredEntries.Num()),
		FText::AsNumber(AllEntries.Num()));
}

FText SFancyAssetBrowserPanel::GetClassLabelText() const
{
	if (Context.IsValid() && IsValid(Context->GetDisplayObject()))
	{
		return FText::FromString(Context->GetDisplayObject()->GetClass()->GetName());
	}
	return FText::GetEmpty();
}

FSlateColor SFancyAssetBrowserPanel::GetRowTextColor(TSharedPtr<FFancyAssetBrowserEntry> Item) const
{
	if (ThemeBrushes.IsValid())
	{
		return FSlateColor(ThemeBrushes->CachedTheme.TextPrimaryColor);
	}
	return FSlateColor(FFancyThemeData::MakeDefaultDark().TextPrimaryColor);
}

#undef LOCTEXT_NAMESPACE

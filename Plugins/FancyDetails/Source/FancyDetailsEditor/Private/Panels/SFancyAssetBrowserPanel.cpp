#include "Panels/SFancyAssetBrowserPanel.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "Core/FancyDetailsContext.h"
#include "Core/FancyTheme.h"
#include "Modules/ModuleManager.h"
#include "Styling/AppStyle.h"
#include "UObject/Package.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SSearchBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Views/SListView.h"
#include "Widgets/Views/STableRow.h"

#define LOCTEXT_NAMESPACE "SFancyAssetBrowserPanel"

SFancyAssetBrowserPanel::~SFancyAssetBrowserPanel()
{
	if (Context.IsValid() && TargetChangedHandle.IsValid())
	{
		Context->OnTargetChangedEvent.Remove(TargetChangedHandle);
		TargetChangedHandle.Reset();
	}
}

void SFancyAssetBrowserPanel::Construct(const FArguments& InArgs)
{
	Context = InArgs._Context;

	if (Context.IsValid())
	{
		TargetChangedHandle = Context->OnTargetChangedEvent.AddSP(this, &SFancyAssetBrowserPanel::HandleTargetChanged);
	}

	ChildSlot
	[
		SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
		.BorderBackgroundColor(this, &SFancyAssetBrowserPanel::GetPanelBackgroundColor)
		.Padding(6.0f)
		[
			SNew(SVerticalBox)

			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.0f, 0.0f, 0.0f, 4.0f)
			[
				SNew(STextBlock)
				.Text(LOCTEXT("BrowserTitle", "Same Class Assets"))
				.ColorAndOpacity(this, &SFancyAssetBrowserPanel::GetRowTextColor)
			]

			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.0f, 0.0f, 0.0f, 4.0f)
			[
				SAssignNew(SearchBox, SSearchBox)
				.HintText(LOCTEXT("AssetSearchHint", "Filter assets..."))
				.OnTextChanged(this, &SFancyAssetBrowserPanel::HandleSearchTextChanged)
			]

			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.0f, 0.0f, 0.0f, 4.0f)
			[
				SNew(SCheckBox)
				.IsChecked(ECheckBoxState::Unchecked)
				.OnCheckStateChanged(this, &SFancyAssetBrowserPanel::HandleDirtyOnlyChanged)
				[
					SNew(STextBlock)
					.Text(LOCTEXT("DirtyOnlyLabel", "Dirty Only (*)"))
					.ColorAndOpacity(this, &SFancyAssetBrowserPanel::GetRowTextColor)
				]
			]

			+ SVerticalBox::Slot()
			.FillHeight(1.0f)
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

		if (UObject* LoadedObj = AssetData.FastGetAsset(false))
		{
			if (const UPackage* Pkg = LoadedObj->GetOutermost())
			{
				Entry->bIsDirty = Pkg->IsDirty();
			}
		}

		Entry->DisplayName = Entry->bIsDirty
			? (AssetData.AssetName.ToString() + TEXT("*"))
			: AssetData.AssetName.ToString();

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

void SFancyAssetBrowserPanel::HandleSearchTextChanged(const FText& NewText)
{
	SetSearchFilterText(NewText.ToString());
}

void SFancyAssetBrowserPanel::HandleDirtyOnlyChanged(ECheckBoxState NewState)
{
	SetDirtyOnlyFilter(NewState == ECheckBoxState::Checked);
}

TSharedRef<ITableRow> SFancyAssetBrowserPanel::HandleGenerateRow(
	TSharedPtr<FFancyAssetBrowserEntry> Item,
	const TSharedRef<STableViewBase>& OwnerTable)
{
	const FString TextStr = Item.IsValid() ? Item->DisplayName : FString();
	return SNew(STableRow<TSharedPtr<FFancyAssetBrowserEntry>>, OwnerTable)
		.Padding(FMargin(6.0f, 3.0f))
		[
			SNew(STextBlock)
			.Text(FText::FromString(TextStr))
			.ColorAndOpacity(this, &SFancyAssetBrowserPanel::GetRowTextColor)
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

FSlateColor SFancyAssetBrowserPanel::GetPanelBackgroundColor() const
{
	if (Context.IsValid())
	{
		return FSlateColor(Context->GetTheme().PanelBackgroundColor);
	}
	return FSlateColor(FFancyThemeData::MakeDefaultDark().PanelBackgroundColor);
}

FSlateColor SFancyAssetBrowserPanel::GetRowTextColor() const
{
	if (Context.IsValid())
	{
		return FSlateColor(Context->GetTheme().TextPrimaryColor);
	}
	return FSlateColor(FFancyThemeData::MakeDefaultDark().TextPrimaryColor);
}

#undef LOCTEXT_NAMESPACE

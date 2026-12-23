#include "Panels/SFancyDetailsWindow.h"

#include "Core/FancyPanelRegistry.h"
#include "Core/FancyTheme.h"
#include "DetailsViewStyleKey.h"
#include "FancyDetailsCoreModule.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "IDetailsView.h"
#include "Modules/ModuleManager.h"
#include "Panels/SFancyAssetBrowserPanel.h"
#include "Panels/SFancyCategoryDetailsPanel.h"
#include "Panels/SFancyMasterDetailPanel.h"
#include "PropertyEditorModule.h"
#include "Serialization/FancyStyleSheetSerializer.h"
#include "Styling/AppStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SComboButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "SFancyDetailsWindow"

namespace SFancyDetailsWindowPrivate
{
	constexpr float ValidationDebounceSeconds = 0.4f;
}

SFancyDetailsWindow::~SFancyDetailsWindow()
{
	CancelValidationDebounce();

	if (Context.IsValid())
	{
		if (LayoutChangedHandle.IsValid())
		{
			Context->OnLayoutChangedEvent.Remove(LayoutChangedHandle);
			LayoutChangedHandle.Reset();
		}
		if (ValidationUpdatedHandle.IsValid())
		{
			Context->OnValidationUpdatedEvent.Remove(ValidationUpdatedHandle);
			ValidationUpdatedHandle.Reset();
		}
	}
}

void SFancyDetailsWindow::Construct(const FArguments& InArgs)
{
	Context = MakeShared<FFancyDetailsContext>();
	Context->SetTargetObject(InArgs._TargetObject);

	bBrowserExpanded = Context->GetLayoutModel().bShowAssetBrowser && Context->IsTargetAsset();

	LayoutChangedHandle = Context->OnLayoutChangedEvent.AddSP(this, &SFancyDetailsWindow::HandleLayoutChanged);
	ValidationUpdatedHandle = Context->OnValidationUpdatedEvent.AddSP(this, &SFancyDetailsWindow::HandleValidationUpdated);

	SAssignNew(AssetBrowserPanel, SFancyAssetBrowserPanel)
		.Context(Context);

	ChildSlot
	[
		SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
		.BorderBackgroundColor(this, &SFancyDetailsWindow::GetShellBackgroundColor)
		.Padding(0.0f)
		[
			SNew(SVerticalBox)

			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(6.0f, 4.0f)
			[
				SNew(SHorizontalBox)

				+ SHorizontalBox::Slot()
				.AutoWidth()
				.Padding(0.0f, 0.0f, 4.0f, 0.0f)
				[
					SNew(SButton)
					.Visibility(this, &SFancyDetailsWindow::GetBrowserToggleVisibility)
					.Text(LOCTEXT("BrowserToggleBtn", "Assets"))
					.ToolTipText(LOCTEXT("BrowserToggleTip", "Toggle same-class asset browser drawer."))
					.OnClicked(this, &SFancyDetailsWindow::HandleToggleBrowserClicked)
				]

				+ SHorizontalBox::Slot()
				.AutoWidth()
				.Padding(0.0f, 0.0f, 4.0f, 0.0f)
				[
					SNew(SComboButton)
					.OnGetMenuContent(this, &SFancyDetailsWindow::BuildThemeMenuContent)
					.ButtonContent()
					[
						SNew(STextBlock)
						.Text(this, &SFancyDetailsWindow::GetCurrentThemeLabel)
					]
				]

				+ SHorizontalBox::Slot()
				.AutoWidth()
				.Padding(0.0f, 0.0f, 8.0f, 0.0f)
				[
					SNew(SButton)
					.Text(this, &SFancyDetailsWindow::GetDensityToggleLabel)
					.ToolTipText(LOCTEXT("DensityToggleTip", "Switch DetailsView density between Classic and Card."))
					.OnClicked(this, &SFancyDetailsWindow::HandleToggleDensityClicked)
				]

				+ SHorizontalBox::Slot()
				.FillWidth(1.0f)
				[
					SAssignNew(ActionFunctionBox, SHorizontalBox)
				]

				+ SHorizontalBox::Slot()
				.AutoWidth()
				.Padding(4.0f, 0.0f, 4.0f, 0.0f)
				[
					SNew(SButton)
					.Text(LOCTEXT("RevalidateBtn", "Revalidate"))
					.OnClicked(this, &SFancyDetailsWindow::HandleRevalidateClicked)
				]

				+ SHorizontalBox::Slot()
				.AutoWidth()
				[
					SNew(SButton)
					.Text(LOCTEXT("SaveStyleBtn", "Save Style"))
					.ToolTipText(LOCTEXT("SaveStyleTip", "Export current layout and theme to Saved/Config/FancyDetails/."))
					.OnClicked(this, &SFancyDetailsWindow::HandleSaveStyleClicked)
				]
			]

			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(6.0f, 0.0f, 6.0f, 4.0f)
			[
				SAssignNew(ValidationBannerHost, SBox)
				.Visibility(this, &SFancyDetailsWindow::GetValidationBannerVisibility)
			]

			+ SVerticalBox::Slot()
			.FillHeight(1.0f)
			[
				SNew(SHorizontalBox)

				+ SHorizontalBox::Slot()
				.AutoWidth()
				[
					SNew(SBox)
					.WidthOverride(220.0f)
					.Visibility(this, &SFancyDetailsWindow::GetBrowserDrawerVisibility)
					[
						AssetBrowserPanel.ToSharedRef()
					]
				]

				+ SHorizontalBox::Slot()
				.FillWidth(1.0f)
				[
					SNew(SVerticalBox)

					+ SVerticalBox::Slot()
					.AutoHeight()
					.Padding(6.0f, 2.0f)
					[
						SAssignNew(TabBarBox, SHorizontalBox)
					]

					+ SVerticalBox::Slot()
					.FillHeight(1.0f)
					[
						SAssignNew(ContentSwitcher, SWidgetSwitcher)
					]
				]
			]
		]
	];

	RebuildActionBar();
	RebuildValidationBanner();
	RebuildWorkspace();
}

void SFancyDetailsWindow::SetActiveTabIndex(int32 NewTabIndex)
{
	if (ContentSwitcher.IsValid() == false)
	{
		return;
	}

	const int32 TotalTabs = 1 + CategoryPanels.Num() + MasterDetailPanels.Num();
	if (TotalTabs <= 0)
	{
		return;
	}

	ActiveTabIndex = FMath::Clamp(NewTabIndex, 0, TotalTabs - 1);
	ContentSwitcher->SetActiveWidgetIndex(ActiveTabIndex);
}

TSharedPtr<SFancyMasterDetailPanel> SFancyDetailsWindow::GetMasterDetailPanel(int32 ContainerIndex) const
{
	if (MasterDetailPanels.IsValidIndex(ContainerIndex))
	{
		return MasterDetailPanels[ContainerIndex];
	}
	return nullptr;
}

bool SFancyDetailsWindow::IsBrowserVisible() const
{
	return bBrowserExpanded && Context.IsValid() && Context->IsTargetAsset();
}

void SFancyDetailsWindow::SetBrowserExpanded(bool bDoExpand)
{
	bBrowserExpanded = bDoExpand;
}

void SFancyDetailsWindow::ScheduleDebouncedValidation()
{
	CancelValidationDebounce();

	TWeakPtr<SFancyDetailsWindow> SelfWeak = StaticCastSharedRef<SFancyDetailsWindow>(AsShared());
	ValidationTickerHandle = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateLambda([SelfWeak](float DeltaTime) -> bool
		{
			if (TSharedPtr<SFancyDetailsWindow> Self = SelfWeak.Pin())
			{
				Self->ValidationTickerHandle.Reset();
				if (Self->Context.IsValid())
				{
					Self->Context->RunValidationNow();
				}
			}
			return false;
		}),
		SFancyDetailsWindowPrivate::ValidationDebounceSeconds);
}

void SFancyDetailsWindow::RebuildWorkspace()
{
	if (TabBarBox.IsValid() == false || ContentSwitcher.IsValid() == false || Context.IsValid() == false)
	{
		return;
	}

	TabBarBox->ClearChildren();
	while (ContentSwitcher->GetNumWidgets() > 0)
	{
		if (TSharedPtr<SWidget> Widget = ContentSwitcher->GetWidget(0))
		{
			ContentSwitcher->RemoveSlot(Widget.ToSharedRef());
		}
		else
		{
			break;
		}
	}

	CategoryPanels.Reset();
	MasterDetailPanels.Reset();
	AllDetailsView.Reset();

	UObject* Target = Context->GetTargetObject();
	const FFancyLayoutModel& Model = Context->GetLayoutModel();

	FPropertyEditorModule& PropertyEditorModule = FModuleManager::LoadModuleChecked<FPropertyEditorModule>(TEXT("PropertyEditor"));
	FDetailsViewArgs AllViewArgs;
	AllViewArgs.bUpdatesFromSelection = false;
	AllViewArgs.bLockable = false;
	AllViewArgs.bAllowSearch = true;
	AllViewArgs.bHideSelectionTip = true;
	AllViewArgs.NameAreaSettings = FDetailsViewArgs::HideNameArea;
	AllViewArgs.StyleKey = MakeShared<FDetailsViewStyleKey>(
		Model.bUseCardStyle ? FDetailsViewStyleKeys::Card() : FDetailsViewStyleKeys::Classic());

	AllDetailsView = PropertyEditorModule.CreateDetailView(AllViewArgs);
	AllDetailsView->OnFinishedChangingProperties().AddSP(this, &SFancyDetailsWindow::HandleAllDetailsFinishedChangingProperties);
	if (IsValid(Target))
	{
		AllDetailsView->SetObject(Target, /*bForceRefresh*/ true);
	}

	int32 NextTabIdx = 0;
	TabBarBox->AddSlot()
		.AutoWidth()
		.Padding(0.0f, 0.0f, 4.0f, 0.0f)
		[
			SNew(SButton)
			.ButtonColorAndOpacity(this, &SFancyDetailsWindow::GetTabButtonColor, NextTabIdx)
			.OnClicked(this, &SFancyDetailsWindow::HandleTabButtonClicked, NextTabIdx)
			[
				SNew(STextBlock)
				.Text(LOCTEXT("AllTabLabel", "All"))
			]
		];
	ContentSwitcher->AddSlot()
		[
			AllDetailsView.ToSharedRef()
		];
	++NextTabIdx;

	for (int32 CatIdx = 0; CatIdx < Model.CategoryTabs.Num(); ++CatIdx)
	{
		const FFancyCategoryTabSpec& TabSpec = Model.CategoryTabs[CatIdx];
		const int32 TabIdx = NextTabIdx++;

		TabBarBox->AddSlot()
			.AutoWidth()
			.Padding(0.0f, 0.0f, 4.0f, 0.0f)
			[
				SNew(SButton)
				.ButtonColorAndOpacity(this, &SFancyDetailsWindow::GetTabButtonColor, TabIdx)
				.OnClicked(this, &SFancyDetailsWindow::HandleTabButtonClicked, TabIdx)
				[
					SNew(STextBlock)
					.Text(TabSpec.DisplayName)
				]
			];

		FFancyPanelBuildArgs BuildArgs;
		BuildArgs.Context = Context;
		BuildArgs.PanelType = FName(TEXT("CategoryDetails"));
		BuildArgs.ItemIndex = CatIdx;

		TSharedPtr<SWidget> BuiltWidget = FFancyPanelRegistry::Get().CreatePanel(BuildArgs);
		TSharedPtr<SFancyCategoryDetailsPanel> CatPanel = StaticCastSharedPtr<SFancyCategoryDetailsPanel>(BuiltWidget);
		if (CatPanel.IsValid() == false)
		{
			CatPanel = SNew(SFancyCategoryDetailsPanel)
				.TargetObject(Target)
				.TabSpec(TabSpec)
				.Context(Context);
		}
		CatPanel->OnDataEditedEvent.BindSP(this, &SFancyDetailsWindow::HandleDataEdited);

		CategoryPanels.Add(CatPanel);
		ContentSwitcher->AddSlot()
			[
				CatPanel.ToSharedRef()
			];
	}

	const int32 FirstContainerTabIdx = NextTabIdx;
	for (int32 ContainerIdx = 0; ContainerIdx < Model.Containers.Num(); ++ContainerIdx)
	{
		const FFancyContainerSpec& Spec = Model.Containers[ContainerIdx];
		const int32 TabIdx = NextTabIdx++;

		TabBarBox->AddSlot()
			.AutoWidth()
			.Padding(0.0f, 0.0f, 4.0f, 0.0f)
			[
				SNew(SButton)
				.ButtonColorAndOpacity(this, &SFancyDetailsWindow::GetTabButtonColor, TabIdx)
				.OnClicked(this, &SFancyDetailsWindow::HandleTabButtonClicked, TabIdx)
				[
					SNew(STextBlock)
					.Text(Spec.DisplayName)
				]
			];

		FFancyPanelBuildArgs BuildArgs;
		BuildArgs.Context = Context;
		BuildArgs.PanelType = FName(TEXT("MasterDetail"));
		BuildArgs.ItemIndex = ContainerIdx;

		TSharedPtr<SWidget> BuiltWidget = FFancyPanelRegistry::Get().CreatePanel(BuildArgs);
		TSharedPtr<SFancyMasterDetailPanel> MasterPanel = StaticCastSharedPtr<SFancyMasterDetailPanel>(BuiltWidget);
		if (MasterPanel.IsValid() == false)
		{
			MasterPanel = SNew(SFancyMasterDetailPanel)
				.TargetObject(Target)
				.ContainerSpec(Spec)
				.Context(Context);
		}
		MasterPanel->OnDataEditedEvent.BindSP(this, &SFancyDetailsWindow::HandleDataEdited);

		MasterDetailPanels.Add(MasterPanel);
		ContentSwitcher->AddSlot()
			[
				MasterPanel.ToSharedRef()
			];
	}

	if (MasterDetailPanels.Num() > 0)
	{
		ActiveTabIndex = FirstContainerTabIdx;
	}
	else if (CategoryPanels.Num() > 0)
	{
		ActiveTabIndex = 1;
	}
	else
	{
		ActiveTabIndex = 0;
	}

	ContentSwitcher->SetActiveWidgetIndex(ActiveTabIndex);
}

void SFancyDetailsWindow::RebuildActionBar()
{
	if (ActionFunctionBox.IsValid() == false || Context.IsValid() == false)
	{
		return;
	}

	ActionFunctionBox->ClearChildren();

	const FFancyLayoutModel& Model = Context->GetLayoutModel();
	for (const FFancyActionFunctionSpec& ActionSpec : Model.ActionFunctions)
	{
		ActionFunctionBox->AddSlot()
			.AutoWidth()
			.Padding(0.0f, 0.0f, 4.0f, 0.0f)
			[
				SNew(SButton)
				.Text(ActionSpec.DisplayName)
				.ToolTipText(ActionSpec.ToolTip)
				.OnClicked(this, &SFancyDetailsWindow::HandleActionFunctionClicked, ActionSpec.FunctionName)
			];
	}
}

void SFancyDetailsWindow::RebuildValidationBanner()
{
	if (ValidationBannerHost.IsValid() == false || Context.IsValid() == false)
	{
		return;
	}

	const FFancyValidationSummary& Summary = Context->GetValidationSummary();
	const FFancyThemeData& Theme = Context->GetTheme();

	FLinearColor BannerColor = Theme.ValidBadgeColor;
	FString StatusPrefix = TEXT("Valid");

	if (Summary.Errors.Num() > 0 || Summary.Result == EDataValidationResult::Invalid)
	{
		BannerColor = Theme.ErrorBadgeColor;
		StatusPrefix = FString::Printf(TEXT("Invalid (%d error(s), %d warning(s))"), Summary.Errors.Num(), Summary.Warnings.Num());
	}
	else if (Summary.Warnings.Num() > 0)
	{
		BannerColor = Theme.WarningBadgeColor;
		StatusPrefix = FString::Printf(TEXT("Valid with %d warning(s)"), Summary.Warnings.Num());
	}
	else if (Summary.Result == EDataValidationResult::NotValidated)
	{
		BannerColor = Theme.PanelBackgroundColor;
		StatusPrefix = TEXT("Not Validated");
	}

	TSharedRef<SVerticalBox> LinesBox = SNew(SVerticalBox);
	LinesBox->AddSlot()
		.AutoHeight()
		[
			SNew(STextBlock)
			.Text(FText::FromString(StatusPrefix))
			.ColorAndOpacity(FLinearColor::White)
		];

	for (const FText& Err : Summary.Errors)
	{
		LinesBox->AddSlot()
			.AutoHeight()
			.Padding(8.0f, 1.0f, 0.0f, 0.0f)
			[
				SNew(STextBlock)
				.Text(FText::Format(LOCTEXT("ErrLineFmt", "[Error] {0}"), Err))
				.ColorAndOpacity(FLinearColor::White)
			];
	}

	for (const FText& Warn : Summary.Warnings)
	{
		LinesBox->AddSlot()
			.AutoHeight()
			.Padding(8.0f, 1.0f, 0.0f, 0.0f)
			[
				SNew(STextBlock)
				.Text(FText::Format(LOCTEXT("WarnLineFmt", "[Warning] {0}"), Warn))
				.ColorAndOpacity(FLinearColor::White)
			];
	}

	ValidationBannerHost->SetContent(
		SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
		.BorderBackgroundColor(BannerColor)
		.Padding(FMargin(8.0f, 4.0f))
		[
			LinesBox
		]);
}

void SFancyDetailsWindow::CancelValidationDebounce()
{
	if (ValidationTickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(ValidationTickerHandle);
		ValidationTickerHandle.Reset();
	}
}

TSharedRef<SWidget> SFancyDetailsWindow::BuildThemeMenuContent()
{
	FMenuBuilder MenuBuilder(/*bInShouldCloseWindowAfterMenuSelection*/ true, nullptr);

	for (const FFancyThemeData& Theme : FFancyThemeData::GetBuiltinThemes())
	{
		const FName ThemeName = Theme.ThemeName;
		MenuBuilder.AddMenuEntry(
			Theme.DisplayName,
			FText::Format(LOCTEXT("ThemeMenuItemTip", "Apply color theme '{0}'."), Theme.DisplayName),
			FSlateIcon(),
			FUIAction(FExecuteAction::CreateLambda([this, ThemeName]()
			{
				if (Context.IsValid())
				{
					Context->SetThemeByName(ThemeName);
					RebuildValidationBanner();
				}
			})));
	}

	return MenuBuilder.MakeWidget();
}

FText SFancyDetailsWindow::GetCurrentThemeLabel() const
{
	if (Context.IsValid())
	{
		return FText::Format(LOCTEXT("ThemeBtnFmt", "Theme: {0}"), Context->GetTheme().DisplayName);
	}
	return LOCTEXT("ThemeBtnFallback", "Theme");
}

FText SFancyDetailsWindow::GetDensityToggleLabel() const
{
	if (Context.IsValid() && Context->GetUseCardStyle())
	{
		return LOCTEXT("CardDensityLabel", "Style: Card");
	}
	return LOCTEXT("ClassicDensityLabel", "Style: Classic");
}

FReply SFancyDetailsWindow::HandleToggleBrowserClicked()
{
	bBrowserExpanded = (bBrowserExpanded == false);
	return FReply::Handled();
}

FReply SFancyDetailsWindow::HandleToggleDensityClicked()
{
	if (Context.IsValid())
	{
		Context->SetUseCardStyle(Context->GetUseCardStyle() == false);
	}
	return FReply::Handled();
}

FReply SFancyDetailsWindow::HandleRevalidateClicked()
{
	CancelValidationDebounce();
	if (Context.IsValid())
	{
		Context->RunValidationNow();
	}
	return FReply::Handled();
}

FReply SFancyDetailsWindow::HandleSaveStyleClicked()
{
	if (Context.IsValid())
	{
		FString SavedPath;
		if (FFancyStyleSheetSerializer::SaveLocalOverrideStyle(Context->GetLayoutModel(), &SavedPath))
		{
			UE_LOG(LogFancyDetails, Log, TEXT("[FancyDetails] 스타일 시트 저장 완료 | Path=%s"), *SavedPath);
		}
	}
	return FReply::Handled();
}

FReply SFancyDetailsWindow::HandleActionFunctionClicked(FName FunctionName)
{
	if (Context.IsValid())
	{
		Context->InvokeActionFunction(FunctionName);
	}
	return FReply::Handled();
}

FReply SFancyDetailsWindow::HandleTabButtonClicked(int32 TabIndex)
{
	SetActiveTabIndex(TabIndex);
	return FReply::Handled();
}

FSlateColor SFancyDetailsWindow::GetShellBackgroundColor() const
{
	if (Context.IsValid())
	{
		return FSlateColor(Context->GetTheme().ShellBackgroundColor);
	}
	return FSlateColor(FFancyThemeData::MakeDefaultDark().ShellBackgroundColor);
}

FSlateColor SFancyDetailsWindow::GetTabButtonColor(int32 TabIndex) const
{
	if (ActiveTabIndex == TabIndex && Context.IsValid())
	{
		return FSlateColor(Context->GetTheme().AccentColor);
	}
	return FSlateColor::UseStyle();
}

EVisibility SFancyDetailsWindow::GetBrowserToggleVisibility() const
{
	return (Context.IsValid() && Context->IsTargetAsset()) ? EVisibility::Visible : EVisibility::Collapsed;
}

EVisibility SFancyDetailsWindow::GetBrowserDrawerVisibility() const
{
	return IsBrowserVisible() ? EVisibility::Visible : EVisibility::Collapsed;
}

EVisibility SFancyDetailsWindow::GetValidationBannerVisibility() const
{
	if (Context.IsValid() == false || Context->GetLayoutModel().bShowValidationBanner == false)
	{
		return EVisibility::Collapsed;
	}
	const FFancyValidationSummary& Summary = Context->GetValidationSummary();
	return (Summary.HasIssues() || Summary.Result == EDataValidationResult::Invalid)
		? EVisibility::Visible
		: EVisibility::Collapsed;
}

void SFancyDetailsWindow::HandleLayoutChanged()
{
	RebuildActionBar();
	RebuildValidationBanner();
	RebuildWorkspace();
}

void SFancyDetailsWindow::HandleValidationUpdated(const FFancyValidationSummary& Summary)
{
	RebuildValidationBanner();
}

void SFancyDetailsWindow::HandleDataEdited()
{
	if (Context.IsValid())
	{
		Context->NotifyTargetEdited();
	}
	ScheduleDebouncedValidation();
}

void SFancyDetailsWindow::HandleAllDetailsFinishedChangingProperties(const FPropertyChangedEvent& PropertyChangedEvent)
{
	HandleDataEdited();
}

#undef LOCTEXT_NAMESPACE

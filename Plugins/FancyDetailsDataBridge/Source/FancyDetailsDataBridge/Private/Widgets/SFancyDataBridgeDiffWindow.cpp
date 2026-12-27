#include "Widgets/SFancyDataBridgeDiffWindow.h"

#include "DesktopPlatformModule.h"
#include "Framework/Application/SlateApplication.h"
#include "IDesktopPlatform.h"
#include "Misc/Paths.h"
#include "Styling/AppStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSeparator.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "SFancyDataBridgeDiffWindow"

void SFancyDataBridgeDiffWindow::Construct(const FArguments& InArgs)
{
	CurrentFilePath = InArgs._InitialFilePath;
	if (CurrentFilePath.IsEmpty())
	{
		CurrentFilePath = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("DataBridge") / TEXT("Export.json"));
	}

	ChildSlot
	[
		SNew(SBorder)
		.Padding(FMargin(10.0f))
		.BorderImage(FAppStyle::GetBrush(TEXT("ToolPanel.GroupBorder")))
		[
			SNew(SVerticalBox)

			// 1. 파일 선택 및 Dry-Run 실행 바
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.0f, 0.0f, 0.0f, 8.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.FillWidth(1.0f)
				.VAlign(VAlign_Center)
				[
					SAssignNew(FilePathTextBox, SEditableTextBox)
					.Text(FText::FromString(CurrentFilePath))
					.HintText(LOCTEXT("FilePathHint", "Path to databridge/1 JSON file..."))
					.OnTextChanged(this, &SFancyDataBridgeDiffWindow::HandleFilePathTextChanged)
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.Padding(6.0f, 0.0f, 0.0f, 0.0f)
				[
					SNew(SButton)
					.Text(LOCTEXT("BrowseBtn", "Browse..."))
					.OnClicked(this, &SFancyDataBridgeDiffWindow::HandleBrowseClicked)
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.Padding(6.0f, 0.0f, 0.0f, 0.0f)
				[
					SNew(SButton)
					.Text(LOCTEXT("RunDryRunBtn", "Run Dry-Run"))
					.OnClicked(this, &SFancyDataBridgeDiffWindow::HandleRunDryRunClicked)
				]
			]

			// 2. 상태 배너
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.0f, 0.0f, 0.0f, 8.0f)
			[
				SNew(SBorder)
				.Padding(FMargin(8.0f, 6.0f))
				.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
				.BorderBackgroundColor_Lambda([this]() { return FSlateColor(BannerColor); })
				[
					SAssignNew(BannerTextBlock, STextBlock)
					.Text(LOCTEXT("InitialBanner", "Select a databridge/1 JSON file and click 'Run Dry-Run' to rehearse changes safely."))
					.ColorAndOpacity(FLinearColor::White)
					.AutoWrapText(true)
				]
			]

			// 3. Plan 요약 + 필터
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.0f, 0.0f, 0.0f, 6.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.FillWidth(1.0f)
				.VAlign(VAlign_Center)
				[
					SAssignNew(PlanSummaryTextBlock, STextBlock)
					.Text(LOCTEXT("NoPlanSummary", "Plan: (not rehearsed)"))
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				[
					SNew(SBox)
					.WidthOverride(240.0f)
					[
						SAssignNew(FilterTextBox, SEditableTextBox)
						.HintText(LOCTEXT("FilterChangesHint", "Filter changes..."))
						.OnTextChanged(this, &SFancyDataBridgeDiffWindow::HandleFilterTextChanged)
					]
				]
			]

			// 4. 변경 목록 (OutChanges)
			+ SVerticalBox::Slot()
			.FillHeight(0.65f)
			.Padding(0.0f, 0.0f, 0.0f, 6.0f)
			[
				SNew(SBorder)
				.Padding(FMargin(6.0f))
				.BorderImage(FAppStyle::GetBrush(TEXT("ToolPanel.DarkGroupBorder")))
				[
					SNew(SScrollBox)
					+ SScrollBox::Slot()
					[
						SAssignNew(ChangesListBox, SVerticalBox)
					]
				]
			]

			// 5. 이슈 목록 (Errors / Warnings / Stale Reasons)
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.0f, 2.0f, 0.0f, 4.0f)
			[
				SNew(STextBlock)
				.Text(LOCTEXT("IssuesHeader", "Issues & Stale Checks"))
			]
			+ SVerticalBox::Slot()
			.FillHeight(0.35f)
			.Padding(0.0f, 0.0f, 0.0f, 8.0f)
			[
				SNew(SBorder)
				.Padding(FMargin(6.0f))
				.BorderImage(FAppStyle::GetBrush(TEXT("ToolPanel.DarkGroupBorder")))
				[
					SNew(SScrollBox)
					+ SScrollBox::Slot()
					[
						SAssignNew(IssuesListBox, SVerticalBox)
					]
				]
			]

			// 6. 하단 Commit 액션 바
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.FillWidth(1.0f)
				.VAlign(VAlign_Center)
				[
					SNew(STextBlock)
					.Text(LOCTEXT("CommitSafetyNote", "Commit runs inside one Undo transaction (Updates are Ctrl+Z undoable, assets remain unsaved/dirty)."))
					.AutoWrapText(true)
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.Padding(8.0f, 0.0f, 0.0f, 0.0f)
				[
					SNew(SButton)
					.Text(LOCTEXT("CommitBtn", "Commit Changes"))
					.IsEnabled_Lambda([this]() { return Session.CanCommit(); })
					.OnClicked(this, &SFancyDataBridgeDiffWindow::HandleCommitClicked)
				]
			]
		]
	];
}

void SFancyDataBridgeDiffWindow::SetFilePath(const FString& InFilePath, bool bDoRunDryRun)
{
	if (InFilePath.IsEmpty() == false)
	{
		const bool bPathChanged = CurrentFilePath.Equals(InFilePath, ESearchCase::CaseSensitive) == false;
		CurrentFilePath = InFilePath;
		if (FilePathTextBox.IsValid())
		{
			FilePathTextBox->SetText(FText::FromString(CurrentFilePath));
		}
		if (bPathChanged && bDoRunDryRun == false)
		{
			InvalidateSessionForPathChange();
		}
	}

	if (bDoRunDryRun && CurrentFilePath.IsEmpty() == false)
	{
		HandleRunDryRunClicked();
	}
}

void SFancyDataBridgeDiffWindow::HandleFilePathTextChanged(const FText& NewText)
{
	const FString NewPath = NewText.ToString();
	if (CurrentFilePath.Equals(NewPath, ESearchCase::CaseSensitive))
	{
		return;
	}

	CurrentFilePath = NewPath;
	// 파일 경로가 바뀌면 이전 파일의 Rehearse 세션을 즉시 무효화해 다른 파일이 잘못 Commit되는 것을 차단한다.
	InvalidateSessionForPathChange();
}

void SFancyDataBridgeDiffWindow::InvalidateSessionForPathChange()
{
	if (Session.GetIsRehearseSucceeded() == false
		&& Session.GetChanges().Num() == 0
		&& Session.GetRehearseContext().GetIssues().Num() == 0
		&& LastCommitStaleReasons.Num() == 0
		&& LastCommitIssues.Num() == 0)
	{
		return;
	}

	Session.Reset();
	LastCommitStaleReasons.Reset();
	LastCommitIssues.Reset();
	RefreshResultViews();
	SetBannerMessage(
		LOCTEXT("PathChangedBanner", "Input file path changed. Click 'Run Dry-Run' to rehearse the new file before Commit."),
		FLinearColor(0.25f, 0.28f, 0.34f, 1.0f));
}

FReply SFancyDataBridgeDiffWindow::HandleBrowseClicked()
{
	IDesktopPlatform* DesktopPlatform = FDesktopPlatformModule::Get();
	if (DesktopPlatform == nullptr)
	{
		return FReply::Handled();
	}

	const void* ParentWindowHandle = FSlateApplication::Get().FindBestParentWindowHandleForDialogs(AsShared());
	const FString DefaultDir = FPaths::GetPath(CurrentFilePath);
	TArray<FString> SelectedFiles;
	const bool bOpened = DesktopPlatform->OpenFileDialog(
		ParentWindowHandle,
		TEXT("Select DataBridge JSON"),
		DefaultDir,
		TEXT(""),
		TEXT("DataBridge JSON (*.json)|*.json|All Files (*.*)|*.*"),
		EFileDialogFlags::None,
		SelectedFiles);

	if (bOpened && SelectedFiles.Num() > 0)
	{
		SetFilePath(SelectedFiles[0], /*bDoRunDryRun*/ true);
	}

	return FReply::Handled();
}

FReply SFancyDataBridgeDiffWindow::HandleRunDryRunClicked()
{
	LastCommitStaleReasons.Reset();
	LastCommitIssues.Reset();

	const bool bOk = Session.RehearseFromFile(CurrentFilePath);
	RefreshResultViews();

	if (bOk)
	{
		SetBannerMessage(
			FText::Format(
				LOCTEXT("DryRunOkFmt", "Dry-Run OK: {0} change(s) ready to review. Snapshots locked against stale edits."),
				FText::AsNumber(Session.GetChanges().Num())),
			FLinearColor(0.14f, 0.46f, 0.24f, 1.0f));
	}
	else
	{
		SetBannerMessage(
			FText::Format(
				LOCTEXT("DryRunFailedFmt", "Dry-Run FAILED ({0} error(s)). Nothing was changed."),
				FText::AsNumber(Session.GetRehearseContext().GetErrorCount())),
			FLinearColor(0.68f, 0.18f, 0.18f, 1.0f));
	}

	return FReply::Handled();
}

FReply SFancyDataBridgeDiffWindow::HandleCommitClicked()
{
	LastCommitStaleReasons.Reset();
	LastCommitIssues.Reset();

	FDataBridgeContext CommitCtx;
	const bool bCommitted = Session.TryCommit(LastCommitStaleReasons, CommitCtx);
	LastCommitIssues = CommitCtx.GetIssues();

	RefreshResultViews();

	if (LastCommitStaleReasons.Num() > 0)
	{
		SetBannerMessage(
			LOCTEXT("CommitBlockedStale", "Commit BLOCKED: One or more target assets changed after Dry-Run. Click 'Run Dry-Run' to review fresh diffs."),
			FLinearColor(0.75f, 0.42f, 0.08f, 1.0f));
		return FReply::Handled();
	}

	if (bCommitted)
	{
		const int32 UpdatedCount = Session.GetPlan().Num(EDataBridgeImportAction::Update);
		const int32 CreatedCount = Session.GetPlan().Num(EDataBridgeImportAction::Create);
		SetBannerMessage(
			FText::Format(
				LOCTEXT("CommitOkFmt", "Commit OK: {0} updated (Ctrl+Z to undo), {1} created (not undoable). Assets are dirty and not auto-saved."),
				FText::AsNumber(UpdatedCount),
				FText::AsNumber(CreatedCount)),
			FLinearColor(0.14f, 0.46f, 0.24f, 1.0f));
	}
	else
	{
		SetBannerMessage(
			LOCTEXT("CommitFailed", "Commit FAILED and rolled back. Check Issues below."),
			FLinearColor(0.68f, 0.18f, 0.18f, 1.0f));
	}

	return FReply::Handled();
}

void SFancyDataBridgeDiffWindow::HandleFilterTextChanged(const FText& NewText)
{
	FilterKeyword = NewText.ToString().TrimStartAndEnd();
	RefreshResultViews();
}

void SFancyDataBridgeDiffWindow::RefreshResultViews()
{
	if (PlanSummaryTextBlock.IsValid())
	{
		if (Session.GetIsRehearseSucceeded() == false)
		{
			PlanSummaryTextBlock->SetText(LOCTEXT("NoPlanSummary", "Plan: (not rehearsed)"));
		}
		else
		{
			const FDataBridgeImportPlan& Plan = Session.GetPlan();
			PlanSummaryTextBlock->SetText(FText::Format(
				LOCTEXT("PlanSummaryFmt", "Plan: {0} Update(s), {1} Create(s) | {2} Change line(s)"),
				FText::AsNumber(Plan.Num(EDataBridgeImportAction::Update)),
				FText::AsNumber(Plan.Num(EDataBridgeImportAction::Create)),
				FText::AsNumber(Session.GetChanges().Num())));
		}
	}

	if (ChangesListBox.IsValid())
	{
		ChangesListBox->ClearChildren();
		int32 ShownCount = 0;
		for (const FString& Line : Session.GetChanges())
		{
			if (FilterKeyword.IsEmpty() == false && Line.Contains(FilterKeyword, ESearchCase::IgnoreCase) == false)
			{
				continue;
			}

			ChangesListBox->AddSlot()
				.AutoHeight()
				.Padding(0.0f, 1.5f)
				[
					SNew(STextBlock)
					.Text(FText::FromString(Line))
					.AutoWrapText(true)
				];
			++ShownCount;
		}

		if (ShownCount == 0)
		{
			ChangesListBox->AddSlot()
				.AutoHeight()
				.Padding(0.0f, 2.0f)
				[
					SNew(STextBlock)
					.Text(Session.GetChanges().Num() == 0
						? LOCTEXT("NoChangesLine", "(No property changes)")
						: LOCTEXT("NoFilteredChangesLine", "(No changes matching filter)"))
					.ColorAndOpacity(FLinearColor(0.62f, 0.64f, 0.68f, 1.0f))
				];
		}
	}

	if (IssuesListBox.IsValid())
	{
		IssuesListBox->ClearChildren();

		int32 TotalIssueLines = 0;
		for (const FString& Reason : LastCommitStaleReasons)
		{
			IssuesListBox->AddSlot()
				.AutoHeight()
				.Padding(0.0f, 2.0f)
				[
					SNew(STextBlock)
					.Text(FText::FromString(TEXT("[Stale] ") + Reason))
					.ColorAndOpacity(FLinearColor(1.0f, 0.65f, 0.2f, 1.0f))
					.AutoWrapText(true)
				];
			++TotalIssueLines;
		}

		for (const FDataBridgeIssue& Issue : LastCommitIssues)
		{
			const FLinearColor IssueColor = (Issue.Severity == EDataBridgeSeverity::Error)
				? FLinearColor(1.0f, 0.35f, 0.35f, 1.0f)
				: FLinearColor(1.0f, 0.82f, 0.3f, 1.0f);
			IssuesListBox->AddSlot()
				.AutoHeight()
				.Padding(0.0f, 2.0f)
				[
					SNew(STextBlock)
					.Text(FText::FromString(Issue.ToString()))
					.ColorAndOpacity(IssueColor)
					.AutoWrapText(true)
				];
			++TotalIssueLines;
		}

		for (const FDataBridgeIssue& Issue : Session.GetRehearseContext().GetIssues())
		{
			const FLinearColor IssueColor = (Issue.Severity == EDataBridgeSeverity::Error)
				? FLinearColor(1.0f, 0.35f, 0.35f, 1.0f)
				: FLinearColor(1.0f, 0.82f, 0.3f, 1.0f);
			IssuesListBox->AddSlot()
				.AutoHeight()
				.Padding(0.0f, 2.0f)
				[
					SNew(STextBlock)
					.Text(FText::FromString(Issue.ToString()))
					.ColorAndOpacity(IssueColor)
					.AutoWrapText(true)
				];
			++TotalIssueLines;
		}

		if (TotalIssueLines == 0)
		{
			IssuesListBox->AddSlot()
				.AutoHeight()
				.Padding(0.0f, 2.0f)
				[
					SNew(STextBlock)
					.Text(LOCTEXT("NoIssuesLine", "(No issues)"))
					.ColorAndOpacity(FLinearColor(0.62f, 0.64f, 0.68f, 1.0f))
				];
		}
	}
}

void SFancyDataBridgeDiffWindow::SetBannerMessage(const FText& Message, const FLinearColor& Color)
{
	BannerColor = Color;
	if (BannerTextBlock.IsValid())
	{
		BannerTextBlock->SetText(Message);
	}
}

#undef LOCTEXT_NAMESPACE

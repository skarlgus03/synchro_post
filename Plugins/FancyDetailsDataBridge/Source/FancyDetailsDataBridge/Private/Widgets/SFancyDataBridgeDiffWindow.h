#pragma once

#include "CoreMinimal.h"
#include "FancyDataBridgeDryRunSession.h"
#include "Widgets/SCompoundWidget.h"

class SEditableTextBox;
class SScrollBox;
class STextBlock;
class SVerticalBox;

/**
 * DataBridge Rehearse(Dry-Run) 결과 검토 및 Stale 차단 Commit을 수행하는 경량 리뷰 UI.
 * 1차 스펙: Plan 요약 + OutChanges 문자열 목록(검색 필터) + Issues 목록 + Commit 직전 Stale 스냅샷 재검증.
 */
class SFancyDataBridgeDiffWindow : public SCompoundWidget
{
	// ========================================= FUNCTIONS ========================================
public:
	SLATE_BEGIN_ARGS(SFancyDataBridgeDiffWindow)
		: _InitialFilePath()
	{}
		SLATE_ARGUMENT(FString, InitialFilePath)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	void SetFilePath(const FString& InFilePath, bool bDoRunDryRun = false);
	bool CanCommitCurrentSession() const { return Session.CanCommit(); }

private:
	void HandleFilePathTextChanged(const FText& NewText);
	FReply HandleBrowseClicked();
	FReply HandleRunDryRunClicked();
	FReply HandleCommitClicked();
	void HandleFilterTextChanged(const FText& NewText);

	void InvalidateSessionForPathChange();
	void RefreshResultViews();
	void SetBannerMessage(const FText& Message, const FLinearColor& Color);

	// ======================================== PROPERTIES ========================================
private:
	FFancyDataBridgeDryRunSession Session;
	FString CurrentFilePath;
	FString FilterKeyword;
	TArray<FString> LastCommitStaleReasons;
	TArray<FDataBridgeIssue> LastCommitIssues;

	TSharedPtr<SEditableTextBox> FilePathTextBox;
	TSharedPtr<SEditableTextBox> FilterTextBox;
	TSharedPtr<STextBlock> BannerTextBlock;
	TSharedPtr<STextBlock> PlanSummaryTextBlock;
	TSharedPtr<SVerticalBox> ChangesListBox;
	TSharedPtr<SVerticalBox> IssuesListBox;

	FLinearColor BannerColor = FLinearColor(0.25f, 0.28f, 0.34f, 1.0f);
};

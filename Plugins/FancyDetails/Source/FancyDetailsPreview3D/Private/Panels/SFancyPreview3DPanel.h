#pragma once

#include "CoreMinimal.h"
#include "Core/FancyLayoutModel.h"
#include "Core/FancyPanelRegistry.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"

class FFancyDetailsContext;
class SBox;
class SFancyPreview3DViewport;
class USkeletalMesh;
struct FFancyThemeData;

/**
 * 대상 UObject 및 현재 선택된 Master-Detail 항목의 3D/Anim/Actor/Niagara 리소스를 자동 감지해
 * FAdvancedPreviewScene + SEditorViewport로 표시하는 패널.
 * - 지연 생성(Lazy Init): bIsPanelShown == true이고 3D 항목이 1개 이상일 때만 Viewport/Scene을 생성한다.
 * - 온디맨드 로드: TSoftObjectPtr / TSoftClassPtr는 표시 중이고 선택된 1개 항목만 로드한다.
 */
class SFancyPreview3DPanel : public SCompoundWidget, public IFancyPreviewPanelControl
{
	// ========================================== EVENTS ==========================================
public:
	FSimpleMulticastDelegate OnPreviewItemsUpdatedEvent;

	// ========================================= FUNCTIONS ========================================
public:
	SLATE_BEGIN_ARGS(SFancyPreview3DPanel)
	{}
		SLATE_ARGUMENT(TSharedPtr<FFancyDetailsContext>, Context)
	SLATE_END_ARGS()

	virtual ~SFancyPreview3DPanel() override;

	void Construct(const FArguments& InArgs);

	//~ IFancyPreviewPanelControl interface
	virtual void RefreshItems() override;
	virtual void SetPanelShown(bool bDoShow) override;
	virtual bool IsPanelShown() const override { return bIsPanelShown; }
	virtual int32 GetPreviewItemCount() const override { return PreviewItems.Num(); }
	virtual bool HasPreviewItems() const override { return PreviewItems.Num() > 0; }
	virtual bool HasPrimaryPreviewItem() const override;
	virtual FSimpleMulticastDelegate& OnPreviewItemsUpdated() override { return OnPreviewItemsUpdatedEvent; }
	//~ End of IFancyPreviewPanelControl interface

	int32 GetSelectedPreviewIndex() const { return SelectedItemIndex; }
	const FFancyResolvedPreview3DItem* GetPreviewItem(int32 Index) const;

	void SelectPreviewItem(int32 Index);
	bool LoadSoftItemAt(int32 Index);

	/** 테스트·진단용 접근자 */
	bool IsViewportInitialized() const { return ViewportWidget.IsValid(); }
	TSharedPtr<SFancyPreview3DViewport> GetViewportWidget() const { return ViewportWidget; }

	static FString BuildMetadataText(const FFancyResolvedPreview3DItem& Item);

private:
	void EnsureViewportCreated();
	void RebuildContent();
	void ApplySelectedItemToViewport();
	USkeletalMesh* FindCompanionSkeletalMesh(const FFancyResolvedPreview3DItem& AnimItem) const;

	void HandleTargetChanged(UObject* NewTarget);
	void HandleLayoutChanged();
	void HandleSelectionChanged(FName ContainerPath, int32 ElementIndex);
	void HandleDataEdited();
	void HandleThemeChanged(const FFancyThemeData& NewTheme);

	FReply HandleItemButtonClicked(int32 ItemIndex);
	FReply HandleResetCameraClicked();
	FReply HandleToggleFloorClicked();
	FReply HandleBrowseSelectedClicked();
	FReply HandleLoadSelectedClicked();
	FReply HandleTogglePlaybackClicked();
	FReply HandleToggleLoopClicked();
	FReply HandleReplayNiagaraClicked();
	void HandleScrubValueChanged(float NormalizedValue);

	float GetScrubNormalizedValue() const;
	FText GetAnimationTimeText() const;
	FText GetPlayPauseButtonText() const;
	FText GetLoopButtonText() const;
	FText GetFloorButtonText() const;

	FSlateColor GetPanelBackgroundColor() const;
	FSlateColor GetItemButtonBorderColor(int32 ItemIndex) const;
	FSlateColor GetTextPrimaryColor() const;
	FSlateColor GetTextMutedColor() const;

	// ======================================== PROPERTIES ========================================
private:
	TSharedPtr<FFancyDetailsContext> Context;
	TSharedPtr<SBox> ContentHost;
	TSharedPtr<SBox> ItemSelectorHost;
	TSharedPtr<SBox> ViewportStageHost;
	TSharedPtr<SBox> PlaybackControlsHost;
	TSharedPtr<SBox> MetadataHost;

	TSharedPtr<SFancyPreview3DViewport> ViewportWidget;

	TArray<FFancyResolvedPreview3DItem> PreviewItems;
	int32 SelectedItemIndex = INDEX_NONE;
	bool bIsPanelShown = false;
	bool bNeedsContentRebuild = true;

	bool bHasAppliedPreview = false;
	EFancyPreviewResourceKind AppliedResourceKind = EFancyPreviewResourceKind::StaticMesh;
	TWeakObjectPtr<UObject> AppliedPrimaryObject;
	TWeakObjectPtr<USkeletalMesh> AppliedCompanionMesh;

	FDelegateHandle TargetChangedHandle;
	FDelegateHandle LayoutChangedHandle;
	FDelegateHandle SelectionChangedHandle;
	FDelegateHandle DataEditedHandle;
	FDelegateHandle ThemeChangedHandle;
};

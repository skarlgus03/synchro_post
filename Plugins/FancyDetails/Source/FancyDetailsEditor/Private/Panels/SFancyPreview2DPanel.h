#pragma once

#include "CoreMinimal.h"
#include "Core/FancyLayoutModel.h"
#include "Core/FancyPanelRegistry.h"
#include "UObject/GCObject.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"

class FAssetThumbnail;
class FFancyDetailsContext;
class SBox;
class SScrollBox;
struct FFancyThemeData;

/**
 * 대상 UObject 및 현재 선택된 Master-Detail 항목의 2D 리소스(UTexture2D, UMaterialInterface, FSlateBrush)를
 * 자동 감지해 단일 확대 프리뷰(1개) 또는 갤러리 그리드 + 클릭 확대(2개 이상)로 보여주는 패널.
 * - TSoftObjectPtr 온디맨드 로드: bIsPanelShown == true이고 해당 항목이 선택(확대)됐을 때만 로드한다.
 * - FGCObject로 활성 FSlateBrush의 ResourceObject를 GC로부터 안전하게 보호한다.
 */
class SFancyPreview2DPanel : public SCompoundWidget, public FGCObject, public IFancyPreviewPanelControl
{
	// ========================================== EVENTS ==========================================
public:
	/** 프리뷰 가능 항목 유무가 변경되거나 갱신됐을 때 발행된다 (창의 자동 숨김 연동용). */
	FSimpleMulticastDelegate OnPreviewItemsUpdatedEvent;

	// ========================================= FUNCTIONS ========================================
public:
	SLATE_BEGIN_ARGS(SFancyPreview2DPanel)
	{}
		SLATE_ARGUMENT(TSharedPtr<FFancyDetailsContext>, Context)
	SLATE_END_ARGS()

	virtual ~SFancyPreview2DPanel() override;

	void Construct(const FArguments& InArgs);

	//~ FGCObject interface
	virtual void AddReferencedObjects(FReferenceCollector& Collector) override;
	virtual FString GetReferencerName() const override { return TEXT("SFancyPreview2DPanel"); }
	//~ End of FGCObject interface

	//~ IFancyPreviewPanelControl interface
	virtual void RefreshItems() override;

	/** 패널이 실제로 화면에 표시되고 있는지 설정한다. false면 TSoftObjectPtr를 절대 로드하지 않는다. */
	virtual void SetPanelShown(bool bDoShow) override;
	virtual bool IsPanelShown() const override { return bIsPanelShown; }

	virtual int32 GetPreviewItemCount() const override { return PreviewItems.Num(); }
	virtual bool HasPreviewItems() const override { return PreviewItems.Num() > 0; }
	virtual bool HasPrimaryPreviewItem() const override;
	virtual FSimpleMulticastDelegate& OnPreviewItemsUpdated() override { return OnPreviewItemsUpdatedEvent; }
	//~ End of IFancyPreviewPanelControl interface

	bool IsGalleryMode() const { return PreviewItems.Num() >= 2; }

	int32 GetSelectedPreviewIndex() const { return SelectedItemIndex; }
	const FFancyResolvedPreview2DItem* GetPreviewItem(int32 Index) const;

	/** 프리뷰 항목을 선택한다. 패널이 표시 중이고 미로드 SoftObject면 온디맨드 로드한다. */
	void SelectPreviewItem(int32 Index);

	/** 지정 인덱스의 미로드 SoftObject를 명시적으로 온디맨드 로드한다. */
	bool LoadSoftItemAt(int32 Index);

	void SetCheckerboardEnabled(bool bDoEnable);
	bool GetCheckerboardEnabled() const { return bUseCheckerboardBackground; }

	static FString BuildMetadataText(const FFancyResolvedPreview2DItem& Item);

	/** 테스트·디버그용: 전체 위젯 재구성 횟수 (스크롤 보존 및 숨김 지연 검증용). */
	int32 GetFullRebuildCount() const { return FullRebuildCount; }

private:
	void RebuildContent();
	void RebuildSelectedStageOnly();
	TSharedRef<SWidget> BuildSelectedStageWidget(const FFancyResolvedPreview2DItem& SelectedItem);
	TSharedRef<SWidget> BuildPreviewVisualWidget(
		const FFancyResolvedPreview2DItem& Item,
		bool bIsThumbnailCard,
		TArray<TSharedPtr<FSlateBrush>>& OutBrushes,
		TArray<TSharedPtr<FAssetThumbnail>>& OutThumbnails);
	TSharedRef<SWidget> BuildGalleryCardWidget(int32 ItemIndex);

	void HandleTargetChanged(UObject* NewTarget);
	void HandleLayoutChanged();
	void HandleSelectionChanged(FName ContainerPath, int32 ElementIndex);
	void HandleDataEdited();
	void HandleThemeChanged(const FFancyThemeData& NewTheme);

	FReply HandleToggleCheckerboardClicked();
	FReply HandleCardClicked(int32 CardIndex);
	FReply HandleLoadSelectedClicked();
	FReply HandleBrowseSelectedClicked();

	FSlateColor GetPanelBackgroundColor() const;
	FSlateColor GetGalleryCardBorderColor(int32 CardIndex) const;
	FSlateColor GetTextPrimaryColor() const;
	FSlateColor GetTextMutedColor() const;

	// ======================================== PROPERTIES ========================================
private:
	TSharedPtr<FFancyDetailsContext> Context;
	TSharedPtr<SBox> ContentHost;
	TSharedPtr<SBox> SelectedStageHost;
	TSharedPtr<SScrollBox> GalleryScrollBox;

	TArray<FFancyResolvedPreview2DItem> PreviewItems;
	TArray<TSharedPtr<FSlateBrush>> StageBrushes;
	TArray<TSharedPtr<FAssetThumbnail>> StageThumbnails;
	TArray<TSharedPtr<FSlateBrush>> GalleryBrushes;
	TArray<TSharedPtr<FAssetThumbnail>> GalleryThumbnails;

	int32 SelectedItemIndex = INDEX_NONE;
	int32 FullRebuildCount = 0;
	bool bIsPanelShown = false;
	bool bNeedsContentRebuild = true;
	bool bUseCheckerboardBackground = true;

	FDelegateHandle TargetChangedHandle;
	FDelegateHandle LayoutChangedHandle;
	FDelegateHandle SelectionChangedHandle;
	FDelegateHandle DataEditedHandle;
	FDelegateHandle ThemeChangedHandle;
};

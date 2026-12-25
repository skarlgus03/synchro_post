#include "Panels/SFancyPreview2DPanel.h"

#include "AssetThumbnail.h"
#include "Core/FancyDetailsContext.h"
#include "Core/FancyPropertyAnalyzer.h"
#include "Core/FancyTheme.h"
#include "Editor.h"
#include "Engine/Texture2D.h"
#include "Materials/Material.h"
#include "Materials/MaterialInterface.h"
#include "PixelFormat.h"
#include "Styling/AppStyle.h"
#include "Styling/CoreStyle.h"
#include "ThumbnailRendering/ThumbnailManager.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "SFancyPreview2DPanel"

namespace SFancyPreview2DPanelPrivate
{
	constexpr uint32 LargeThumbnailSize = 256;
	constexpr uint32 CardThumbnailSize = 72;

	FString GetMaterialDomainDisplayString(const UMaterialInterface* MaterialInterface)
	{
		if (MaterialInterface == nullptr)
		{
			return TEXT("Unknown");
		}
		if (MaterialInterface->IsUIMaterial())
		{
			return TEXT("UI");
		}
		const UMaterial* BaseMat = MaterialInterface->GetMaterial();
		if (BaseMat == nullptr)
		{
			return TEXT("Material");
		}
		switch (BaseMat->MaterialDomain)
		{
		case MD_Surface:
			return TEXT("Surface");
		case MD_DeferredDecal:
			return TEXT("DeferredDecal");
		case MD_LightFunction:
			return TEXT("LightFunction");
		case MD_Volume:
			return TEXT("Volume");
		case MD_PostProcess:
			return TEXT("PostProcess");
		case MD_UI:
			return TEXT("UI");
		default:
			return TEXT("Material");
		}
	}
}

SFancyPreview2DPanel::~SFancyPreview2DPanel()
{
	if (Context.IsValid())
	{
		if (TargetChangedHandle.IsValid())
		{
			Context->OnTargetChangedEvent.Remove(TargetChangedHandle);
			TargetChangedHandle.Reset();
		}
		if (LayoutChangedHandle.IsValid())
		{
			Context->OnLayoutChangedEvent.Remove(LayoutChangedHandle);
			LayoutChangedHandle.Reset();
		}
		if (SelectionChangedHandle.IsValid())
		{
			Context->OnSelectionChangedEvent.Remove(SelectionChangedHandle);
			SelectionChangedHandle.Reset();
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

	StageBrushes.Empty();
	StageThumbnails.Empty();
	GalleryBrushes.Empty();
	GalleryThumbnails.Empty();
}

void SFancyPreview2DPanel::Construct(const FArguments& InArgs)
{
	Context = InArgs._Context;

	if (Context.IsValid())
	{
		TargetChangedHandle = Context->OnTargetChangedEvent.AddSP(this, &SFancyPreview2DPanel::HandleTargetChanged);
		LayoutChangedHandle = Context->OnLayoutChangedEvent.AddSP(this, &SFancyPreview2DPanel::HandleLayoutChanged);
		SelectionChangedHandle = Context->OnSelectionChangedEvent.AddSP(this, &SFancyPreview2DPanel::HandleSelectionChanged);
		DataEditedHandle = Context->OnDataEditedEvent.AddSP(this, &SFancyPreview2DPanel::HandleDataEdited);
		ThemeChangedHandle = Context->OnThemeChangedEvent.AddSP(this, &SFancyPreview2DPanel::HandleThemeChanged);
	}

	ChildSlot
	[
		SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
		.BorderBackgroundColor(this, &SFancyPreview2DPanel::GetPanelBackgroundColor)
		.Padding(6.0f)
		[
			SAssignNew(ContentHost, SBox)
		]
	];

	RefreshItems();
}

void SFancyPreview2DPanel::AddReferencedObjects(FReferenceCollector& Collector)
{
	// 비-UI 머티리얼 등으로 썸네일 경로를 타는 FSlateBrush까지 포함해 보유 중인 모든 브러시를 GC로부터 보호한다.
	for (FFancyResolvedPreview2DItem& Item : PreviewItems)
	{
		Item.InlineBrush.AddReferencedObjects(Collector);
	}
	for (const TSharedPtr<FSlateBrush>& Brush : StageBrushes)
	{
		if (Brush.IsValid())
		{
			Brush->AddReferencedObjects(Collector);
		}
	}
	for (const TSharedPtr<FSlateBrush>& Brush : GalleryBrushes)
	{
		if (Brush.IsValid())
		{
			Brush->AddReferencedObjects(Collector);
		}
	}
}

void SFancyPreview2DPanel::RefreshItems()
{
	PreviewItems.Reset();

	if (Context.IsValid())
	{
		UObject* Target = Context->GetTargetObject();
		if (IsValid(Target))
		{
			FFancyPropertyAnalyzer::ResolvePreview2DItems(
				Target,
				Context->GetLayoutModel(),
				Context->GetSelectedContainerPath(),
				Context->GetSelectedElementIndex(),
				PreviewItems);
		}
	}

	if (PreviewItems.Num() == 0)
	{
		SelectedItemIndex = INDEX_NONE;
	}
	else if (SelectedItemIndex < 0 || SelectedItemIndex >= PreviewItems.Num())
	{
		SelectedItemIndex = 0;
	}

	// 패널이 숨겨진 상태면 메타 목록만 갱신하고 무거운 위젯/썸네일 재구성은 표시될 때까지 지연한다.
	if (bIsPanelShown == false)
	{
		bNeedsContentRebuild = true;
		OnPreviewItemsUpdatedEvent.Broadcast();
		return;
	}

	// 패널이 실제로 화면에 표시되고 있을 때만 현재 선택(확대)된 1개 항목을 온디맨드 로드한다.
	// 비선택 갤러리 카드와 숨김 상태의 모든 TSoftObjectPtr는 미로드 상태로 유지한다.
	if (PreviewItems.IsValidIndex(SelectedItemIndex))
	{
		if (PreviewItems[SelectedItemIndex].IsUnloadedSoftAsset())
		{
			LoadSoftItemAt(SelectedItemIndex);
		}
	}

	RebuildContent();
	OnPreviewItemsUpdatedEvent.Broadcast();
}

void SFancyPreview2DPanel::SetPanelShown(bool bDoShow)
{
	if (bIsPanelShown == bDoShow)
	{
		return;
	}

	bIsPanelShown = bDoShow;

	if (bIsPanelShown)
	{
		bool bLoadedSoft = false;
		if (PreviewItems.IsValidIndex(SelectedItemIndex) && PreviewItems[SelectedItemIndex].IsUnloadedSoftAsset())
		{
			bLoadedSoft = LoadSoftItemAt(SelectedItemIndex);
		}

		if (bNeedsContentRebuild || bLoadedSoft)
		{
			RebuildContent();
		}
	}
}

bool SFancyPreview2DPanel::HasPrimaryPreviewItem() const
{
	return PreviewItems.ContainsByPredicate([](const FFancyResolvedPreview2DItem& Item)
	{
		return Item.Spec.bIsPrimary;
	});
}

const FFancyResolvedPreview2DItem* SFancyPreview2DPanel::GetPreviewItem(int32 Index) const
{
	if (PreviewItems.IsValidIndex(Index))
	{
		return &PreviewItems[Index];
	}
	return nullptr;
}

void SFancyPreview2DPanel::SelectPreviewItem(int32 Index)
{
	if (PreviewItems.IsValidIndex(Index) == false)
	{
		return;
	}

	SelectedItemIndex = Index;
	bool bDidLoadSoftAsset = false;
	if (bIsPanelShown && PreviewItems[SelectedItemIndex].IsUnloadedSoftAsset())
	{
		bDidLoadSoftAsset = LoadSoftItemAt(SelectedItemIndex);
	}

	if (bIsPanelShown == false)
	{
		bNeedsContentRebuild = true;
		return;
	}

	// 방금 Soft 에셋을 로드한 경우에만 카드 썸네일 갱신을 위해 갤러리를 재구성(스크롤 오프셋 보존)하고,
	// 이미 로드된 카드 선택 시에는 확대 스테이지만 교체해 갤러리 스크롤과 썸네일을 유지한다.
	if (bDidLoadSoftAsset || SelectedStageHost.IsValid() == false)
	{
		RebuildContent();
	}
	else
	{
		RebuildSelectedStageOnly();
	}
}

bool SFancyPreview2DPanel::LoadSoftItemAt(int32 Index)
{
	if (PreviewItems.IsValidIndex(Index) == false)
	{
		return false;
	}

	FFancyResolvedPreview2DItem& Item = PreviewItems[Index];
	if (Item.Spec.bIsSoftReference == false || Item.SoftAssetPath.IsNull())
	{
		return Item.LoadedAsset.IsValid();
	}

	if (Item.LoadedAsset.IsValid())
	{
		return true;
	}

	UObject* LoadedObj = Item.SoftAssetPath.TryLoad();
	if (IsValid(LoadedObj))
	{
		Item.LoadedAsset = LoadedObj;
		Item.bHasReference = true;
		return true;
	}

	return false;
}

void SFancyPreview2DPanel::SetCheckerboardEnabled(bool bDoEnable)
{
	if (bUseCheckerboardBackground == bDoEnable)
	{
		return;
	}
	bUseCheckerboardBackground = bDoEnable;
	RebuildContent();
}

FString SFancyPreview2DPanel::BuildMetadataText(const FFancyResolvedPreview2DItem& Item)
{
	if (Item.Spec.ResourceKind == EFancyPreviewResourceKind::SlateBrush)
	{
		if (Item.bHasReference == false)
		{
			return TEXT("Empty SlateBrush");
		}

		const FVector2D Size = Item.InlineBrush.GetImageSize();
		if (const UTexture2D* Tex = Cast<UTexture2D>(Item.InlineBrush.GetResourceObject()))
		{
			const EPixelFormat PixelFmt = Tex->GetPixelFormat();
			const TCHAR* FmtName = (PixelFmt < PF_MAX && GPixelFormats[PixelFmt].Name != nullptr)
				? GPixelFormats[PixelFmt].Name
				: TEXT("Unknown");
			return FString::Printf(
				TEXT("Brush (%dx%d) | %s | Alpha: %s"),
				Tex->GetSizeX(),
				Tex->GetSizeY(),
				FmtName,
				Tex->HasAlphaChannel() ? TEXT("Yes") : TEXT("No"));
		}
		return FString::Printf(TEXT("SlateBrush (%.0fx%.0f)"), Size.X, Size.Y);
	}

	if (Item.bHasReference == false)
	{
		return TEXT("Empty Reference");
	}

	if (Item.IsUnloadedSoftAsset())
	{
		return TEXT("Soft Ref (Unloaded - click to load)");
	}

	if (const UTexture2D* Tex = Cast<UTexture2D>(Item.LoadedAsset.Get()))
	{
		const EPixelFormat PixelFmt = Tex->GetPixelFormat();
		const TCHAR* FmtName = (PixelFmt < PF_MAX && GPixelFormats[PixelFmt].Name != nullptr)
			? GPixelFormats[PixelFmt].Name
			: TEXT("Unknown");
		return FString::Printf(
			TEXT("%dx%d | %s | Alpha: %s"),
			Tex->GetSizeX(),
			Tex->GetSizeY(),
			FmtName,
			Tex->HasAlphaChannel() ? TEXT("Yes") : TEXT("No"));
	}

	if (const UMaterialInterface* Mat = Cast<UMaterialInterface>(Item.LoadedAsset.Get()))
	{
		return FString::Printf(TEXT("Material (%s)"), *SFancyPreview2DPanelPrivate::GetMaterialDomainDisplayString(Mat));
	}

	return TEXT("Unsupported 2D Resource");
}

void SFancyPreview2DPanel::RebuildContent()
{
	if (ContentHost.IsValid() == false)
	{
		return;
	}

	const float SavedGalleryScrollOffset = GalleryScrollBox.IsValid() ? GalleryScrollBox->GetScrollOffset() : 0.0f;

	bNeedsContentRebuild = false;
	++FullRebuildCount;
	StageBrushes.Empty();
	StageThumbnails.Empty();
	GalleryBrushes.Empty();
	GalleryThumbnails.Empty();
	SelectedStageHost.Reset();
	GalleryScrollBox.Reset();

	if (PreviewItems.Num() == 0 || PreviewItems.IsValidIndex(SelectedItemIndex) == false)
	{
		ContentHost->SetContent(SNullWidget::NullWidget);
		return;
	}

	const FFancyResolvedPreview2DItem& SelectedItem = PreviewItems[SelectedItemIndex];

	const FText HeaderTitle = FText::Format(
		LOCTEXT("PreviewHeaderFmt", "2D Preview ({0})"),
		FText::AsNumber(PreviewItems.Num()));

	TSharedRef<SVerticalBox> RootVBox = SNew(SVerticalBox)

		// 상단 헤더 + 알파 체커보드 토글
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(0.0f, 0.0f, 0.0f, 4.0f)
		[
			SNew(SHorizontalBox)

			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			.VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Text(HeaderTitle)
				.ColorAndOpacity(this, &SFancyPreview2DPanel::GetTextPrimaryColor)
			]

			+ SHorizontalBox::Slot()
			.AutoWidth()
			[
				SNew(SButton)
				.Text(bUseCheckerboardBackground ? LOCTEXT("AlphaBgOn", "Alpha BG: On") : LOCTEXT("AlphaBgOff", "Alpha BG: Off"))
				.ToolTipText(LOCTEXT("AlphaBgTip", "Toggle checkerboard background to inspect alpha transparency."))
				.OnClicked(this, &SFancyPreview2DPanel::HandleToggleCheckerboardClicked)
			]
		]

		// 확대 프리뷰 + 메타 정보 영역 (카드 전환 시 이 슬롯만 교체해 갤러리 스크롤을 유지한다)
		+ SVerticalBox::Slot()
		.AutoHeight()
		[
			SAssignNew(SelectedStageHost, SBox)
			[
				BuildSelectedStageWidget(SelectedItem)
			]
		];

	// Case 4: 2D 리소스가 2개 이상이면 반응형 썸네일 갤러리 그리드 추가
	if (IsGalleryMode())
	{
		TSharedRef<SWrapBox> GalleryWrapBox = SNew(SWrapBox)
			.UseAllottedSize(true)
			.InnerSlotPadding(FVector2D(6.0f, 6.0f));

		for (int32 ItemIdx = 0; ItemIdx < PreviewItems.Num(); ++ItemIdx)
		{
			GalleryWrapBox->AddSlot()
				[
					BuildGalleryCardWidget(ItemIdx)
				];
		}

		RootVBox->AddSlot()
			.FillHeight(1.0f)
			[
				SAssignNew(GalleryScrollBox, SScrollBox)
				+ SScrollBox::Slot()
				[
					GalleryWrapBox
				]
			];

		if (SavedGalleryScrollOffset > 0.0f && GalleryScrollBox.IsValid())
		{
			GalleryScrollBox->SetScrollOffset(SavedGalleryScrollOffset);
		}
	}

	ContentHost->SetContent(RootVBox);
}

void SFancyPreview2DPanel::RebuildSelectedStageOnly()
{
	if (SelectedStageHost.IsValid() == false || PreviewItems.IsValidIndex(SelectedItemIndex) == false)
	{
		return;
	}

	StageBrushes.Empty();
	StageThumbnails.Empty();
	SelectedStageHost->SetContent(BuildSelectedStageWidget(PreviewItems[SelectedItemIndex]));
}

TSharedRef<SWidget> SFancyPreview2DPanel::BuildSelectedStageWidget(const FFancyResolvedPreview2DItem& SelectedItem)
{
	// 알파 확인용 체커보드 배경(CoreStyle.cpp:297) 또는 어두운 단색 배경 선택
	const FSlateBrush* StageBgBrush = bUseCheckerboardBackground
		? FCoreStyle::Get().GetBrush(TEXT("Checkerboard"))
		: FAppStyle::GetBrush(TEXT("WhiteBrush"));
	const FLinearColor StageBgColor = bUseCheckerboardBackground
		? FLinearColor(0.75f, 0.75f, 0.75f, 1.0f)
		: FLinearColor(0.02f, 0.02f, 0.025f, 1.0f);

	const FString SourcePrefix = SelectedItem.Spec.bFromSelectedContainerItem ? TEXT("[Selected] ") : TEXT("");
	const FText SelectedFieldLabel = FText::FromString(SourcePrefix + SelectedItem.Spec.DisplayName.ToString());
	const FText AssetNameLabel = FText::FromString(SelectedItem.GetAssetDisplayName());
	const FText MetaText = FText::FromString(BuildMetadataText(SelectedItem));

	return SNew(SVerticalBox)

		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(0.0f, 0.0f, 0.0f, 4.0f)
		[
			SNew(SBox)
			.HeightOverride(IsGalleryMode() ? 220.0f : 280.0f)
			[
				SNew(SBorder)
				.BorderImage(StageBgBrush)
				.BorderBackgroundColor(StageBgColor)
				.HAlign(HAlign_Center)
				.VAlign(VAlign_Center)
				.Padding(4.0f)
				[
					BuildPreviewVisualWidget(SelectedItem, /*bIsThumbnailCard*/ false, StageBrushes, StageThumbnails)
				]
			]
		]

		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(0.0f, 0.0f, 0.0f, 6.0f)
		[
			SNew(SVerticalBox)

			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(STextBlock)
				.Text(SelectedFieldLabel)
				.ColorAndOpacity(this, &SFancyPreview2DPanel::GetTextPrimaryColor)
			]

			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.0f, 1.0f, 0.0f, 0.0f)
			[
				SNew(STextBlock)
				.Text(AssetNameLabel)
				.ColorAndOpacity(this, &SFancyPreview2DPanel::GetTextMutedColor)
			]

			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.0f, 2.0f, 0.0f, 4.0f)
			[
				SNew(STextBlock)
				.Text(MetaText)
				.ColorAndOpacity(this, &SFancyPreview2DPanel::GetTextMutedColor)
			]

			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(SHorizontalBox)

				+ SHorizontalBox::Slot()
				.AutoWidth()
				.Padding(0.0f, 0.0f, 4.0f, 0.0f)
				[
					SNew(SButton)
					.Text(LOCTEXT("LoadSoftBtn", "Load Asset"))
					.Visibility(SelectedItem.IsUnloadedSoftAsset() ? EVisibility::Visible : EVisibility::Collapsed)
					.OnClicked(this, &SFancyPreview2DPanel::HandleLoadSelectedClicked)
				]

				+ SHorizontalBox::Slot()
				.AutoWidth()
				[
					SNew(SButton)
					.Text(LOCTEXT("BrowseAssetBtn", "Browse"))
					.IsEnabled(SelectedItem.LoadedAsset.IsValid())
					.ToolTipText(LOCTEXT("BrowseAssetTip", "Sync Content Browser to this asset."))
					.OnClicked(this, &SFancyPreview2DPanel::HandleBrowseSelectedClicked)
				]
			]
		];
}

TSharedRef<SWidget> SFancyPreview2DPanel::BuildPreviewVisualWidget(
	const FFancyResolvedPreview2DItem& Item,
	bool bIsThumbnailCard,
	TArray<TSharedPtr<FSlateBrush>>& OutBrushes,
	TArray<TSharedPtr<FAssetThumbnail>>& OutThumbnails)
{
	if (Item.bHasReference == false)
	{
		return SNew(STextBlock)
			.Text(LOCTEXT("EmptyPreviewRef", "(None)"))
			.ColorAndOpacity(FSlateColor::UseSubduedForeground());
	}

	if (Item.IsUnloadedSoftAsset())
	{
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot()
			.AutoHeight()
			.HAlign(HAlign_Center)
			[
				SNew(STextBlock)
				.Text(bIsThumbnailCard ? LOCTEXT("SoftCardUnloaded", "[Soft]") : LOCTEXT("SoftLargeUnloaded", "Soft Asset (Unloaded)"))
				.ColorAndOpacity(this, &SFancyPreview2DPanel::GetTextPrimaryColor)
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			.HAlign(HAlign_Center)
			[
				SNew(STextBlock)
				.Text(bIsThumbnailCard ? LOCTEXT("SoftCardHint", "Click to load") : FText::FromString(Item.GetAssetDisplayName()))
				.ColorAndOpacity(this, &SFancyPreview2DPanel::GetTextMutedColor)
			];
	}

	// 1) FSlateBrush 필드 직접 렌더링 (비-UI 머티리얼이 들어있으면 썸네일 경로로 우회)
	if (Item.Spec.ResourceKind == EFancyPreviewResourceKind::SlateBrush)
	{
		UObject* BrushRes = Item.InlineBrush.GetResourceObject();
		if (UMaterialInterface* BrushMat = Cast<UMaterialInterface>(BrushRes))
		{
			if (BrushMat->IsUIMaterial() == false)
			{
				UThumbnailManager* ThumbMgr = UThumbnailManager::TryGet();
				TSharedPtr<FAssetThumbnailPool> Pool = (ThumbMgr != nullptr) ? ThumbMgr->GetSharedThumbnailPool() : nullptr;
				if (Pool.IsValid())
				{
					const uint32 ThumbSize = bIsThumbnailCard ? SFancyPreview2DPanelPrivate::CardThumbnailSize : SFancyPreview2DPanelPrivate::LargeThumbnailSize;
					TSharedRef<FAssetThumbnail> Thumb = MakeShared<FAssetThumbnail>(BrushMat, ThumbSize, ThumbSize, Pool);
					OutThumbnails.Add(Thumb);
					return SNew(SBox)
						.WidthOverride(static_cast<float>(ThumbSize))
						.HeightOverride(static_cast<float>(ThumbSize))
						[
							Thumb->MakeThumbnailWidget()
						];
				}
			}
		}

		TSharedRef<FSlateBrush> BrushCopy = MakeShared<FSlateBrush>(Item.InlineBrush);
		OutBrushes.Add(BrushCopy);
		return SNew(SScaleBox)
			.Stretch(EStretch::ScaleToFit)
			[
				SNew(SImage)
				.Image(&BrushCopy.Get())
			];
	}

	// 2) UTexture2D 직접 렌더링
	if (UTexture2D* Tex = Cast<UTexture2D>(Item.LoadedAsset.Get()))
	{
		TSharedRef<FSlateBrush> TexBrush = MakeShared<FSlateBrush>();
		TexBrush->DrawAs = ESlateBrushDrawType::Image;
		TexBrush->ImageSize = FVector2D(
			FMath::Max(1, Tex->GetSizeX()),
			FMath::Max(1, Tex->GetSizeY()));
		TexBrush->SetResourceObject(Tex);
		OutBrushes.Add(TexBrush);

		return SNew(SScaleBox)
			.Stretch(EStretch::ScaleToFit)
			[
				SNew(SImage)
				.Image(&TexBrush.Get())
			];
	}

	// 3) UMaterialInterface: UI 도메인은 FSlateBrush 직접 렌더링, 그 외(Surface 등)는 FAssetThumbnail 사용
	// (SlateRHIRenderingPolicy.cpp:1986, MaterialInterface.h:1291)
	if (UMaterialInterface* Mat = Cast<UMaterialInterface>(Item.LoadedAsset.Get()))
	{
		if (Mat->IsUIMaterial())
		{
			TSharedRef<FSlateBrush> MatBrush = MakeShared<FSlateBrush>();
			MatBrush->DrawAs = ESlateBrushDrawType::Image;
			MatBrush->ImageSize = FVector2D(256.0f, 256.0f);
			MatBrush->SetResourceObject(Mat);
			OutBrushes.Add(MatBrush);

			return SNew(SScaleBox)
				.Stretch(EStretch::ScaleToFit)
				[
					SNew(SImage)
					.Image(&MatBrush.Get())
				];
		}

		UThumbnailManager* ThumbMgr = UThumbnailManager::TryGet();
		TSharedPtr<FAssetThumbnailPool> Pool = (ThumbMgr != nullptr) ? ThumbMgr->GetSharedThumbnailPool() : nullptr;
		if (Pool.IsValid())
		{
			const uint32 ThumbSize = bIsThumbnailCard ? SFancyPreview2DPanelPrivate::CardThumbnailSize : SFancyPreview2DPanelPrivate::LargeThumbnailSize;
			TSharedRef<FAssetThumbnail> Thumb = MakeShared<FAssetThumbnail>(Mat, ThumbSize, ThumbSize, Pool);
			OutThumbnails.Add(Thumb);
			return SNew(SBox)
				.WidthOverride(static_cast<float>(ThumbSize))
				.HeightOverride(static_cast<float>(ThumbSize))
				[
					Thumb->MakeThumbnailWidget()
				];
		}

		return SNew(STextBlock)
			.Text(FText::FromString(Mat->GetName()))
			.ColorAndOpacity(this, &SFancyPreview2DPanel::GetTextPrimaryColor);
	}

	return SNew(STextBlock)
		.Text(LOCTEXT("FallbackPreviewMsg", "(No Preview)"))
		.ColorAndOpacity(FSlateColor::UseSubduedForeground());
}

TSharedRef<SWidget> SFancyPreview2DPanel::BuildGalleryCardWidget(int32 ItemIndex)
{
	const FFancyResolvedPreview2DItem& Item = PreviewItems[ItemIndex];

	return SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
		.BorderBackgroundColor(this, &SFancyPreview2DPanel::GetGalleryCardBorderColor, ItemIndex)
		.Padding(2.0f)
		[
			SNew(SButton)
			.ButtonStyle(FAppStyle::Get(), TEXT("NoBorder"))
			.ContentPadding(FMargin(4.0f))
			.OnClicked(this, &SFancyPreview2DPanel::HandleCardClicked, ItemIndex)
			[
				SNew(SBox)
				.WidthOverride(86.0f)
				[
					SNew(SVerticalBox)

					+ SVerticalBox::Slot()
					.AutoHeight()
					.HAlign(HAlign_Center)
					[
						SNew(SBox)
						.WidthOverride(72.0f)
						.HeightOverride(72.0f)
						[
							SNew(SBorder)
							.BorderImage(bUseCheckerboardBackground
								? FCoreStyle::Get().GetBrush(TEXT("Checkerboard"))
								: FAppStyle::GetBrush(TEXT("WhiteBrush")))
							.BorderBackgroundColor(bUseCheckerboardBackground
								? FLinearColor(0.75f, 0.75f, 0.75f, 1.0f)
								: FLinearColor(0.02f, 0.02f, 0.025f, 1.0f))
							.HAlign(HAlign_Center)
							.VAlign(VAlign_Center)
							[
								BuildPreviewVisualWidget(Item, /*bIsThumbnailCard*/ true, GalleryBrushes, GalleryThumbnails)
							]
						]
					]

					+ SVerticalBox::Slot()
					.AutoHeight()
					.Padding(0.0f, 3.0f, 0.0f, 0.0f)
					.HAlign(HAlign_Center)
					[
						SNew(STextBlock)
						.Text(Item.Spec.DisplayName)
						.ColorAndOpacity(this, &SFancyPreview2DPanel::GetTextPrimaryColor)
						.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
					]
				]
			]
		];
}

void SFancyPreview2DPanel::HandleTargetChanged(UObject* NewTarget)
{
	SelectedItemIndex = 0;
	RefreshItems();
}

void SFancyPreview2DPanel::HandleLayoutChanged()
{
	RefreshItems();
}

void SFancyPreview2DPanel::HandleSelectionChanged(FName ContainerPath, int32 ElementIndex)
{
	SelectedItemIndex = 0;
	RefreshItems();
}

void SFancyPreview2DPanel::HandleDataEdited()
{
	RefreshItems();
}

void SFancyPreview2DPanel::HandleThemeChanged(const FFancyThemeData& NewTheme)
{
	if (bIsPanelShown == false)
	{
		bNeedsContentRebuild = true;
		return;
	}
	RebuildContent();
}

FReply SFancyPreview2DPanel::HandleToggleCheckerboardClicked()
{
	SetCheckerboardEnabled(bUseCheckerboardBackground == false);
	return FReply::Handled();
}

FReply SFancyPreview2DPanel::HandleCardClicked(int32 CardIndex)
{
	SelectPreviewItem(CardIndex);
	return FReply::Handled();
}

FReply SFancyPreview2DPanel::HandleLoadSelectedClicked()
{
	if (PreviewItems.IsValidIndex(SelectedItemIndex) && LoadSoftItemAt(SelectedItemIndex))
	{
		RebuildContent();
	}
	return FReply::Handled();
}

FReply SFancyPreview2DPanel::HandleBrowseSelectedClicked()
{
	if (GEditor != nullptr && PreviewItems.IsValidIndex(SelectedItemIndex))
	{
		if (UObject* Asset = PreviewItems[SelectedItemIndex].LoadedAsset.Get())
		{
			TArray<UObject*> ObjectsToSync;
			ObjectsToSync.Add(Asset);
			GEditor->SyncBrowserToObjects(ObjectsToSync);
		}
	}
	return FReply::Handled();
}

FSlateColor SFancyPreview2DPanel::GetPanelBackgroundColor() const
{
	if (Context.IsValid())
	{
		return FSlateColor(Context->GetTheme().PanelBackgroundColor);
	}
	return FSlateColor(FFancyThemeData::MakeDefaultDark().PanelBackgroundColor);
}

FSlateColor SFancyPreview2DPanel::GetGalleryCardBorderColor(int32 CardIndex) const
{
	const FFancyThemeData Theme = Context.IsValid() ? Context->GetTheme() : FFancyThemeData::MakeDefaultDark();
	return FSlateColor((CardIndex == SelectedItemIndex) ? Theme.AccentColor : Theme.ShellBackgroundColor);
}

FSlateColor SFancyPreview2DPanel::GetTextPrimaryColor() const
{
	if (Context.IsValid())
	{
		return FSlateColor(Context->GetTheme().TextPrimaryColor);
	}
	return FSlateColor(FFancyThemeData::MakeDefaultDark().TextPrimaryColor);
}

FSlateColor SFancyPreview2DPanel::GetTextMutedColor() const
{
	if (Context.IsValid())
	{
		return FSlateColor(Context->GetTheme().TextMutedColor);
	}
	return FSlateColor(FFancyThemeData::MakeDefaultDark().TextMutedColor);
}

#undef LOCTEXT_NAMESPACE

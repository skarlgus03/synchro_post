#include "Panels/SFancyPreview3DPanel.h"

#include "Animation/AnimationAsset.h"
#include "Animation/Skeleton.h"
#include "Core/FancyDetailsContext.h"
#include "Core/FancyPropertyAnalyzer.h"
#include "Core/FancyTheme.h"
#include "Editor.h"
#include "Engine/Blueprint.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "ReferenceSkeleton.h"
#include "Styling/AppStyle.h"
#include "Viewport/SFancyPreview3DViewport.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "SFancyPreview3DPanel"

SFancyPreview3DPanel::~SFancyPreview3DPanel()
{
	if (ViewportWidget.IsValid())
	{
		ViewportWidget->SetViewportActive(false);
		ViewportWidget->ClearPreviewContent();
		ViewportWidget.Reset();
	}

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
}

void SFancyPreview3DPanel::Construct(const FArguments& InArgs)
{
	Context = InArgs._Context;

	if (Context.IsValid())
	{
		TargetChangedHandle = Context->OnTargetChangedEvent.AddSP(this, &SFancyPreview3DPanel::HandleTargetChanged);
		LayoutChangedHandle = Context->OnLayoutChangedEvent.AddSP(this, &SFancyPreview3DPanel::HandleLayoutChanged);
		SelectionChangedHandle = Context->OnSelectionChangedEvent.AddSP(this, &SFancyPreview3DPanel::HandleSelectionChanged);
		DataEditedHandle = Context->OnDataEditedEvent.AddSP(this, &SFancyPreview3DPanel::HandleDataEdited);
		ThemeChangedHandle = Context->OnThemeChangedEvent.AddSP(this, &SFancyPreview3DPanel::HandleThemeChanged);
	}

	ChildSlot
	[
		SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
		.BorderBackgroundColor(this, &SFancyPreview3DPanel::GetPanelBackgroundColor)
		.Padding(6.0f)
		[
			SAssignNew(ContentHost, SBox)
		]
	];

	RefreshItems();
}

void SFancyPreview3DPanel::RefreshItems()
{
	PreviewItems.Reset();

	if (Context.IsValid())
	{
		UObject* Target = Context->GetTargetObject();
		if (IsValid(Target))
		{
			FFancyPropertyAnalyzer::ResolvePreview3DItems(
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
		bHasAppliedPreview = false;
		AppliedPrimaryObject.Reset();
		AppliedCompanionMesh.Reset();
		if (ViewportWidget.IsValid())
		{
			ViewportWidget->SetViewportActive(false);
			ViewportWidget->ClearPreviewContent();
		}
	}
	else if (SelectedItemIndex < 0 || SelectedItemIndex >= PreviewItems.Num())
	{
		SelectedItemIndex = 0;
	}

	// 패널이 숨김 상태면 Soft 에셋 로드와 3D Scene 생성을 모두 표시 시점까지 지연한다.
	if (bIsPanelShown == false)
	{
		bNeedsContentRebuild = true;
		OnPreviewItemsUpdatedEvent.Broadcast();
		return;
	}

	if (PreviewItems.IsValidIndex(SelectedItemIndex) && PreviewItems[SelectedItemIndex].IsUnloadedSoftAsset())
	{
		LoadSoftItemAt(SelectedItemIndex);
	}

	RebuildContent();
	OnPreviewItemsUpdatedEvent.Broadcast();
}

void SFancyPreview3DPanel::SetPanelShown(bool bDoShow)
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

		if (bNeedsContentRebuild || bLoadedSoft || ViewportWidget.IsValid() == false)
		{
			RebuildContent();
		}
		else if (ViewportWidget.IsValid())
		{
			ViewportWidget->SetViewportActive(PreviewItems.Num() > 0);
		}
	}
	else if (ViewportWidget.IsValid())
	{
		ViewportWidget->SetViewportActive(false);
	}
}

bool SFancyPreview3DPanel::HasPrimaryPreviewItem() const
{
	return PreviewItems.ContainsByPredicate([](const FFancyResolvedPreview3DItem& Item)
	{
		return Item.Spec.bIsPrimary;
	});
}

const FFancyResolvedPreview3DItem* SFancyPreview3DPanel::GetPreviewItem(int32 Index) const
{
	if (PreviewItems.IsValidIndex(Index))
	{
		return &PreviewItems[Index];
	}
	return nullptr;
}

void SFancyPreview3DPanel::SelectPreviewItem(int32 Index)
{
	if (PreviewItems.IsValidIndex(Index) == false)
	{
		return;
	}

	SelectedItemIndex = Index;
	if (bIsPanelShown && PreviewItems[SelectedItemIndex].IsUnloadedSoftAsset())
	{
		LoadSoftItemAt(SelectedItemIndex);
	}

	if (bIsPanelShown)
	{
		RebuildContent();
	}
	else
	{
		bNeedsContentRebuild = true;
	}
}

bool SFancyPreview3DPanel::LoadSoftItemAt(int32 Index, bool bForceRetry)
{
	if (PreviewItems.IsValidIndex(Index) == false)
	{
		return false;
	}

	FFancyResolvedPreview3DItem& Item = PreviewItems[Index];
	if (Item.IsUnloadedSoftAsset() == false)
	{
		return Item.IsLoaded();
	}

	// 깨진 Soft 경로를 무관한 프로퍼티 갱신마다 반복 TryLoad()하지 않도록 실패 경로를 기억한다.
	if (bForceRetry == false && FailedSoftPaths.Contains(Item.SoftAssetPath))
	{
		return false;
	}

	UObject* LoadedObj = Item.SoftAssetPath.TryLoad();
	if (Item.Spec.ResourceKind == EFancyPreviewResourceKind::ActorClass)
	{
		UClass* LoadedClass = Cast<UClass>(LoadedObj);
		if (IsValid(LoadedClass))
		{
			Item.LoadedActorClass = LoadedClass;
			FailedSoftPaths.Remove(Item.SoftAssetPath);
			return true;
		}
		FailedSoftPaths.Add(Item.SoftAssetPath);
		return false;
	}

	if (IsValid(LoadedObj))
	{
		Item.LoadedAsset = LoadedObj;
		FailedSoftPaths.Remove(Item.SoftAssetPath);
		return true;
	}

	FailedSoftPaths.Add(Item.SoftAssetPath);
	return false;
}

FString SFancyPreview3DPanel::BuildMetadataText(const FFancyResolvedPreview3DItem& Item)
{
	if (Item.bHasReference == false)
	{
		return FString::Printf(TEXT("%s | (Empty)"), *Item.GetKindDisplayName());
	}

	if (Item.IsUnloadedSoftAsset())
	{
		return FString::Printf(TEXT("%s | %s (Soft, Unloaded)"), *Item.GetKindDisplayName(), *Item.GetAssetDisplayName());
	}

	switch (Item.Spec.ResourceKind)
	{
	case EFancyPreviewResourceKind::StaticMesh:
		if (const UStaticMesh* StaticMesh = Cast<UStaticMesh>(Item.LoadedAsset.Get()))
		{
			const int32 NumLods = StaticMesh->GetNumLODs();
			int32 NumTris = 0;
			if (NumLods > 0 && StaticMesh->GetRenderData() != nullptr && StaticMesh->GetRenderData()->LODResources.IsValidIndex(0))
			{
				NumTris = StaticMesh->GetRenderData()->LODResources[0].GetNumTriangles();
			}
			return FString::Printf(TEXT("StaticMesh | %s | %d tris | %d LOD(s)"), *StaticMesh->GetName(), NumTris, NumLods);
		}
		break;

	case EFancyPreviewResourceKind::SkeletalMesh:
		if (const USkeletalMesh* SkelMesh = Cast<USkeletalMesh>(Item.LoadedAsset.Get()))
		{
			const int32 BoneCount = SkelMesh->GetRefSkeleton().GetNum();
			return FString::Printf(TEXT("SkeletalMesh | %s | %d bones"), *SkelMesh->GetName(), BoneCount);
		}
		break;

	case EFancyPreviewResourceKind::AnimationAsset:
		if (const UAnimationAsset* Anim = Cast<UAnimationAsset>(Item.LoadedAsset.Get()))
		{
			return FString::Printf(TEXT("%s | %s | %.2fs"), *Anim->GetClass()->GetName(), *Anim->GetName(), Anim->GetPlayLength());
		}
		break;

	case EFancyPreviewResourceKind::ActorClass:
		if (const UClass* ActorCls = Item.LoadedActorClass.Get())
		{
			return FString::Printf(TEXT("Actor | %s"), *ActorCls->GetName());
		}
		break;

	case EFancyPreviewResourceKind::NiagaraSystem:
		if (const UObject* NiagaraObj = Item.LoadedAsset.Get())
		{
			return FString::Printf(TEXT("Niagara | %s"), *NiagaraObj->GetName());
		}
		break;

	default:
		break;
	}

	return FString::Printf(TEXT("%s | %s"), *Item.GetKindDisplayName(), *Item.GetAssetDisplayName());
}

void SFancyPreview3DPanel::EnsureViewportCreated()
{
	if (ViewportWidget.IsValid() == false)
	{
		ViewportWidget = SNew(SFancyPreview3DViewport);
	}
}

void SFancyPreview3DPanel::RebuildContent()
{
	bNeedsContentRebuild = false;

	if (ContentHost.IsValid() == false)
	{
		return;
	}

	if (PreviewItems.Num() == 0)
	{
		if (ViewportWidget.IsValid())
		{
			ViewportWidget->SetViewportActive(false);
			ViewportWidget->ClearPreviewContent();
		}
		ContentHost->SetContent(SNullWidget::NullWidget);
		return;
	}

	if (PreviewItems.IsValidIndex(SelectedItemIndex) == false)
	{
		SelectedItemIndex = 0;
	}

	const FFancyResolvedPreview3DItem& SelectedItem = PreviewItems[SelectedItemIndex];

	// 3D 뷰포트는 실제 표시 시점에만 지연 생성하고, 재구성 시 매번 파괴하지 않고 재사용한다.
	EnsureViewportCreated();
	ApplySelectedItemToViewport();

	const FFancyThemeData Theme = Context.IsValid() ? Context->GetTheme() : FFancyThemeData::MakeDefaultDark();

	TSharedRef<SVerticalBox> RootBox = SNew(SVerticalBox);

	auto ResolveBrowsableAsset = [](const FFancyResolvedPreview3DItem& InItem) -> UObject*
	{
		UObject* PrimaryObj = InItem.GetPrimaryObject();
		if (UClass* AsClass = Cast<UClass>(PrimaryObj))
		{
			if (IsValid(AsClass->ClassGeneratedBy))
			{
				PrimaryObj = AsClass->ClassGeneratedBy;
			}
		}
		return (IsValid(PrimaryObj) && PrimaryObj->IsAsset()) ? PrimaryObj : nullptr;
	};

	// 1) 상단 헤더 + 카메라/바닥/브라우즈 버튼
	RootBox->AddSlot()
		.AutoHeight()
		.Padding(0.0f, 0.0f, 0.0f, 4.0f)
		[
			SNew(SHorizontalBox)

			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			.VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Text(FText::Format(LOCTEXT("Preview3DHeaderFmt", "3D Preview ({0})"), FText::AsNumber(PreviewItems.Num())))
				.ColorAndOpacity(this, &SFancyPreview3DPanel::GetTextPrimaryColor)
			]

			+ SHorizontalBox::Slot()
			.AutoWidth()
			.Padding(2.0f, 0.0f)
			[
				SNew(SButton)
				.OnClicked(this, &SFancyPreview3DPanel::HandleResetCameraClicked)
				.ToolTipText(LOCTEXT("ResetCamTip", "Frame preview bounds in the 3D viewport."))
				[
					SNew(STextBlock)
					.Text(LOCTEXT("ResetCamBtn", "Frame"))
				]
			]

			+ SHorizontalBox::Slot()
			.AutoWidth()
			.Padding(2.0f, 0.0f)
			[
				SNew(SButton)
				.OnClicked(this, &SFancyPreview3DPanel::HandleToggleFloorClicked)
				.ToolTipText(LOCTEXT("ToggleFloorTip", "Toggle preview floor visibility."))
				[
					SNew(STextBlock)
					.Text(this, &SFancyPreview3DPanel::GetFloorButtonText)
				]
			]

			+ SHorizontalBox::Slot()
			.AutoWidth()
			.Padding(2.0f, 0.0f, 0.0f, 0.0f)
			[
				SNew(SButton)
				.OnClicked(this, &SFancyPreview3DPanel::HandleBrowseSelectedClicked)
				.IsEnabled(ResolveBrowsableAsset(SelectedItem) != nullptr)
				.ToolTipText(LOCTEXT("Browse3DTip", "Locate the selected asset in the Content Browser."))
				[
					SNew(STextBlock)
					.Text(LOCTEXT("BrowseBtn", "Browse"))
				]
			]
		];

	// 2) 다중 3D 항목 선택 바 (2개 이상일 때만 표시)
	if (PreviewItems.Num() >= 2)
	{
		TSharedRef<SWrapBox> SelectorWrap = SNew(SWrapBox)
			.UseAllottedSize(true)
			.InnerSlotPadding(FVector2D(4.0f, 4.0f));

		for (int32 Idx = 0; Idx < PreviewItems.Num(); ++Idx)
		{
			const FFancyResolvedPreview3DItem& Item = PreviewItems[Idx];
			const FString LabelText = FString::Printf(
				TEXT("[%s] %s%s"),
				*Item.GetKindDisplayName(),
				*Item.Spec.DisplayName.ToString(),
				Item.IsUnloadedSoftAsset() ? TEXT(" (Soft)") : TEXT(""));

			SelectorWrap->AddSlot()
				[
					SNew(SBorder)
					.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
					.BorderBackgroundColor(this, &SFancyPreview3DPanel::GetItemButtonBorderColor, Idx)
					.Padding(1.0f)
					[
						SNew(SButton)
						.OnClicked(this, &SFancyPreview3DPanel::HandleItemButtonClicked, Idx)
						[
							SNew(STextBlock)
							.Text(FText::FromString(LabelText))
							.ColorAndOpacity(this, &SFancyPreview3DPanel::GetTextPrimaryColor)
						]
					]
				];
		}

		RootBox->AddSlot()
			.AutoHeight()
			.Padding(0.0f, 0.0f, 0.0f, 6.0f)
			[
				SelectorWrap
			];
	}

	// 3) 3D 뷰포트 스테이지 (또는 미로드 Soft / 빈 참조 / 상태 안내)
	TSharedPtr<SWidget> StageContent;
	if (SelectedItem.bHasReference == false)
	{
		StageContent = SNew(SBox)
			.HeightOverride(220.0f)
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Text(LOCTEXT("Empty3DRefText", "(No 3D asset assigned)"))
				.ColorAndOpacity(this, &SFancyPreview3DPanel::GetTextMutedColor)
			];
	}
	else if (SelectedItem.IsUnloadedSoftAsset())
	{
		StageContent = SNew(SBox)
			.HeightOverride(220.0f)
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Center)
			[
				SNew(SVerticalBox)

				+ SVerticalBox::Slot()
				.AutoHeight()
				.HAlign(HAlign_Center)
				.Padding(0.0f, 0.0f, 0.0f, 6.0f)
				[
					SNew(STextBlock)
					.Text(FText::FromString(SelectedItem.GetAssetDisplayName()))
					.ColorAndOpacity(this, &SFancyPreview3DPanel::GetTextPrimaryColor)
				]

				+ SVerticalBox::Slot()
				.AutoHeight()
				.HAlign(HAlign_Center)
				[
					SNew(SButton)
					.OnClicked(this, &SFancyPreview3DPanel::HandleLoadSelectedClicked)
					[
						SNew(STextBlock)
						.Text(LOCTEXT("LoadSoft3DBtn", "Load Soft Asset"))
					]
				]
			];
	}
	else if (ViewportWidget.IsValid() && ViewportWidget->GetStatusMessage().IsEmpty() == false)
	{
		StageContent = SNew(SBox)
			.HeightOverride(220.0f)
			.Padding(8.0f)
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.AutoWrapText(true)
				.Text(FText::FromString(ViewportWidget->GetStatusMessage()))
				.ColorAndOpacity(this, &SFancyPreview3DPanel::GetTextMutedColor)
			];
	}
	else
	{
		StageContent = SNew(SBox)
			.MinDesiredHeight(260.0f)
			[
				ViewportWidget.ToSharedRef()
			];
	}

	RootBox->AddSlot()
		.FillHeight(1.0f)
		[
			SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
			.BorderBackgroundColor(Theme.ShellBackgroundColor)
			.Padding(2.0f)
			[
				StageContent.ToSharedRef()
			]
		];

	// 4) 애니메이션 / Niagara 전용 재생 바
	if (ViewportWidget.IsValid() && ViewportWidget->HasActiveAnimation())
	{
		RootBox->AddSlot()
			.AutoHeight()
			.Padding(0.0f, 6.0f, 0.0f, 0.0f)
			[
				SNew(SVerticalBox)

				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.0f, 0.0f, 0.0f, 4.0f)
				[
					SNew(SHorizontalBox)

					+ SHorizontalBox::Slot()
					.AutoWidth()
					.Padding(0.0f, 0.0f, 4.0f, 0.0f)
					[
						SNew(SButton)
						.OnClicked(this, &SFancyPreview3DPanel::HandleTogglePlaybackClicked)
						[
							SNew(STextBlock)
							.Text(this, &SFancyPreview3DPanel::GetPlayPauseButtonText)
						]
					]

					+ SHorizontalBox::Slot()
					.AutoWidth()
					.Padding(0.0f, 0.0f, 6.0f, 0.0f)
					[
						SNew(SButton)
						.OnClicked(this, &SFancyPreview3DPanel::HandleToggleLoopClicked)
						[
							SNew(STextBlock)
							.Text(this, &SFancyPreview3DPanel::GetLoopButtonText)
						]
					]

					+ SHorizontalBox::Slot()
					.FillWidth(1.0f)
					.VAlign(VAlign_Center)
					.HAlign(HAlign_Right)
					[
						SNew(STextBlock)
						.Text(this, &SFancyPreview3DPanel::GetAnimationTimeText)
						.ColorAndOpacity(this, &SFancyPreview3DPanel::GetTextMutedColor)
					]
				]

				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SNew(SSlider)
					.Value(this, &SFancyPreview3DPanel::GetScrubNormalizedValue)
					.OnValueChanged(this, &SFancyPreview3DPanel::HandleScrubValueChanged)
				]
			];
	}
	else if (ViewportWidget.IsValid() && ViewportWidget->HasActiveNiagara())
	{
		RootBox->AddSlot()
			.AutoHeight()
			.Padding(0.0f, 6.0f, 0.0f, 0.0f)
			[
				SNew(SHorizontalBox)

				+ SHorizontalBox::Slot()
				.AutoWidth()
				.Padding(0.0f, 0.0f, 4.0f, 0.0f)
				[
					SNew(SButton)
					.OnClicked(this, &SFancyPreview3DPanel::HandleTogglePlaybackClicked)
					[
						SNew(STextBlock)
						.Text(this, &SFancyPreview3DPanel::GetPlayPauseButtonText)
					]
				]

				+ SHorizontalBox::Slot()
				.AutoWidth()
				[
					SNew(SButton)
					.OnClicked(this, &SFancyPreview3DPanel::HandleReplayNiagaraClicked)
					[
						SNew(STextBlock)
						.Text(LOCTEXT("ReplayVfxBtn", "Replay"))
					]
				]
			];
	}

	// 5) 하단 메타데이터 라인
	RootBox->AddSlot()
		.AutoHeight()
		.Padding(0.0f, 4.0f, 0.0f, 0.0f)
		[
			SNew(STextBlock)
			.AutoWrapText(true)
			.Text(FText::FromString(BuildMetadataText(SelectedItem)))
			.ColorAndOpacity(this, &SFancyPreview3DPanel::GetTextMutedColor)
		];

	ContentHost->SetContent(RootBox);
}

void SFancyPreview3DPanel::ApplySelectedItemToViewport()
{
	if (ViewportWidget.IsValid() == false)
	{
		return;
	}

	if (PreviewItems.IsValidIndex(SelectedItemIndex) == false)
	{
		bHasAppliedPreview = false;
		AppliedPrimaryObject.Reset();
		AppliedCompanionMesh.Reset();
		ViewportWidget->SetViewportActive(false);
		ViewportWidget->ClearPreviewContent();
		return;
	}

	const FFancyResolvedPreview3DItem& Item = PreviewItems[SelectedItemIndex];
	ViewportWidget->SetViewportActive(bIsPanelShown);

	if (Item.bHasReference == false || Item.IsUnloadedSoftAsset())
	{
		bHasAppliedPreview = false;
		AppliedPrimaryObject.Reset();
		AppliedCompanionMesh.Reset();
		ViewportWidget->ClearPreviewContent();
		return;
	}

	UObject* PrimaryObj = Item.GetPrimaryObject();
	USkeletalMesh* CompanionMesh = (Item.Spec.ResourceKind == EFancyPreviewResourceKind::AnimationAsset)
		? FindCompanionSkeletalMesh(Item)
		: nullptr;

	// 무관한 스칼라 프로퍼티 편집 등으로 RefreshItems가 불렸을 때
	// 이미 같은 3D 에셋을 표시 중이라면 재스폰·카메라 리셋·애니메이션 초기화를 건너뛴다.
	if (bHasAppliedPreview
		&& AppliedResourceKind == Item.Spec.ResourceKind
		&& AppliedPrimaryObject.Get() == PrimaryObj
		&& AppliedCompanionMesh.Get() == CompanionMesh)
	{
		return;
	}

	bHasAppliedPreview = true;
	AppliedResourceKind = Item.Spec.ResourceKind;
	AppliedPrimaryObject = PrimaryObj;
	AppliedCompanionMesh = CompanionMesh;

	switch (Item.Spec.ResourceKind)
	{
	case EFancyPreviewResourceKind::StaticMesh:
		ViewportWidget->ShowStaticMesh(Cast<UStaticMesh>(Item.LoadedAsset.Get()));
		break;

	case EFancyPreviewResourceKind::SkeletalMesh:
		ViewportWidget->ShowSkeletalMesh(Cast<USkeletalMesh>(Item.LoadedAsset.Get()));
		break;

	case EFancyPreviewResourceKind::AnimationAsset:
		ViewportWidget->ShowAnimationAsset(
			Cast<UAnimationAsset>(Item.LoadedAsset.Get()),
			CompanionMesh);
		break;

	case EFancyPreviewResourceKind::ActorClass:
		ViewportWidget->ShowActorClass(Item.LoadedActorClass.Get());
		break;

	case EFancyPreviewResourceKind::NiagaraSystem:
		ViewportWidget->ShowNiagaraSystem(Item.LoadedAsset.Get());
		break;

	default:
		bHasAppliedPreview = false;
		AppliedPrimaryObject.Reset();
		AppliedCompanionMesh.Reset();
		ViewportWidget->ClearPreviewContent();
		break;
	}
}

USkeletalMesh* SFancyPreview3DPanel::FindCompanionSkeletalMesh(const FFancyResolvedPreview3DItem& AnimItem) const
{
	const UAnimationAsset* AnimAsset = Cast<UAnimationAsset>(AnimItem.LoadedAsset.Get());
	const USkeleton* AnimSkeleton = (AnimAsset != nullptr) ? AnimAsset->GetSkeleton() : nullptr;
	if (AnimSkeleton == nullptr)
	{
		return nullptr;
	}

	auto IsCompatibleMesh = [AnimSkeleton](const USkeletalMesh* CandidateMesh) -> bool
	{
		if (IsValid(CandidateMesh) == false)
		{
			return false;
		}
		const USkeleton* MeshSkeleton = CandidateMesh->GetSkeleton();
		// 스켈레톤이 호환되는 메시만 짝 메시로 선택한다(Skeleton.h:706). 호환 메시가 없으면 Animation/Skeleton PreviewMesh로 폴백.
		return MeshSkeleton != nullptr && AnimSkeleton->IsCompatibleForEditor(MeshSkeleton);
	};

	// 1순위: 같은 출처(선택 항목 또는 루트)의 호환 SkeletalMesh
	for (const FFancyResolvedPreview3DItem& Candidate : PreviewItems)
	{
		if (Candidate.Spec.ResourceKind == EFancyPreviewResourceKind::SkeletalMesh
			&& Candidate.Spec.bFromSelectedContainerItem == AnimItem.Spec.bFromSelectedContainerItem)
		{
			if (USkeletalMesh* SkelMesh = Cast<USkeletalMesh>(Candidate.LoadedAsset.Get()))
			{
				if (IsCompatibleMesh(SkelMesh))
				{
					return SkelMesh;
				}
			}
		}
	}

	// 2순위: 전체 프리뷰 항목 중 호환 SkeletalMesh
	for (const FFancyResolvedPreview3DItem& Candidate : PreviewItems)
	{
		if (Candidate.Spec.ResourceKind == EFancyPreviewResourceKind::SkeletalMesh)
		{
			if (USkeletalMesh* SkelMesh = Cast<USkeletalMesh>(Candidate.LoadedAsset.Get()))
			{
				if (IsCompatibleMesh(SkelMesh))
				{
					return SkelMesh;
				}
			}
		}
	}

	return nullptr;
}

void SFancyPreview3DPanel::HandleTargetChanged(UObject* NewTarget)
{
	// BP 리컴파일(CDO 교체)에서는 같은 3D 에셋을 보고 있었다면 카메라·재생 위치를 유지하고,
	// 다른 에셋으로 대상을 바꿀 때만 숨김 중에도 이전 에셋·액터를 즉시 비운다.
	const bool bIsReplacement = Context.IsValid() && Context->GetIsReplacingTargetObject();
	if (bIsReplacement == false)
	{
		SelectedItemIndex = INDEX_NONE;
		FailedSoftPaths.Reset();
		bHasAppliedPreview = false;
		AppliedPrimaryObject.Reset();
		AppliedCompanionMesh.Reset();
		if (ViewportWidget.IsValid())
		{
			ViewportWidget->SetViewportActive(false);
			ViewportWidget->ClearPreviewContent();
		}
	}
	RefreshItems();
}

void SFancyPreview3DPanel::HandleLayoutChanged()
{
	RefreshItems();
}

void SFancyPreview3DPanel::HandleSelectionChanged(FName ContainerPath, int32 ElementIndex)
{
	// Master-Detail 선택 항목이 바뀌면 선택 항목의 3D 리소스가 0번에 오므로 선택을 초기화해 즉시 표시한다.
	SelectedItemIndex = 0;
	RefreshItems();
}

void SFancyPreview3DPanel::HandleDataEdited()
{
	RefreshItems();
}

void SFancyPreview3DPanel::HandleThemeChanged(const FFancyThemeData& NewTheme)
{
	if (bIsPanelShown)
	{
		RebuildContent();
	}
	else
	{
		bNeedsContentRebuild = true;
	}
}

FReply SFancyPreview3DPanel::HandleItemButtonClicked(int32 ItemIndex)
{
	SelectPreviewItem(ItemIndex);
	return FReply::Handled();
}

FReply SFancyPreview3DPanel::HandleResetCameraClicked()
{
	if (ViewportWidget.IsValid())
	{
		ViewportWidget->ResetCamera();
	}
	return FReply::Handled();
}

FReply SFancyPreview3DPanel::HandleToggleFloorClicked()
{
	if (ViewportWidget.IsValid())
	{
		ViewportWidget->SetFloorVisible(ViewportWidget->GetIsFloorVisible() == false);
	}
	return FReply::Handled();
}

FReply SFancyPreview3DPanel::HandleBrowseSelectedClicked()
{
	if (PreviewItems.IsValidIndex(SelectedItemIndex) && GEditor != nullptr)
	{
		UObject* AssetObj = PreviewItems[SelectedItemIndex].GetPrimaryObject();
		if (UClass* AsClass = Cast<UClass>(AssetObj))
		{
			if (IsValid(AsClass->ClassGeneratedBy))
			{
				AssetObj = AsClass->ClassGeneratedBy;
			}
		}
		if (IsValid(AssetObj) && AssetObj->IsAsset())
		{
			TArray<UObject*> ObjectsToSync;
			ObjectsToSync.Add(AssetObj);
			GEditor->SyncBrowserToObjects(ObjectsToSync);
		}
	}
	return FReply::Handled();
}

FReply SFancyPreview3DPanel::HandleLoadSelectedClicked()
{
	if (PreviewItems.IsValidIndex(SelectedItemIndex))
	{
		// 사용자가 명시적으로 Load 버튼을 눌렀을 때는 이전 실패 캐시를 무시하고 재시도한다.
		LoadSoftItemAt(SelectedItemIndex, /*bForceRetry*/ true);
		RebuildContent();
	}
	return FReply::Handled();
}

FReply SFancyPreview3DPanel::HandleTogglePlaybackClicked()
{
	if (ViewportWidget.IsValid())
	{
		ViewportWidget->SetPlaybackPlaying(ViewportWidget->GetIsPlaybackPlaying() == false);
	}
	return FReply::Handled();
}

FReply SFancyPreview3DPanel::HandleToggleLoopClicked()
{
	if (ViewportWidget.IsValid())
	{
		ViewportWidget->SetAnimationLooping(ViewportWidget->GetIsAnimationLooping() == false);
	}
	return FReply::Handled();
}

FReply SFancyPreview3DPanel::HandleReplayNiagaraClicked()
{
	if (ViewportWidget.IsValid())
	{
		ViewportWidget->ReplayNiagara();
	}
	return FReply::Handled();
}

void SFancyPreview3DPanel::HandleScrubValueChanged(float NormalizedValue)
{
	if (ViewportWidget.IsValid() == false)
	{
		return;
	}
	const float Length = ViewportWidget->GetAnimationLength();
	ViewportWidget->SetAnimationTime(FMath::Clamp(NormalizedValue, 0.0f, 1.0f) * Length);
}

float SFancyPreview3DPanel::GetScrubNormalizedValue() const
{
	if (ViewportWidget.IsValid() == false)
	{
		return 0.0f;
	}
	const float Length = ViewportWidget->GetAnimationLength();
	if (Length <= KINDA_SMALL_NUMBER)
	{
		return 0.0f;
	}
	return FMath::Clamp(ViewportWidget->GetAnimationTime() / Length, 0.0f, 1.0f);
}

FText SFancyPreview3DPanel::GetAnimationTimeText() const
{
	if (ViewportWidget.IsValid() == false)
	{
		return FText::GetEmpty();
	}
	return FText::FromString(FString::Printf(
		TEXT("%.2fs / %.2fs"),
		ViewportWidget->GetAnimationTime(),
		ViewportWidget->GetAnimationLength()));
}

FText SFancyPreview3DPanel::GetPlayPauseButtonText() const
{
	const bool bPlaying = ViewportWidget.IsValid() && ViewportWidget->GetIsPlaybackPlaying();
	return bPlaying ? LOCTEXT("PauseBtn", "Pause") : LOCTEXT("PlayBtn", "Play");
}

FText SFancyPreview3DPanel::GetLoopButtonText() const
{
	const bool bLoop = ViewportWidget.IsValid() && ViewportWidget->GetIsAnimationLooping();
	return bLoop ? LOCTEXT("LoopOnBtn", "Loop: On") : LOCTEXT("LoopOffBtn", "Loop: Off");
}

FText SFancyPreview3DPanel::GetFloorButtonText() const
{
	const bool bFloor = ViewportWidget.IsValid() == false || ViewportWidget->GetIsFloorVisible();
	return bFloor ? LOCTEXT("FloorOnBtn", "Floor: On") : LOCTEXT("FloorOffBtn", "Floor: Off");
}

FSlateColor SFancyPreview3DPanel::GetPanelBackgroundColor() const
{
	if (Context.IsValid())
	{
		return FSlateColor(Context->GetTheme().PanelBackgroundColor);
	}
	return FSlateColor(FFancyThemeData::MakeDefaultDark().PanelBackgroundColor);
}

FSlateColor SFancyPreview3DPanel::GetItemButtonBorderColor(int32 ItemIndex) const
{
	if (Context.IsValid())
	{
		const FFancyThemeData& Theme = Context->GetTheme();
		return FSlateColor((SelectedItemIndex == ItemIndex) ? Theme.AccentColor : Theme.PanelBackgroundColor);
	}
	return FSlateColor::UseStyle();
}

FSlateColor SFancyPreview3DPanel::GetTextPrimaryColor() const
{
	if (Context.IsValid())
	{
		return FSlateColor(Context->GetTheme().TextPrimaryColor);
	}
	return FSlateColor(FFancyThemeData::MakeDefaultDark().TextPrimaryColor);
}

FSlateColor SFancyPreview3DPanel::GetTextMutedColor() const
{
	if (Context.IsValid())
	{
		return FSlateColor(Context->GetTheme().TextMutedColor);
	}
	return FSlateColor(FFancyThemeData::MakeDefaultDark().TextMutedColor);
}

#undef LOCTEXT_NAMESPACE

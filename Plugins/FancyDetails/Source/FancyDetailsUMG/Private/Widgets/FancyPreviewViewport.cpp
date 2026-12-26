#include "Widgets/FancyPreviewViewport.h"

#include "Core/FancyDetailsContext.h"
#include "Core/FancyPanelRegistry.h"
#include "Styling/AppStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "FancyDetailsUMG"

void UFancyPreviewViewport::SetTargetObject(UObject* NewTarget)
{
	TargetObject = NewTarget;
	RebuildEmbeddedPreview();
}

void UFancyPreviewViewport::SetPreviewMode(EFancyPreviewViewportMode NewMode)
{
	if (PreviewMode == NewMode)
	{
		return;
	}
	PreviewMode = NewMode;
	RebuildEmbeddedPreview();
}

void UFancyPreviewViewport::ReleaseSlateResources(bool bReleaseChildren)
{
	Super::ReleaseSlateResources(bReleaseChildren);

	if (PreviewControl.IsValid())
	{
		PreviewControl->SetPanelShown(false);
		PreviewControl.Reset();
	}

	EmbeddedPanel.Reset();
	HostBorder.Reset();
	EmbeddedContext.Reset();
}

const FText UFancyPreviewViewport::GetPaletteCategory()
{
	return LOCTEXT("FancyDetailsPaletteCategory", "FancyDetails");
}

TSharedRef<SWidget> UFancyPreviewViewport::RebuildWidget()
{
	HostBorder = SNew(SBorder)
		.Padding(0.0f)
		.BorderImage(FAppStyle::GetBrush(TEXT("NoBorder")));

	RebuildEmbeddedPreview();
	return HostBorder.ToSharedRef();
}

void UFancyPreviewViewport::RebuildEmbeddedPreview()
{
	if (HostBorder.IsValid() == false)
	{
		return;
	}

	if (PreviewControl.IsValid())
	{
		PreviewControl->SetPanelShown(false);
		PreviewControl.Reset();
	}
	EmbeddedPanel.Reset();

	if (IsDesignTime())
	{
		HostBorder->SetContent(
			SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush(TEXT("ToolPanel.GroupBorder")))
			.Padding(8.0f)
			[
				SNew(STextBlock)
				.Text(LOCTEXT("PreviewViewportDesignTime", "FancyPreviewViewport (2D/3D Auto-Preview)"))
			]);
		return;
	}

	UObject* Target = TargetObject.Get();
	if (IsValid(Target) == false)
	{
		HostBorder->SetContent(
			SNew(STextBlock)
			.Text(LOCTEXT("PreviewViewportNoTarget", "No Target Object")));
		return;
	}

	if (EmbeddedContext.IsValid() == false)
	{
		EmbeddedContext = MakeShared<FFancyDetailsContext>();
	}
	EmbeddedContext->SetTargetObject(Target);

	const FName PanelType = ResolvePanelTypeToCreate();
	if (PanelType.IsNone())
	{
		HostBorder->SetContent(
			SNew(STextBlock)
			.Text(LOCTEXT("PreviewViewportUnavailable", "Requested preview panel factory is unavailable.")));
		return;
	}

	FFancyPanelBuildArgs BuildArgs;
	BuildArgs.Context = EmbeddedContext;
	BuildArgs.PanelType = PanelType;
	BuildArgs.OutPreviewControl = &PreviewControl;

	EmbeddedPanel = FFancyPanelRegistry::Get().CreatePanel(BuildArgs);
	if (EmbeddedPanel.IsValid())
	{
		if (PreviewControl.IsValid())
		{
			PreviewControl->SetPanelShown(true);
		}
		HostBorder->SetContent(EmbeddedPanel.ToSharedRef());
	}
	else
	{
		HostBorder->SetContent(
			SNew(STextBlock)
			.Text(LOCTEXT("PreviewViewportCreateFailed", "Failed to create embedded preview panel.")));
	}
}

FName UFancyPreviewViewport::ResolvePanelTypeToCreate() const
{
	const FFancyPanelRegistry& Registry = FFancyPanelRegistry::Get();
	const FName Preview2DType(TEXT("Preview2D"));
	const FName Preview3DType(TEXT("Preview3D"));

	if (PreviewMode == EFancyPreviewViewportMode::Preview2D)
	{
		return Registry.HasPanelFactory(Preview2DType) ? Preview2DType : NAME_None;
	}
	if (PreviewMode == EFancyPreviewViewportMode::Preview3D)
	{
		return Registry.HasPanelFactory(Preview3DType) ? Preview3DType : NAME_None;
	}

	if (EmbeddedContext.IsValid()
		&& EmbeddedContext->GetLayoutModel().HasPreview3DFields()
		&& Registry.HasPanelFactory(Preview3DType))
	{
		return Preview3DType;
	}

	if (Registry.HasPanelFactory(Preview2DType))
	{
		return Preview2DType;
	}

	return Registry.HasPanelFactory(Preview3DType) ? Preview3DType : NAME_None;
}

#undef LOCTEXT_NAMESPACE

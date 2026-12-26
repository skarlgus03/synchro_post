#include "Widgets/FancyAssetListView.h"

#include "Core/FancyDetailsContext.h"
#include "Core/FancyPanelRegistry.h"
#include "Styling/AppStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "FancyDetailsUMG"

void UFancyAssetListView::SetTargetObject(UObject* NewTarget)
{
	TargetObject = NewTarget;
	RebuildEmbeddedBrowser();
}

void UFancyAssetListView::ReleaseSlateResources(bool bReleaseChildren)
{
	Super::ReleaseSlateResources(bReleaseChildren);

	if (EmbeddedContext.IsValid() && TargetChangedHandle.IsValid())
	{
		EmbeddedContext->OnTargetChangedEvent.Remove(TargetChangedHandle);
		TargetChangedHandle.Reset();
	}

	EmbeddedPanel.Reset();
	HostBorder.Reset();
	EmbeddedContext.Reset();
}

const FText UFancyAssetListView::GetPaletteCategory()
{
	return LOCTEXT("FancyDetailsPaletteCategory", "FancyDetails");
}

TSharedRef<SWidget> UFancyAssetListView::RebuildWidget()
{
	HostBorder = SNew(SBorder)
		.Padding(0.0f)
		.BorderImage(FAppStyle::GetBrush(TEXT("NoBorder")));

	RebuildEmbeddedBrowser();
	return HostBorder.ToSharedRef();
}

void UFancyAssetListView::RebuildEmbeddedBrowser()
{
	if (HostBorder.IsValid() == false)
	{
		return;
	}

	if (EmbeddedContext.IsValid() && TargetChangedHandle.IsValid())
	{
		EmbeddedContext->OnTargetChangedEvent.Remove(TargetChangedHandle);
		TargetChangedHandle.Reset();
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
				.Text(LOCTEXT("AssetListDesignTime", "FancyAssetListView (Same-Class Asset Browser)"))
			]);
		return;
	}

	UObject* Target = TargetObject.Get();
	if (IsValid(Target) == false)
	{
		HostBorder->SetContent(
			SNew(STextBlock)
			.Text(LOCTEXT("AssetListNoTarget", "No Target Asset")));
		return;
	}

	if (EmbeddedContext.IsValid() == false)
	{
		EmbeddedContext = MakeShared<FFancyDetailsContext>();
	}

	bIsApplyingExternalTarget = true;
	EmbeddedContext->SetTargetObject(Target);
	bIsApplyingExternalTarget = false;

	TargetChangedHandle = EmbeddedContext->OnTargetChangedEvent.AddUObject(
		this,
		&UFancyAssetListView::HandleContextTargetChanged);

	FFancyPanelBuildArgs BuildArgs;
	BuildArgs.Context = EmbeddedContext;
	BuildArgs.PanelType = FName(TEXT("AssetBrowser"));

	EmbeddedPanel = FFancyPanelRegistry::Get().CreatePanel(BuildArgs);
	if (EmbeddedPanel.IsValid())
	{
		HostBorder->SetContent(EmbeddedPanel.ToSharedRef());
	}
	else
	{
		HostBorder->SetContent(
			SNew(STextBlock)
			.Text(LOCTEXT("AssetListFactoryMissing", "AssetBrowser panel factory is not registered.")));
	}
}

void UFancyAssetListView::HandleContextTargetChanged(UObject* NewTarget)
{
	if (bIsApplyingExternalTarget)
	{
		return;
	}

	TargetObject = NewTarget;
	OnAssetSelectedEvent.Broadcast(NewTarget);
}

#undef LOCTEXT_NAMESPACE

#include "Widgets/FancyMasterDetailView.h"

#include "Core/FancyDetailsContext.h"
#include "Core/FancyPanelRegistry.h"
#include "Styling/AppStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "FancyDetailsUMG"

void UFancyMasterDetailView::SetTargetObject(UObject* NewTarget)
{
	TargetObject = NewTarget;
	RebuildEmbeddedPanel();
}

void UFancyMasterDetailView::SetContainerPropertyPath(FName NewContainerPropertyPath)
{
	if (ContainerPropertyPath == NewContainerPropertyPath)
	{
		return;
	}
	ContainerPropertyPath = NewContainerPropertyPath;
	RebuildEmbeddedPanel();
}

void UFancyMasterDetailView::ReleaseSlateResources(bool bReleaseChildren)
{
	Super::ReleaseSlateResources(bReleaseChildren);

	if (EmbeddedContext.IsValid() && SelectionChangedHandle.IsValid())
	{
		EmbeddedContext->OnSelectionChangedEvent.Remove(SelectionChangedHandle);
		SelectionChangedHandle.Reset();
	}

	EmbeddedPanel.Reset();
	HostBorder.Reset();
	EmbeddedContext.Reset();
}

const FText UFancyMasterDetailView::GetPaletteCategory()
{
	return LOCTEXT("FancyDetailsPaletteCategory", "FancyDetails");
}

TSharedRef<SWidget> UFancyMasterDetailView::RebuildWidget()
{
	HostBorder = SNew(SBorder)
		.Padding(0.0f)
		.BorderImage(FAppStyle::GetBrush(TEXT("NoBorder")));

	RebuildEmbeddedPanel();
	return HostBorder.ToSharedRef();
}

void UFancyMasterDetailView::RebuildEmbeddedPanel()
{
	if (HostBorder.IsValid() == false)
	{
		return;
	}

	if (EmbeddedContext.IsValid() && SelectionChangedHandle.IsValid())
	{
		EmbeddedContext->OnSelectionChangedEvent.Remove(SelectionChangedHandle);
		SelectionChangedHandle.Reset();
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
				.Text(FText::Format(
					LOCTEXT("MasterDetailDesignTimeFmt", "FancyMasterDetailView (Container: {0})"),
					ContainerPropertyPath.IsNone() ? LOCTEXT("AutoFirstContainer", "Auto") : FText::FromName(ContainerPropertyPath)))
			]);
		return;
	}

	UObject* Target = TargetObject.Get();
	if (IsValid(Target) == false)
	{
		HostBorder->SetContent(
			SNew(STextBlock)
			.Text(LOCTEXT("MasterDetailNoTarget", "No Target Object")));
		return;
	}

	if (EmbeddedContext.IsValid() == false)
	{
		EmbeddedContext = MakeShared<FFancyDetailsContext>();
	}
	EmbeddedContext->SetTargetObject(Target);
	SelectionChangedHandle = EmbeddedContext->OnSelectionChangedEvent.AddUObject(
		this,
		&UFancyMasterDetailView::HandleContextSelectionChanged);

	const FFancyLayoutModel& Model = EmbeddedContext->GetLayoutModel();
	int32 MatchedContainerIdx = INDEX_NONE;
	if (ContainerPropertyPath.IsNone())
	{
		if (Model.Containers.Num() > 0)
		{
			MatchedContainerIdx = 0;
		}
	}
	else
	{
		const FString WantedPath = ContainerPropertyPath.ToString();
		for (int32 Idx = 0; Idx < Model.Containers.Num(); ++Idx)
		{
			if (Model.Containers[Idx].PropertyChain.ToPathString().Equals(WantedPath, ESearchCase::IgnoreCase))
			{
				MatchedContainerIdx = Idx;
				break;
			}
		}
	}

	if (MatchedContainerIdx == INDEX_NONE)
	{
		HostBorder->SetContent(
			SNew(STextBlock)
			.Text(LOCTEXT("MasterDetailNoContainer", "No matching Master-Detail container found.")));
		return;
	}

	FFancyPanelBuildArgs BuildArgs;
	BuildArgs.Context = EmbeddedContext;
	BuildArgs.PanelType = FName(TEXT("MasterDetail"));
	BuildArgs.ItemIndex = MatchedContainerIdx;

	EmbeddedPanel = FFancyPanelRegistry::Get().CreatePanel(BuildArgs);
	if (EmbeddedPanel.IsValid())
	{
		HostBorder->SetContent(EmbeddedPanel.ToSharedRef());
	}
	else
	{
		HostBorder->SetContent(
			SNew(STextBlock)
			.Text(LOCTEXT("MasterDetailFactoryMissing", "MasterDetail panel factory is not registered.")));
	}
}

void UFancyMasterDetailView::HandleContextSelectionChanged(FName ContainerPath, int32 ElementIndex)
{
	OnSelectionChangedEvent.Broadcast(ContainerPath, ElementIndex);
}

#undef LOCTEXT_NAMESPACE

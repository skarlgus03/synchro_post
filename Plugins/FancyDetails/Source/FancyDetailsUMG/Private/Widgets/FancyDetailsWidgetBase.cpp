#include "Widgets/FancyDetailsWidgetBase.h"

#include "Core/FancyDetailsContext.h"

void UFancyDetailsWidgetBase::BindFancyContext(TSharedPtr<FFancyDetailsContext> InContext)
{
	FancyContextWeak = InContext;
	if (InContext.IsValid())
	{
		SelectedContainerPath = InContext->GetSelectedContainerPath();
		SelectedElementIndex = InContext->GetSelectedElementIndex();
	}
	else
	{
		SelectedContainerPath = NAME_None;
		SelectedElementIndex = INDEX_NONE;
	}
}

void UFancyDetailsWidgetBase::NotifyTargetDataEdited(UObject* InTargetObject)
{
	TargetObject = InTargetObject;
	BP_OnTargetDataEdited(InTargetObject);
}

void UFancyDetailsWidgetBase::NotifyTargetEdited()
{
	if (TSharedPtr<FFancyDetailsContext> Context = FancyContextWeak.Pin())
	{
		Context->NotifyTargetEdited();
	}
}

UObject* UFancyDetailsWidgetBase::GetDisplayObject() const
{
	if (TSharedPtr<FFancyDetailsContext> Context = FancyContextWeak.Pin())
	{
		return Context->GetDisplayObject();
	}
	return TargetObject.Get();
}

void UFancyDetailsWidgetBase::SetPreviewData_Implementation(UObject* InTargetObject, FName InSubContext)
{
	TargetObject = InTargetObject;
	CurrentSubContext = InSubContext;

	if (TSharedPtr<FFancyDetailsContext> Context = FancyContextWeak.Pin())
	{
		SelectedContainerPath = Context->GetSelectedContainerPath();
		SelectedElementIndex = Context->GetSelectedElementIndex();
	}
	else
	{
		SelectedContainerPath = NAME_None;
		SelectedElementIndex = INDEX_NONE;
	}

	BP_OnTargetObjectChanged(InTargetObject, InSubContext);
}

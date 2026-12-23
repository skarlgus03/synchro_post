#include "Core/FancyDetailsContext.h"

#include "Core/FancyPropertyAnalyzer.h"
#include "Engine/Blueprint.h"
#include "FancyDetailsCoreModule.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Misc/DataValidation.h"
#include "ScopedTransaction.h"
#include "Serialization/FancyStyleSheetSerializer.h"
#include "UObject/Package.h"

FFancyDetailsContext::FFancyDetailsContext()
	: CurrentTheme(FFancyThemeData::MakeDefaultDark())
{
}

UObject* FFancyDetailsContext::ResolveEditableTarget(UObject* InObject, UBlueprint*& OutSourceBlueprint)
{
	OutSourceBlueprint = nullptr;
	if (IsValid(InObject) == false)
	{
		return nullptr;
	}

	if (UBlueprint* Blueprint = Cast<UBlueprint>(InObject))
	{
		if (Blueprint->GeneratedClass != nullptr)
		{
			if (UObject* CDO = Blueprint->GeneratedClass->GetDefaultObject(false))
			{
				OutSourceBlueprint = Blueprint;
				return CDO;
			}
		}
		return nullptr;
	}

	return InObject;
}

void FFancyDetailsContext::SetTargetObject(UObject* NewTarget)
{
	UBlueprint* ResolvedBP = nullptr;
	UObject* EditableTarget = ResolveEditableTarget(NewTarget, ResolvedBP);

	TargetObject = EditableTarget;
	SourceBlueprint = ResolvedBP;
	SelectedContainerPath = NAME_None;
	SelectedElementIndex = INDEX_NONE;

	if (IsValid(EditableTarget) == false)
	{
		LayoutModel = FFancyLayoutModel();
		ValidationSummary = FFancyValidationSummary();
		OnTargetChangedEvent.Broadcast(nullptr);
		return;
	}

	EditableTarget->SetFlags(RF_Transactional);

	FFancyLayoutModel AnalyzedModel = FFancyPropertyAnalyzer::AnalyzeObject(EditableTarget);
	TArray<FString> StyleWarnings;
	FFancyLayoutModel LoadedModel;
	if (FFancyStyleSheetSerializer::TryLoadStyleForClass(EditableTarget->GetClass(), AnalyzedModel, LoadedModel, StyleWarnings))
	{
		LayoutModel = MoveTemp(LoadedModel);
		for (const FString& Warning : StyleWarnings)
		{
			UE_LOG(LogFancyDetails, Warning, TEXT("[FancyDetails] StyleSheet 경고 | Class=%s Msg=%s"),
				*EditableTarget->GetClass()->GetName(),
				*Warning);
		}
	}
	else
	{
		LayoutModel = MoveTemp(AnalyzedModel);
	}

	CurrentTheme = FFancyThemeData::FindBuiltinOrDefault(LayoutModel.ThemeName);
	RunValidationNow();

	OnTargetChangedEvent.Broadcast(EditableTarget);
	OnLayoutChangedEvent.Broadcast();
	OnThemeChangedEvent.Broadcast(CurrentTheme);
}

UObject* FFancyDetailsContext::GetDisplayObject() const
{
	if (UBlueprint* BP = SourceBlueprint.Get())
	{
		return BP;
	}
	return TargetObject.Get();
}

bool FFancyDetailsContext::IsTargetAsset() const
{
	const UObject* DisplayObj = GetDisplayObject();
	return IsValid(DisplayObj) && DisplayObj->IsAsset();
}

void FFancyDetailsContext::NotifyTargetEdited()
{
	if (UBlueprint* BP = SourceBlueprint.Get())
	{
		// Data-Only Blueprint CDO 편집 시 원본 Blueprint 패키지가 Dirty로 표시되도록 동기화한다.
		FBlueprintEditorUtils::MarkBlueprintAsModified(BP);
	}
}

void FFancyDetailsContext::ApplyLayoutModel(const FFancyLayoutModel& NewModel)
{
	LayoutModel = NewModel;
	if (LayoutModel.ThemeName.IsNone() == false)
	{
		CurrentTheme = FFancyThemeData::FindBuiltinOrDefault(LayoutModel.ThemeName);
		OnThemeChangedEvent.Broadcast(CurrentTheme);
	}
	OnLayoutChangedEvent.Broadcast();
}

void FFancyDetailsContext::SetThemeByName(FName ThemeName)
{
	SetTheme(FFancyThemeData::FindBuiltinOrDefault(ThemeName));
}

void FFancyDetailsContext::SetTheme(const FFancyThemeData& NewTheme)
{
	CurrentTheme = NewTheme;
	LayoutModel.ThemeName = NewTheme.ThemeName;
	OnThemeChangedEvent.Broadcast(CurrentTheme);
}

void FFancyDetailsContext::SetUseCardStyle(bool bDoUseCardStyle)
{
	if (LayoutModel.bUseCardStyle == bDoUseCardStyle)
	{
		return;
	}
	LayoutModel.bUseCardStyle = bDoUseCardStyle;
	OnLayoutChangedEvent.Broadcast();
}

void FFancyDetailsContext::NotifyContainerSelection(FName ContainerPath, int32 ElementIndex)
{
	if (SelectedContainerPath == ContainerPath && SelectedElementIndex == ElementIndex)
	{
		return;
	}
	SelectedContainerPath = ContainerPath;
	SelectedElementIndex = ElementIndex;
	OnSelectionChangedEvent.Broadcast(SelectedContainerPath, SelectedElementIndex);
}

const FFancyValidationSummary& FFancyDetailsContext::RunValidationNow()
{
	ValidationSummary = FFancyValidationSummary();

	UObject* Target = TargetObject.Get();
	if (IsValid(Target) == false)
	{
		OnValidationUpdatedEvent.Broadcast(ValidationSummary);
		return ValidationSummary;
	}

	FDataValidationContext ValidationContext(
		/*InWasAssetLoadedForValidation*/ false,
		EDataValidationUsecase::Manual,
		TConstArrayView<FAssetData>());

	ValidationSummary.Result = Target->IsDataValid(ValidationContext);
	ValidationContext.SplitIssues(ValidationSummary.Warnings, ValidationSummary.Errors);

	OnValidationUpdatedEvent.Broadcast(ValidationSummary);
	return ValidationSummary;
}

bool FFancyDetailsContext::InvokeActionFunction(FName FunctionName)
{
	UObject* Target = TargetObject.Get();
	if (IsValid(Target) == false || FunctionName.IsNone())
	{
		return false;
	}

	UFunction* Func = Target->FindFunction(FunctionName);
	if (Func == nullptr || Func->NumParms > 0)
	{
		return false;
	}

	FScopedTransaction Transaction(FText::Format(
		NSLOCTEXT("FFancyDetailsContext", "InvokeActionTx", "FancyDetails Action: {0}"),
		Func->GetDisplayNameText()));

	Target->Modify();
	Target->ProcessEvent(Func, nullptr);
	NotifyTargetEdited();
	RunValidationNow();
	return true;
}

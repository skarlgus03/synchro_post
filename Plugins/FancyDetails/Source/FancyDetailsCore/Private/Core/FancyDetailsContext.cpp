#include "Core/FancyDetailsContext.h"

#include "Core/FancyPropertyAnalyzer.h"
#include "Engine/Blueprint.h"
#include "FancyDetailsCoreModule.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Misc/DataValidation.h"
#include "ScopedTransaction.h"
#include "Serialization/FancyStyleSheetSerializer.h"
#include "UObject/Package.h"
#include "UObject/Script.h"
#include "UObject/UObjectGlobals.h"

namespace FancyDetailsContextPrivate
{
	bool AreLayoutModelsEquivalent(const FFancyLayoutModel& A, const FFancyLayoutModel& B)
	{
		if (A.TargetClassPath != B.TargetClassPath
			|| A.bShowAssetBrowser != B.bShowAssetBrowser
			|| A.bShowValidationBanner != B.bShowValidationBanner
			|| A.bShowPreviewPanel != B.bShowPreviewPanel
			|| A.bUseCardStyle != B.bUseCardStyle
			|| A.ThemeName != B.ThemeName
			|| A.PreviewWidgetClassPath != B.PreviewWidgetClassPath
			|| A.FullOverrideWidgetClassPath != B.FullOverrideWidgetClassPath
			|| A.HiddenPropertyPaths != B.HiddenPropertyPaths
			|| A.DisabledContainerPaths != B.DisabledContainerPaths
			|| A.Containers.Num() != B.Containers.Num()
			|| A.CategoryTabs.Num() != B.CategoryTabs.Num()
			|| A.ExtraTabs.Num() != B.ExtraTabs.Num()
			|| A.Preview2DFields.Num() != B.Preview2DFields.Num()
			|| A.Preview3DFields.Num() != B.Preview3DFields.Num()
			|| A.ActionFunctions.Num() != B.ActionFunctions.Num())
		{
			return false;
		}

		for (int32 Idx = 0; Idx < A.Containers.Num(); ++Idx)
		{
			const FFancyContainerSpec& CA = A.Containers[Idx];
			const FFancyContainerSpec& CB = B.Containers[Idx];
			if (CA.PropertyChain.SegmentNames != CB.PropertyChain.SegmentNames
				|| CA.Kind != CB.Kind
				|| CA.DisplayName.EqualTo(CB.DisplayName) == false
				|| CA.TitlePropertyName != CB.TitlePropertyName
				|| CA.Aliases != CB.Aliases)
			{
				return false;
			}
		}

		for (int32 Idx = 0; Idx < A.CategoryTabs.Num(); ++Idx)
		{
			const FFancyCategoryTabSpec& TA = A.CategoryTabs[Idx];
			const FFancyCategoryTabSpec& TB = B.CategoryTabs[Idx];
			if (TA.TabName != TB.TabName
				|| TA.DisplayName.EqualTo(TB.DisplayName) == false
				|| TA.IncludedCategories != TB.IncludedCategories
				|| TA.ExplicitPropertyPaths != TB.ExplicitPropertyPaths)
			{
				return false;
			}
		}

		for (int32 Idx = 0; Idx < A.ExtraTabs.Num(); ++Idx)
		{
			const FFancyExtraTabSpec& EA = A.ExtraTabs[Idx];
			const FFancyExtraTabSpec& EB = B.ExtraTabs[Idx];
			if (EA.TabName != EB.TabName
				|| EA.DisplayName.EqualTo(EB.DisplayName) == false
				|| EA.WidgetClassPath != EB.WidgetClassPath)
			{
				return false;
			}
		}

		for (int32 Idx = 0; Idx < A.Preview2DFields.Num(); ++Idx)
		{
			const FFancyPreviewFieldSpec& PA = A.Preview2DFields[Idx];
			const FFancyPreviewFieldSpec& PB = B.Preview2DFields[Idx];
			if (PA.PropertyChain.SegmentNames != PB.PropertyChain.SegmentNames
				|| PA.ResourceKind != PB.ResourceKind
				|| PA.bIsPrimary != PB.bIsPrimary
				|| PA.bIsSoftReference != PB.bIsSoftReference)
			{
				return false;
			}
		}

		for (int32 Idx = 0; Idx < A.Preview3DFields.Num(); ++Idx)
		{
			const FFancyPreviewFieldSpec& PA = A.Preview3DFields[Idx];
			const FFancyPreviewFieldSpec& PB = B.Preview3DFields[Idx];
			if (PA.PropertyChain.SegmentNames != PB.PropertyChain.SegmentNames
				|| PA.ResourceKind != PB.ResourceKind
				|| PA.bIsPrimary != PB.bIsPrimary
				|| PA.bIsSoftReference != PB.bIsSoftReference)
			{
				return false;
			}
		}

		return true;
	}
}

FFancyDetailsContext::FFancyDetailsContext()
	: CurrentTheme(FFancyThemeData::MakeDefaultDark())
{
	// BP 리컴파일 등으로 대상 CDO/오브젝트가 교체될 때 컨텍스트가 옛 객체를 붙잡지 않도록 추적한다.
	ObjectsReplacedHandle = FCoreUObjectDelegates::OnObjectsReplaced.AddRaw(
		this,
		&FFancyDetailsContext::HandleObjectsReplaced);
}

FFancyDetailsContext::~FFancyDetailsContext()
{
	if (ObjectsReplacedHandle.IsValid())
	{
		FCoreUObjectDelegates::OnObjectsReplaced.Remove(ObjectsReplacedHandle);
		ObjectsReplacedHandle.Reset();
	}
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
	// 대상 전환 시작 시점에 창이 활성 프리뷰 패널들을 먼저 숨김으로 전환하도록 알려,
	// OnTargetChangedEvent 단계에서 곧 비활성이 될 패널이 Soft 에셋을 미리 로드하는 경로를 차단한다.
	OnTargetChangingEvent.Broadcast();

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

	const FName PreviousThemeName = CurrentTheme.ThemeName;

	FFancyLayoutModel AnalyzedModel = FFancyPropertyAnalyzer::AnalyzeObject(EditableTarget);
	TArray<FString> StyleWarnings;
	FFancyLayoutModel LoadedModel;
	if (FFancyStyleSheetSerializer::TryLoadStyleForClass(EditableTarget->GetClass(), AnalyzedModel, LoadedModel, StyleWarnings))
	{
		LayoutModel = MoveTemp(LoadedModel);
	}
	else
	{
		LayoutModel = MoveTemp(AnalyzedModel);
	}

	// 로드 성공·실패와 무관하게 발생한 스타일 시트 경고는 항상 기록한다.
	for (const FString& Warning : StyleWarnings)
	{
		UE_LOG(LogFancyDetails, Warning, TEXT("[FancyDetails] StyleSheet 경고 | Class=%s Msg=%s"),
			*EditableTarget->GetClass()->GetName(),
			*Warning);
	}

	TArray<FString> ThemeWarnings;
	CurrentTheme = FFancyThemeData::LoadThemeOrBuiltin(LayoutModel.ThemeName, &ThemeWarnings);
	for (const FString& Warning : ThemeWarnings)
	{
		UE_LOG(LogFancyDetails, Warning, TEXT("[FancyDetails] Theme 경고 | Theme=%s Msg=%s"),
			*LayoutModel.ThemeName.ToString(),
			*Warning);
	}

	// 사용자가 이 창에서 직접 조절한 UI Scale / FontSizeOffset은 같은 창의 다른 에셋으로 넘어가도 유지한다.
	if (bHasUserUIScaleOverride)
	{
		LayoutModel.UIScale = UserUIScaleOverride;
	}
	if (bHasUserFontSizeOffsetOverride)
	{
		CurrentTheme.FontSizeOffset = UserFontSizeOffsetOverride;
	}
	RunValidationNow();

	OnTargetChangedEvent.Broadcast(EditableTarget);
	OnLayoutChangedEvent.Broadcast();
	if (CurrentTheme.ThemeName != PreviousThemeName)
	{
		OnThemeChangedEvent.Broadcast(CurrentTheme);
	}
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
	OnDataEditedEvent.Broadcast();
}

void FFancyDetailsContext::ApplyLayoutModel(const FFancyLayoutModel& NewModel)
{
	LayoutModel = NewModel;
	if (LayoutModel.ThemeName.IsNone() == false)
	{
		TArray<FString> ThemeWarnings;
		CurrentTheme = FFancyThemeData::LoadThemeOrBuiltin(LayoutModel.ThemeName, &ThemeWarnings);
		for (const FString& Warning : ThemeWarnings)
		{
			UE_LOG(LogFancyDetails, Warning, TEXT("[FancyDetails] Theme 경고 | Theme=%s Msg=%s"),
				*LayoutModel.ThemeName.ToString(),
				*Warning);
		}
		OnThemeChangedEvent.Broadcast(CurrentTheme);
	}
	OnLayoutChangedEvent.Broadcast();
}

void FFancyDetailsContext::SetThemeByName(FName ThemeName)
{
	TArray<FString> ThemeWarnings;
	FFancyThemeData LoadedTheme = FFancyThemeData::LoadThemeOrBuiltin(ThemeName, &ThemeWarnings);
	for (const FString& Warning : ThemeWarnings)
	{
		UE_LOG(LogFancyDetails, Warning, TEXT("[FancyDetails] Theme 경고 | Theme=%s Msg=%s"),
			*ThemeName.ToString(),
			*Warning);
	}
	CurrentTheme = LoadedTheme;
	if (bHasUserFontSizeOffsetOverride)
	{
		CurrentTheme.FontSizeOffset = UserFontSizeOffsetOverride;
	}
	// 파일 파싱 실패로 DefaultDark로 폴백하더라도 요청한 테마 이름은 유지해 파일 복구 시 Hot Reload가 다시 잡게 한다.
	LayoutModel.ThemeName = ThemeName.IsNone() ? CurrentTheme.ThemeName : ThemeName;
	OnThemeChangedEvent.Broadcast(CurrentTheme);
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

void FFancyDetailsContext::SetUIScale(float NewScale)
{
	const float Clamped = FMath::Clamp(NewScale, 0.85f, 1.35f);
	bHasUserUIScaleOverride = true;
	UserUIScaleOverride = Clamped;
	if (FMath::IsNearlyEqual(LayoutModel.UIScale, Clamped, 0.001f))
	{
		return;
	}
	LayoutModel.UIScale = Clamped;
	OnThemeChangedEvent.Broadcast(CurrentTheme);
}

void FFancyDetailsContext::SetFontSizeOffset(float NewOffset)
{
	const float Clamped = FMath::Clamp(NewOffset, -2.0f, 6.0f);
	bHasUserFontSizeOffsetOverride = true;
	UserFontSizeOffsetOverride = Clamped;
	if (FMath::IsNearlyEqual(CurrentTheme.FontSizeOffset, Clamped, 0.01f))
	{
		return;
	}
	CurrentTheme.FontSizeOffset = Clamped;
	OnThemeChangedEvent.Broadcast(CurrentTheme);
}

void FFancyDetailsContext::SetCustomFontPath(const FString& NewFontPath)
{
	const FString Trimmed = NewFontPath.TrimStartAndEnd();
	if (CurrentTheme.FontPath.Equals(Trimmed))
	{
		return;
	}
	CurrentTheme.FontPath = Trimmed;
	OnThemeChangedEvent.Broadcast(CurrentTheme);
}

void FFancyDetailsContext::SetShowPreviewPanel(bool bDoShowPreviewPanel)
{
	// 프리뷰 토글만으로 편집 중인 탭·DetailsView를 재구성하지 않도록 LayoutModel 값만 동기화한다.
	LayoutModel.bShowPreviewPanel = bDoShowPreviewPanel;
}

void FFancyDetailsContext::ReloadStyleAndThemeFromDisk(bool bDoReloadStyle, bool bDoReloadTheme)
{
	UObject* Target = TargetObject.Get();
	if (IsValid(Target) == false)
	{
		return;
	}

	bool bLayoutActuallyChanged = false;
	if (bDoReloadStyle)
	{
		// 외부 .fancystyle.json 수정 Hot Reload 시에는 파일의 uiScale 설정을 존중한다.
		bHasUserUIScaleOverride = false;
		FFancyLayoutModel AnalyzedModel = FFancyPropertyAnalyzer::AnalyzeObject(Target);
		TArray<FString> StyleWarnings;
		FFancyLayoutModel LoadedModel;
		FFancyLayoutModel NextModel;
		if (FFancyStyleSheetSerializer::TryLoadStyleForClass(Target->GetClass(), AnalyzedModel, LoadedModel, StyleWarnings))
		{
			NextModel = MoveTemp(LoadedModel);
		}
		else
		{
			NextModel = MoveTemp(AnalyzedModel);
		}

		for (const FString& Warning : StyleWarnings)
		{
			UE_LOG(LogFancyDetails, Warning, TEXT("[FancyDetails] StyleSheet Hot Reload 경고 | Class=%s Msg=%s"),
				*Target->GetClass()->GetName(),
				*Warning);
		}

		if (FancyDetailsContextPrivate::AreLayoutModelsEquivalent(LayoutModel, NextModel) == false)
		{
			LayoutModel = MoveTemp(NextModel);
			bLayoutActuallyChanged = true;
		}
	}

	if (bDoReloadTheme || bLayoutActuallyChanged)
	{
		if (bDoReloadTheme)
		{
			bHasUserFontSizeOffsetOverride = false;
		}
		const FName RequestedThemeName = LayoutModel.ThemeName.IsNone() ? CurrentTheme.ThemeName : LayoutModel.ThemeName;
		TArray<FString> ThemeWarnings;
		FFancyThemeData NextTheme = FFancyThemeData::LoadThemeOrBuiltin(RequestedThemeName, &ThemeWarnings);

		for (const FString& Warning : ThemeWarnings)
		{
			UE_LOG(LogFancyDetails, Warning, TEXT("[FancyDetails] Theme Hot Reload 경고 | Theme=%s Msg=%s"),
				*RequestedThemeName.ToString(),
				*Warning);
		}

		// 폴백 시에도 LayoutModel.ThemeName은 요청한 이름을 유지해 테마 파일이 복구되면 다시 자동 반영되도록 한다.
		if (CurrentTheme.EqualsPalette(NextTheme) == false)
		{
			CurrentTheme = MoveTemp(NextTheme);
			OnThemeChangedEvent.Broadcast(CurrentTheme);
		}
	}

	if (bLayoutActuallyChanged)
	{
		OnLayoutChangedEvent.Broadcast();
	}
}

void FFancyDetailsContext::NotifyContainerSelection(FName ContainerPath, int32 ElementIndex, bool bForceNotify)
{
	if (bForceNotify == false && SelectedContainerPath == ContainerPath && SelectedElementIndex == ElementIndex)
	{
		return;
	}
	SelectedContainerPath = ContainerPath;
	SelectedElementIndex = ElementIndex;
	OnSelectionChangingEvent.Broadcast();
	OnSelectionChangedEvent.Broadcast(SelectedContainerPath, SelectedElementIndex);
	OnSelectionChangedCompletedEvent.Broadcast();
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

	// 엔진 PropertyCustomizationHelpers와 동일하게 에디터 스크립트 실행 가드 안에서 호출한다.
	FEditorScriptExecutionGuard ScriptGuard;
	Target->Modify();
	Target->ProcessEvent(Func, nullptr);
	NotifyTargetEdited();
	RunValidationNow();
	return true;
}

void FFancyDetailsContext::HandleObjectsReplaced(const TMap<UObject*, UObject*>& ReplacementMap)
{
	// SDetailsView::ReplaceObjects(SDetailsView.cpp:926)와 동일하게
	// 이미 GC/교체 표시된 옛 객체도 찾을 수 있도록 GetEvenIfUnreachable()로 조회한다.
	UObject* OldBP = SourceBlueprint.GetEvenIfUnreachable();
	if (OldBP != nullptr)
	{
		if (UObject* NewBPObj = ReplacementMap.FindRef(OldBP))
		{
			if (UBlueprint* NewBP = Cast<UBlueprint>(NewBPObj))
			{
				SourceBlueprint = NewBP;
			}
		}
	}

	UObject* OldTarget = TargetObject.GetEvenIfUnreachable();
	UObject* Replacement = (OldTarget != nullptr) ? ReplacementMap.FindRef(OldTarget) : nullptr;
	if (Replacement == nullptr)
	{
		if (UBlueprint* BP = SourceBlueprint.Get())
		{
			if (BP->GeneratedClass != nullptr)
			{
				UObject* CurrentCDO = BP->GeneratedClass->GetDefaultObject(false);
				if (IsValid(CurrentCDO) && CurrentCDO != OldTarget)
				{
					Replacement = CurrentCDO;
				}
			}
		}
	}

	if (IsValid(Replacement) == false || Replacement == OldTarget)
	{
		return;
	}

	TGuardValue<bool> ReplacingGuard(bIsReplacingTargetObject, true);

	TargetObject = Replacement;
	Replacement->SetFlags(RF_Transactional);

	const FName PreviousThemeName = LayoutModel.ThemeName.IsNone() ? CurrentTheme.ThemeName : LayoutModel.ThemeName;
	const bool bPrevUseCard = LayoutModel.bUseCardStyle;
	const bool bPrevShowPreview = LayoutModel.bShowPreviewPanel;

	FFancyLayoutModel AnalyzedModel = FFancyPropertyAnalyzer::AnalyzeObject(Replacement);
	TArray<FString> StyleWarnings;
	FFancyLayoutModel LoadedModel;
	if (FFancyStyleSheetSerializer::TryLoadStyleForClass(Replacement->GetClass(), AnalyzedModel, LoadedModel, StyleWarnings))
	{
		LayoutModel = MoveTemp(LoadedModel);
	}
	else
	{
		LayoutModel = MoveTemp(AnalyzedModel);
	}

	for (const FString& Warning : StyleWarnings)
	{
		UE_LOG(LogFancyDetails, Warning, TEXT("[FancyDetails] StyleSheet 경고(교체 재바인딩) | Class=%s Msg=%s"),
			*Replacement->GetClass()->GetName(),
			*Warning);
	}

	LayoutModel.bUseCardStyle = bPrevUseCard;
	LayoutModel.bShowPreviewPanel = bPrevShowPreview;
	TArray<FString> ThemeWarnings;
	const FName TargetThemeName = PreviousThemeName.IsNone() ? LayoutModel.ThemeName : PreviousThemeName;
	CurrentTheme = FFancyThemeData::LoadThemeOrBuiltin(TargetThemeName, &ThemeWarnings);
	for (const FString& Warning : ThemeWarnings)
	{
		UE_LOG(LogFancyDetails, Warning, TEXT("[FancyDetails] Theme 경고(교체 재바인딩) | Theme=%s Msg=%s"),
			*TargetThemeName.ToString(),
			*Warning);
	}
	LayoutModel.ThemeName = TargetThemeName;

	RunValidationNow();
	OnTargetChangedEvent.Broadcast(Replacement);
	OnLayoutChangedEvent.Broadcast();
	OnDataEditedEvent.Broadcast();
}

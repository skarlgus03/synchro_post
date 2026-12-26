#include "Core/FancyPropertyAnalyzer.h"

#include "Animation/AnimationAsset.h"
#include "Core/FancyPanelRegistry.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "FXSystemAsset.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInterface.h"
#include "Styling/SlateBrush.h"
#include "UObject/UnrealType.h"

namespace FancyPropertyAnalyzerPrivate
{
	const FName MetaShowOnlyInnerProperties(TEXT("ShowOnlyInnerProperties"));
	const FName MetaTitleProperty(TEXT("TitleProperty"));
	const FName MetaCategory(TEXT("Category"));
	const FName MetaCallInEditor(TEXT("CallInEditor"));

	// 정식 Fancy* 메타 태그 + 기존 DAEditor* 별칭 호환
	const FName MetaFancyPreview(TEXT("FancyPreview"));
	const FName MetaAliasPreview(TEXT("DAEditorPreview"));

	const FName MetaFancyMasterDetail(TEXT("FancyMasterDetail"));
	const FName MetaAliasMasterDetail(TEXT("DAEditorMasterDetail"));

	const FName MetaFancyInline(TEXT("FancyInline"));
	const FName MetaAliasInline(TEXT("DAEditorInline"));

	const FName MetaFancyHide(TEXT("FancyHide"));
	const FName MetaAliasHide(TEXT("DAEditorHide"));

	const FName MetaFancyMasterTitle(TEXT("FancyMasterTitle"));
	const FName MetaAliasMasterTitle(TEXT("DAEditorMasterTitle"));

	const FName MetaFancyTab(TEXT("FancyTab"));
	const FName MetaAliasTab(TEXT("DAEditorTab"));

	const FName MetaFancyShowBrowser(TEXT("FancyShowBrowser"));
	const FName MetaAliasShowBrowser(TEXT("DAEditorShowBrowser"));

	const FName MetaFancyPreviewWidget(TEXT("FancyPreviewWidget"));
	const FName MetaAliasPreviewWidget(TEXT("DAEditorPreviewWidget"));

	const FName MetaFancyFullOverrideWidget(TEXT("FancyFullOverrideWidget"));
	const FName MetaAliasFullOverrideWidget(TEXT("DAEditorFullOverrideWidget"));

	constexpr int32 AutoSplitCategoryThreshold = 3;
	constexpr int32 AutoSplitSubCategoryThreshold = 2;

	bool HasMetaOrAlias(const FField* Field, FName Primary, FName Alias)
	{
		if (Field == nullptr)
		{
			return false;
		}
		return Field->HasMetaData(Primary) || Field->HasMetaData(Alias);
	}

	FString GetMetaOrAlias(const FField* Field, FName Primary, FName Alias)
	{
		if (Field == nullptr)
		{
			return FString();
		}
		if (Field->HasMetaData(Primary))
		{
			return Field->GetMetaData(Primary);
		}
		if (Field->HasMetaData(Alias))
		{
			return Field->GetMetaData(Alias);
		}
		return FString();
	}

	bool IsEditableProperty(const FProperty* Property)
	{
		if (Property == nullptr)
		{
			return false;
		}
		if (Property->HasAnyPropertyFlags(CPF_Edit) == false)
		{
			return false;
		}
		if (Property->HasAnyPropertyFlags(CPF_Deprecated | CPF_Transient))
		{
			return false;
		}
		return true;
	}

	bool IsInstancedObjectProperty(const FProperty* Property)
	{
		const FObjectPropertyBase* ObjProp = CastField<FObjectPropertyBase>(Property);
		if (ObjProp == nullptr || ObjProp->PropertyClass == nullptr)
		{
			return false;
		}
		if (Property->IsA<FClassProperty>() || Property->IsA<FSoftClassProperty>())
		{
			return false;
		}
		return Property->HasAnyPropertyFlags(CPF_InstancedReference | CPF_ExportObject);
	}

	/** TitleProperty 메타가 "{Name}" 같은 포맷 표현식일 때 첫 식별자를 추출한다. */
	FName ExtractFieldNameFromTitleMeta(const FString& RawMeta)
	{
		FString Trimmed = RawMeta.TrimStartAndEnd();
		if (Trimmed.IsEmpty())
		{
			return NAME_None;
		}

		int32 OpenBrace = INDEX_NONE;
		int32 CloseBrace = INDEX_NONE;
		if (Trimmed.FindChar(TEXT('{'), OpenBrace) && Trimmed.FindChar(TEXT('}'), CloseBrace) && CloseBrace > OpenBrace + 1)
		{
			Trimmed = Trimmed.Mid(OpenBrace + 1, CloseBrace - OpenBrace - 1).TrimStartAndEnd();
		}

		return FName(*Trimmed);
	}

	FString GetRawCategoryPath(const FProperty* Property)
	{
		if (Property == nullptr)
		{
			return TEXT("Default");
		}
		FString CategoryStr = Property->GetMetaData(MetaCategory).TrimStartAndEnd();
		if (CategoryStr.IsEmpty())
		{
			return TEXT("Default");
		}
		return CategoryStr;
	}

	FName GetTopCategoryName(const FString& RawCategoryPath)
	{
		FString TopCategory;
		if (RawCategoryPath.Split(TEXT("|"), &TopCategory, nullptr))
		{
			TopCategory.TrimStartAndEndInline();
			if (TopCategory.IsEmpty() == false)
			{
				return FName(*TopCategory);
			}
		}
		return FName(*RawCategoryPath);
	}

	/** "Skill|Data|Sub" → ("Skill|Data", "Data")처럼 2단계 서브카테고리 키와 표시명을 추출한다. */
	bool ExtractSecondLevelCategory(const FString& RawCategoryPath, FName& OutFullSecondLevel, FText& OutDisplayName)
	{
		TArray<FString> Parts;
		RawCategoryPath.ParseIntoArray(Parts, TEXT("|"), true);
		if (Parts.Num() < 2)
		{
			return false;
		}

		const FString First = Parts[0].TrimStartAndEnd();
		const FString Second = Parts[1].TrimStartAndEnd();
		if (First.IsEmpty() || Second.IsEmpty())
		{
			return false;
		}

		OutFullSecondLevel = FName(*(First + TEXT("|") + Second));
		OutDisplayName = FText::FromString(Second);
		return true;
	}

	int32 CountEditableFields(const UScriptStruct* ScriptStruct)
	{
		if (ScriptStruct == nullptr)
		{
			return 0;
		}

		int32 Count = 0;
		for (TFieldIterator<FProperty> It(ScriptStruct); It; ++It)
		{
			if (IsEditableProperty(*It))
			{
				++Count;
			}
		}
		return Count;
	}

	bool IsSmallBuiltinStruct(const UScriptStruct* ScriptStruct)
	{
		if (ScriptStruct == nullptr)
		{
			return true;
		}

		static const TSet<FName> InlineStructNames = {
			NAME_Vector,
			NAME_Vector2D,
			NAME_Vector4,
			NAME_Rotator,
			NAME_Quat,
			NAME_Transform,
			NAME_Color,
			NAME_LinearColor,
			FName(TEXT("IntPoint")),
			FName(TEXT("IntVector")),
			FName(TEXT("GameplayTag")),
			FName(TEXT("GameplayTagContainer")),
			FName(TEXT("SoftObjectPath")),
			FName(TEXT("SoftClassPath")),
			FName(TEXT("PrimaryAssetId")),
		};

		return InlineStructNames.Contains(ScriptStruct->GetFName());
	}

	bool IsPathHidden(const FString& PathStr, const TArray<FString>& HiddenPaths)
	{
		for (const FString& Hidden : HiddenPaths)
		{
			if (Hidden.IsEmpty())
			{
				continue;
			}
			// 정확 일치뿐만 아니라 부모 구조체 경로("Visual") 숨김 시 하위("Visual.Mesh")도 함께 제외한다.
			if (PathStr.Equals(Hidden, ESearchCase::IgnoreCase)
				|| (PathStr.Len() > Hidden.Len()
					&& PathStr[Hidden.Len()] == TEXT('.')
					&& PathStr.StartsWith(Hidden, ESearchCase::IgnoreCase)))
			{
				return true;
			}
		}
		return false;
	}

	/**
	 * UCLASS 메타 태그(FancyPreviewWidget / FancyFullOverrideWidget)와
	 * FFancyPanelRegistry의 C++ 등록 UI 오버라이드를 FFancyLayoutModel에 반영한다.
	 */
	void ApplyClassUIOverrides(const UClass* TargetClass, FFancyLayoutModel& InOutModel)
	{
		if (TargetClass == nullptr)
		{
			return;
		}

		auto GetClassMetaOrAlias = [](const UClass* InClass, FName Primary, FName Alias) -> FString
		{
			if (InClass->HasMetaData(Primary))
			{
				return InClass->GetMetaData(Primary).TrimStartAndEnd();
			}
			if (InClass->HasMetaData(Alias))
			{
				return InClass->GetMetaData(Alias).TrimStartAndEnd();
			}
			return FString();
		};

		const FString MetaPreviewPath = GetClassMetaOrAlias(TargetClass, MetaFancyPreviewWidget, MetaAliasPreviewWidget);
		if (MetaPreviewPath.IsEmpty() == false)
		{
			InOutModel.PreviewWidgetClassPath = MetaPreviewPath;
		}

		const FString MetaFullPath = GetClassMetaOrAlias(TargetClass, MetaFancyFullOverrideWidget, MetaAliasFullOverrideWidget);
		if (MetaFullPath.IsEmpty() == false)
		{
			InOutModel.FullOverrideWidgetClassPath = MetaFullPath;
		}

		FFancyClassUIOverrideSpec RegisteredSpec;
		if (FFancyPanelRegistry::Get().FindClassUIOverride(TargetClass, RegisteredSpec))
		{
			if (RegisteredSpec.PreviewWidgetClassPath.IsEmpty() == false)
			{
				InOutModel.PreviewWidgetClassPath = RegisteredSpec.PreviewWidgetClassPath;
			}
			if (RegisteredSpec.FullOverrideWidgetClassPath.IsEmpty() == false)
			{
				InOutModel.FullOverrideWidgetClassPath = RegisteredSpec.FullOverrideWidgetClassPath;
			}
			for (const FFancyExtraTabSpec& ExtraTab : RegisteredSpec.ExtraTabs)
			{
				if (ExtraTab.TabName.IsNone() || ExtraTab.WidgetClassPath.IsEmpty())
				{
					continue;
				}

				FFancyExtraTabSpec* Existing = InOutModel.ExtraTabs.FindByPredicate(
					[&ExtraTab](const FFancyExtraTabSpec& Candidate)
					{
						return Candidate.TabName == ExtraTab.TabName;
					});
				if (Existing != nullptr)
				{
					*Existing = ExtraTab;
				}
				else
				{
					InOutModel.ExtraTabs.Add(ExtraTab);
				}
			}
		}
	}

	/**
	 * Niagara 모듈을 직접 링크하지 않고도 UNiagaraSystem(UFXSystemAsset 파생, NiagaraSystem.h:239)을 식별한다.
	 */
	bool IsNiagaraSystemClass(const UClass* InClass)
	{
		if (InClass == nullptr || InClass->IsChildOf(UFXSystemAsset::StaticClass()) == false)
		{
			return false;
		}
		static const FName NiagaraSystemClassName(TEXT("NiagaraSystem"));
		for (const UClass* Cur = InClass; Cur != nullptr; Cur = Cur->GetSuperClass())
		{
			if (Cur->GetFName() == NiagaraSystemClassName)
			{
				return true;
			}
		}
		return false;
	}
}

FString FFancyPropertyChain::ToPathString() const
{
	FString Result;
	for (int32 Index = 0; Index < SegmentNames.Num(); ++Index)
	{
		if (Index > 0)
		{
			Result.AppendChar(TEXT('.'));
		}
		Result.Append(SegmentNames[Index].ToString());
	}
	return Result;
}

FName FFancyPropertyChain::GetLeafName() const
{
	if (SegmentNames.Num() == 0)
	{
		return NAME_None;
	}
	return SegmentNames.Last();
}

FFancyPropertyChain FFancyPropertyChain::FromPathString(const FString& InPath)
{
	FFancyPropertyChain Chain;
	TArray<FString> Parts;
	InPath.ParseIntoArray(Parts, TEXT("."), true);
	for (const FString& Part : Parts)
	{
		const FString Trimmed = Part.TrimStartAndEnd();
		if (Trimmed.IsEmpty() == false)
		{
			Chain.SegmentNames.Add(FName(*Trimmed));
		}
	}
	return Chain;
}

FFancyLayoutModel FFancyPropertyAnalyzer::AnalyzeObject(const UObject* TargetObject)
{
	FFancyLayoutModel Model;
	if (IsValid(TargetObject) == false)
	{
		return Model;
	}

	const UClass* TargetClass = TargetObject->GetClass();
	Model.TargetClass = TargetClass;
	Model.TargetClassPath = TargetClass->GetPathName();
	Model.bShowAssetBrowser =
		TargetClass->HasMetaData(FancyPropertyAnalyzerPrivate::MetaFancyShowBrowser) ||
		TargetClass->HasMetaData(FancyPropertyAnalyzerPrivate::MetaAliasShowBrowser);

	TArray<FName> CurrentChain;
	TSet<const UStruct*> VisitedStructs;
	VisitedStructs.Add(TargetClass);

	TMap<FName, TArray<FString>> CustomTabPaths;
	TArray<FString> RawCategoryPaths;
	AnalyzeStructRecursive(
		TargetClass,
		TargetObject,
		/*bContainersOnly*/ false,
		CurrentChain,
		VisitedStructs,
		CustomTabPaths,
		RawCategoryPaths,
		Model);

	CollectCallInEditorFunctions(TargetClass, Model);
	BuildCategoryTabs(CustomTabPaths, RawCategoryPaths, Model);
	FancyPropertyAnalyzerPrivate::ApplyClassUIOverrides(TargetClass, Model);

	// FancyPreview 메타가 지정된 필드를 최우선 기본 프리뷰(0번)로 올린다.
	Model.Preview2DFields.StableSort([](const FFancyPreviewFieldSpec& A, const FFancyPreviewFieldSpec& B)
	{
		return A.bIsPrimary && B.bIsPrimary == false;
	});
	Model.Preview3DFields.StableSort([](const FFancyPreviewFieldSpec& A, const FFancyPreviewFieldSpec& B)
	{
		return A.bIsPrimary && B.bIsPrimary == false;
	});

	return Model;
}

FFancyLayoutModel FFancyPropertyAnalyzer::AnalyzeClass(const UClass* TargetClass)
{
	FFancyLayoutModel Model;
	if (TargetClass == nullptr)
	{
		return Model;
	}

	Model.TargetClass = TargetClass;
	Model.TargetClassPath = TargetClass->GetPathName();
	Model.bShowAssetBrowser =
		TargetClass->HasMetaData(FancyPropertyAnalyzerPrivate::MetaFancyShowBrowser) ||
		TargetClass->HasMetaData(FancyPropertyAnalyzerPrivate::MetaAliasShowBrowser);

	TArray<FName> CurrentChain;
	TSet<const UStruct*> VisitedStructs;
	VisitedStructs.Add(TargetClass);

	TMap<FName, TArray<FString>> CustomTabPaths;
	TArray<FString> RawCategoryPaths;
	AnalyzeStructRecursive(
		TargetClass,
		/*CurrentContainerPtr*/ nullptr,
		/*bContainersOnly*/ false,
		CurrentChain,
		VisitedStructs,
		CustomTabPaths,
		RawCategoryPaths,
		Model);

	CollectCallInEditorFunctions(TargetClass, Model);
	BuildCategoryTabs(CustomTabPaths, RawCategoryPaths, Model);
	FancyPropertyAnalyzerPrivate::ApplyClassUIOverrides(TargetClass, Model);

	Model.Preview2DFields.StableSort([](const FFancyPreviewFieldSpec& A, const FFancyPreviewFieldSpec& B)
	{
		return A.bIsPrimary && B.bIsPrimary == false;
	});
	Model.Preview3DFields.StableSort([](const FFancyPreviewFieldSpec& A, const FFancyPreviewFieldSpec& B)
	{
		return A.bIsPrimary && B.bIsPrimary == false;
	});

	return Model;
}

const FProperty* FFancyPropertyAnalyzer::FindPropertyByChain(const UStruct* RootStruct, const FFancyPropertyChain& Chain)
{
	if (RootStruct == nullptr || Chain.IsValid() == false)
	{
		return nullptr;
	}

	const UStruct* CurrentStruct = RootStruct;
	const FProperty* FoundProp = nullptr;

	for (int32 Index = 0; Index < Chain.SegmentNames.Num(); ++Index)
	{
		if (CurrentStruct == nullptr)
		{
			return nullptr;
		}

		FoundProp = CurrentStruct->FindPropertyByName(Chain.SegmentNames[Index]);
		if (FoundProp == nullptr)
		{
			return nullptr;
		}

		if (Index + 1 < Chain.SegmentNames.Num())
		{
			if (const FStructProperty* StructProp = CastField<FStructProperty>(FoundProp))
			{
				CurrentStruct = StructProp->Struct;
			}
			else if (const FObjectPropertyBase* ObjProp = CastField<FObjectPropertyBase>(FoundProp))
			{
				CurrentStruct = ObjProp->PropertyClass;
			}
			else
			{
				CurrentStruct = nullptr;
			}
		}
	}

	return FoundProp;
}

void FFancyPropertyAnalyzer::ResolvePreview2DItems(
	const UObject* TargetObject,
	const FFancyLayoutModel& LayoutModel,
	FName SelectedContainerPath,
	int32 SelectedElementIndex,
	TArray<FFancyResolvedPreview2DItem>& OutItems)
{
	OutItems.Reset();
	if (IsValid(TargetObject) == false)
	{
		return;
	}

	// 1) 현재 선택된 Master-Detail 항목 내부의 2D 리소스를 먼저 동적 추출한다.
	if (SelectedContainerPath.IsNone() == false && SelectedElementIndex != INDEX_NONE)
	{
		const UStruct* ElementStruct = nullptr;
		const void* ElementPtr = nullptr;
		if (ResolveSelectedContainerElement(TargetObject, SelectedContainerPath, SelectedElementIndex, ElementStruct, ElementPtr)
			&& ElementStruct != nullptr
			&& ElementPtr != nullptr)
		{
			TArray<FName> SubChain;
			TSet<const UStruct*> VisitedStructs;
			VisitedStructs.Add(ElementStruct);
			TArray<FFancyPreviewFieldSpec> SelectedSpecs;
			CollectNestedPreview2DFields(ElementStruct, SubChain, VisitedStructs, /*bFromSelectedItem*/ true, SelectedSpecs);

			for (const FFancyPreviewFieldSpec& Spec : SelectedSpecs)
			{
				const FString SubPath = Spec.PropertyChain.ToPathString();
				const FString QualifiedPath = SelectedContainerPath.ToString() + TEXT(".") + SubPath;
				if (FancyPropertyAnalyzerPrivate::IsPathHidden(SubPath, LayoutModel.HiddenPropertyPaths)
					|| FancyPropertyAnalyzerPrivate::IsPathHidden(QualifiedPath, LayoutModel.HiddenPropertyPaths))
				{
					continue;
				}

				FFancyResolvedPreview2DItem ResolvedItem;
				if (BuildResolvedPreview2DItem(ElementStruct, ElementPtr, Spec, ResolvedItem))
				{
					OutItems.Add(MoveTemp(ResolvedItem));
				}
			}
		}
	}

	// 2) 루트 객체에 선언된 2D 리소스 필드를 읽는다 (TSoftObjectPtr는 강제 로드하지 않음).
	const UClass* TargetClass = TargetObject->GetClass();
	for (const FFancyPreviewFieldSpec& Spec : LayoutModel.Preview2DFields)
	{
		if (FancyPropertyAnalyzerPrivate::IsPathHidden(Spec.PropertyChain.ToPathString(), LayoutModel.HiddenPropertyPaths))
		{
			continue;
		}

		FFancyResolvedPreview2DItem ResolvedItem;
		if (BuildResolvedPreview2DItem(TargetClass, TargetObject, Spec, ResolvedItem))
		{
			OutItems.Add(MoveTemp(ResolvedItem));
		}
	}

	// 우선순위: 선택 항목의 FancyPreview > 선택 항목 일반 > 루트 FancyPreview > 루트 일반
	OutItems.StableSort([](const FFancyResolvedPreview2DItem& A, const FFancyResolvedPreview2DItem& B)
	{
		const int32 PriorityA = (A.Spec.bFromSelectedContainerItem ? 2 : 0) + (A.Spec.bIsPrimary ? 1 : 0);
		const int32 PriorityB = (B.Spec.bFromSelectedContainerItem ? 2 : 0) + (B.Spec.bIsPrimary ? 1 : 0);
		return PriorityA > PriorityB;
	});
}

void FFancyPropertyAnalyzer::ResolvePreview3DItems(
	const UObject* TargetObject,
	const FFancyLayoutModel& LayoutModel,
	FName SelectedContainerPath,
	int32 SelectedElementIndex,
	TArray<FFancyResolvedPreview3DItem>& OutItems)
{
	OutItems.Reset();
	if (IsValid(TargetObject) == false)
	{
		return;
	}

	// 1) 현재 선택된 Master-Detail 항목 내부의 3D/Anim/VFX 리소스를 먼저 동적 추출한다.
	if (SelectedContainerPath.IsNone() == false && SelectedElementIndex != INDEX_NONE)
	{
		const UStruct* ElementStruct = nullptr;
		const void* ElementPtr = nullptr;
		if (ResolveSelectedContainerElement(TargetObject, SelectedContainerPath, SelectedElementIndex, ElementStruct, ElementPtr)
			&& ElementStruct != nullptr
			&& ElementPtr != nullptr)
		{
			TArray<FName> SubChain;
			TSet<const UStruct*> VisitedStructs;
			VisitedStructs.Add(ElementStruct);
			TArray<FFancyPreviewFieldSpec> SelectedSpecs;
			CollectNestedPreview3DFields(ElementStruct, SubChain, VisitedStructs, /*bFromSelectedItem*/ true, SelectedSpecs);

			for (const FFancyPreviewFieldSpec& Spec : SelectedSpecs)
			{
				const FString SubPath = Spec.PropertyChain.ToPathString();
				const FString QualifiedPath = SelectedContainerPath.ToString() + TEXT(".") + SubPath;
				if (FancyPropertyAnalyzerPrivate::IsPathHidden(SubPath, LayoutModel.HiddenPropertyPaths)
					|| FancyPropertyAnalyzerPrivate::IsPathHidden(QualifiedPath, LayoutModel.HiddenPropertyPaths))
				{
					continue;
				}

				FFancyResolvedPreview3DItem ResolvedItem;
				if (BuildResolvedPreview3DItem(ElementStruct, ElementPtr, Spec, ResolvedItem))
				{
					OutItems.Add(MoveTemp(ResolvedItem));
				}
			}
		}
	}

	// 2) 루트 객체에 선언된 3D/Anim/VFX 리소스 필드를 읽는다 (Soft 참조는 강제 로드하지 않음).
	const UClass* TargetClass = TargetObject->GetClass();
	for (const FFancyPreviewFieldSpec& Spec : LayoutModel.Preview3DFields)
	{
		if (FancyPropertyAnalyzerPrivate::IsPathHidden(Spec.PropertyChain.ToPathString(), LayoutModel.HiddenPropertyPaths))
		{
			continue;
		}

		FFancyResolvedPreview3DItem ResolvedItem;
		if (BuildResolvedPreview3DItem(TargetClass, TargetObject, Spec, ResolvedItem))
		{
			OutItems.Add(MoveTemp(ResolvedItem));
		}
	}

	// 우선순위: 선택 항목의 FancyPreview > 선택 항목 일반 > 루트 FancyPreview > 루트 일반
	OutItems.StableSort([](const FFancyResolvedPreview3DItem& A, const FFancyResolvedPreview3DItem& B)
	{
		const int32 PriorityA = (A.Spec.bFromSelectedContainerItem ? 2 : 0) + (A.Spec.bIsPrimary ? 1 : 0);
		const int32 PriorityB = (B.Spec.bFromSelectedContainerItem ? 2 : 0) + (B.Spec.bIsPrimary ? 1 : 0);
		return PriorityA > PriorityB;
	});
}

void FFancyPropertyAnalyzer::AnalyzeStructRecursive(
	const UStruct* CurrentStruct,
	const void* CurrentContainerPtr,
	bool bContainersOnly,
	TArray<FName>& InOutChain,
	TSet<const UStruct*>& InOutVisitedStructs,
	TMap<FName, TArray<FString>>& InOutCustomTabPaths,
	TArray<FString>& InOutRawCategoryPaths,
	FFancyLayoutModel& OutModel)
{
	for (TFieldIterator<FProperty> It(CurrentStruct); It; ++It)
	{
		const FProperty* Property = *It;
		if (FancyPropertyAnalyzerPrivate::IsEditableProperty(Property) == false)
		{
			continue;
		}

		FFancyPropertyChain PropChain;
		PropChain.SegmentNames = InOutChain;
		PropChain.SegmentNames.Add(Property->GetFName());

		if (FancyPropertyAnalyzerPrivate::HasMetaOrAlias(
			Property,
			FancyPropertyAnalyzerPrivate::MetaFancyHide,
			FancyPropertyAnalyzerPrivate::MetaAliasHide))
		{
			OutModel.HiddenPropertyPaths.AddUnique(PropChain.ToPathString());
			continue;
		}

		// Case 1: ShowOnlyInnerProperties Struct 재귀 언랩
		if (ShouldUnwrapStructProperty(Property))
		{
			const FStructProperty* StructProp = CastField<FStructProperty>(Property);
			if (StructProp != nullptr && StructProp->Struct != nullptr && InOutVisitedStructs.Contains(StructProp->Struct) == false)
			{
				const void* SubStructPtr = (CurrentContainerPtr != nullptr)
					? StructProp->ContainerPtrToValuePtr<void>(CurrentContainerPtr)
					: nullptr;

				InOutVisitedStructs.Add(StructProp->Struct);
				InOutChain.Add(Property->GetFName());

				AnalyzeStructRecursive(
					StructProp->Struct,
					SubStructPtr,
					bContainersOnly,
					InOutChain,
					InOutVisitedStructs,
					InOutCustomTabPaths,
					InOutRawCategoryPaths,
					OutModel);

				InOutChain.Pop();
				InOutVisitedStructs.Remove(StructProp->Struct);
				continue;
			}
		}

		// Master-Detail 컨테이너 승격 (Struct 배열/맵 + Instanced UObject* 배열/맵)
		EFancyContainerKind ContainerKind = EFancyContainerKind::Array;
		bool bValueIsStruct = false;
		bool bValueIsInstancedObj = false;
		if (ShouldPromoteToMasterDetail(Property, ContainerKind, bValueIsStruct, bValueIsInstancedObj))
		{
			FFancyContainerSpec Spec;
			Spec.PropertyChain = MoveTemp(PropChain);
			Spec.Kind = ContainerKind;
			Spec.DisplayName = Property->GetDisplayNameText();
			Spec.CategoryName = FancyPropertyAnalyzerPrivate::GetTopCategoryName(FancyPropertyAnalyzerPrivate::GetRawCategoryPath(Property));
			Spec.bValueIsStruct = bValueIsStruct;
			Spec.bValueIsInstancedObject = bValueIsInstancedObj;

			const FProperty* ValueProp = nullptr;
			if (const FArrayProperty* ArrayProp = CastField<FArrayProperty>(Property))
			{
				ValueProp = ArrayProp->Inner;
			}
			else if (const FMapProperty* MapProp = CastField<FMapProperty>(Property))
			{
				ValueProp = MapProp->ValueProp;
			}
			Spec.TitlePropertyName = ResolveTitlePropertyName(Property, ValueProp);

			OutModel.Containers.Add(MoveTemp(Spec));
			continue;
		}

		// Case 4 / Case 5: 2D 및 3D/Anim/VFX 프리뷰 리소스 자동 수집.
		// 일반 편집 영역에서도 계속 노출돼야 하므로 continue하지 않는다.
		EFancyPreviewResourceKind PreviewKind = EFancyPreviewResourceKind::Texture2D;
		bool bIsSoftPreview = false;
		if (TryClassifyPreview2DProperty(Property, PreviewKind, bIsSoftPreview))
		{
			const FString PreviewPathStr = PropChain.ToPathString();
			const bool bAlreadyAdded = OutModel.Preview2DFields.ContainsByPredicate(
				[&PreviewPathStr](const FFancyPreviewFieldSpec& Existing)
				{
					return Existing.PropertyChain.ToPathString().Equals(PreviewPathStr, ESearchCase::IgnoreCase);
				});
			if (bAlreadyAdded == false)
			{
				FFancyPreviewFieldSpec PreviewSpec;
				PreviewSpec.PropertyChain = PropChain;
				PreviewSpec.ResourceKind = PreviewKind;
				PreviewSpec.DisplayName = Property->GetDisplayNameText();
				PreviewSpec.bIsSoftReference = bIsSoftPreview;
				PreviewSpec.bIsPrimary = FancyPropertyAnalyzerPrivate::HasMetaOrAlias(
					Property,
					FancyPropertyAnalyzerPrivate::MetaFancyPreview,
					FancyPropertyAnalyzerPrivate::MetaAliasPreview);
				PreviewSpec.bFromSelectedContainerItem = false;
				OutModel.Preview2DFields.Add(MoveTemp(PreviewSpec));
			}
		}
		else if (TryClassifyPreview3DProperty(Property, PreviewKind, bIsSoftPreview))
		{
			const FString PreviewPathStr = PropChain.ToPathString();
			const bool bAlreadyAdded = OutModel.Preview3DFields.ContainsByPredicate(
				[&PreviewPathStr](const FFancyPreviewFieldSpec& Existing)
				{
					return Existing.PropertyChain.ToPathString().Equals(PreviewPathStr, ESearchCase::IgnoreCase);
				});
			if (bAlreadyAdded == false)
			{
				FFancyPreviewFieldSpec PreviewSpec;
				PreviewSpec.PropertyChain = PropChain;
				PreviewSpec.ResourceKind = PreviewKind;
				PreviewSpec.DisplayName = Property->GetDisplayNameText();
				PreviewSpec.bIsSoftReference = bIsSoftPreview;
				PreviewSpec.bIsPrimary = FancyPropertyAnalyzerPrivate::HasMetaOrAlias(
					Property,
					FancyPropertyAnalyzerPrivate::MetaFancyPreview,
					FancyPropertyAnalyzerPrivate::MetaAliasPreview);
				PreviewSpec.bFromSelectedContainerItem = false;
				OutModel.Preview3DFields.Add(MoveTemp(PreviewSpec));
			}
		}
		else if (const FStructProperty* NestedStructProp = CastField<FStructProperty>(Property))
		{
			// ShowOnlyInnerProperties가 아닌 일반 중첩 Struct 내부의 2D/3D 리소스도 자동 수집한다.
			if (NestedStructProp->ArrayDim == 1
				&& NestedStructProp->Struct != nullptr
				&& FancyPropertyAnalyzerPrivate::IsSmallBuiltinStruct(NestedStructProp->Struct) == false
				&& InOutVisitedStructs.Contains(NestedStructProp->Struct) == false)
			{
				InOutVisitedStructs.Add(NestedStructProp->Struct);
				InOutChain.Add(Property->GetFName());

				TArray<FFancyPreviewFieldSpec> NestedSpecs2D;
				CollectNestedPreview2DFields(
					NestedStructProp->Struct,
					InOutChain,
					InOutVisitedStructs,
					/*bFromSelectedItem*/ false,
					NestedSpecs2D);

				for (FFancyPreviewFieldSpec& NestedSpec : NestedSpecs2D)
				{
					const FString NestedPath = NestedSpec.PropertyChain.ToPathString();
					const bool bAlreadyAdded = OutModel.Preview2DFields.ContainsByPredicate(
						[&NestedPath](const FFancyPreviewFieldSpec& Existing)
						{
							return Existing.PropertyChain.ToPathString().Equals(NestedPath, ESearchCase::IgnoreCase);
						});
					if (bAlreadyAdded == false)
					{
						OutModel.Preview2DFields.Add(MoveTemp(NestedSpec));
					}
				}

				TArray<FFancyPreviewFieldSpec> NestedSpecs3D;
				CollectNestedPreview3DFields(
					NestedStructProp->Struct,
					InOutChain,
					InOutVisitedStructs,
					/*bFromSelectedItem*/ false,
					NestedSpecs3D);

				for (FFancyPreviewFieldSpec& NestedSpec : NestedSpecs3D)
				{
					const FString NestedPath = NestedSpec.PropertyChain.ToPathString();
					const bool bAlreadyAdded = OutModel.Preview3DFields.ContainsByPredicate(
						[&NestedPath](const FFancyPreviewFieldSpec& Existing)
						{
							return Existing.PropertyChain.ToPathString().Equals(NestedPath, ESearchCase::IgnoreCase);
						});
					if (bAlreadyAdded == false)
					{
						OutModel.Preview3DFields.Add(MoveTemp(NestedSpec));
					}
				}

				InOutChain.Pop();
				InOutVisitedStructs.Remove(NestedStructProp->Struct);
			}
		}

		// 단일 Instanced UObject* 필드(예: USkillDataAsset::Presentation) 내부의 컨테이너(예: Steps)를 재귀 탐색해 승격한다.
		if (IsSingleInstancedObjectProperty(Property))
		{
			const FObjectPropertyBase* ObjProp = CastField<FObjectPropertyBase>(Property);
			const UObject* SubObjInstance = nullptr;
			const UClass* SubObjClass = (ObjProp != nullptr) ? ObjProp->PropertyClass : nullptr;
			if (ObjProp != nullptr && CurrentContainerPtr != nullptr)
			{
				SubObjInstance = ObjProp->GetObjectPropertyValue_InContainer(CurrentContainerPtr);
				if (IsValid(SubObjInstance))
				{
					SubObjClass = SubObjInstance->GetClass();
				}
			}

			if (SubObjClass != nullptr && InOutVisitedStructs.Contains(SubObjClass) == false)
			{
				InOutVisitedStructs.Add(SubObjClass);
				InOutChain.Add(Property->GetFName());

				AnalyzeStructRecursive(
					SubObjClass,
					SubObjInstance,
					/*bContainersOnly*/ true,
					InOutChain,
					InOutVisitedStructs,
					InOutCustomTabPaths,
					InOutRawCategoryPaths,
					OutModel);

				InOutChain.Pop();
				InOutVisitedStructs.Remove(SubObjClass);
			}
		}

		if (bContainersOnly)
		{
			continue;
		}

		const FString CustomTabStr = FancyPropertyAnalyzerPrivate::GetMetaOrAlias(
			Property,
			FancyPropertyAnalyzerPrivate::MetaFancyTab,
			FancyPropertyAnalyzerPrivate::MetaAliasTab).TrimStartAndEnd();
		if (CustomTabStr.IsEmpty() == false)
		{
			InOutCustomTabPaths.FindOrAdd(FName(*CustomTabStr)).AddUnique(PropChain.ToPathString());
			continue;
		}

		const FString RawCategoryPath = FancyPropertyAnalyzerPrivate::GetRawCategoryPath(Property);
		InOutRawCategoryPaths.AddUnique(RawCategoryPath);
		OutModel.GeneralCategories.AddUnique(FancyPropertyAnalyzerPrivate::GetTopCategoryName(RawCategoryPath));
	}
}

void FFancyPropertyAnalyzer::CollectCallInEditorFunctions(const UClass* TargetClass, FFancyLayoutModel& OutModel)
{
	if (TargetClass == nullptr)
	{
		return;
	}

	for (TFieldIterator<UFunction> FuncIt(TargetClass); FuncIt; ++FuncIt)
	{
		const UFunction* Func = *FuncIt;
		if (Func == nullptr || Func->HasMetaData(FancyPropertyAnalyzerPrivate::MetaCallInEditor) == false)
		{
			continue;
		}

		if (Func->NumParms > 0)
		{
			continue;
		}

		FFancyActionFunctionSpec ActionSpec;
		ActionSpec.FunctionName = Func->GetFName();
		ActionSpec.DisplayName = Func->GetDisplayNameText();
		ActionSpec.ToolTip = Func->GetToolTipText();
		OutModel.ActionFunctions.Add(MoveTemp(ActionSpec));
	}
}

void FFancyPropertyAnalyzer::BuildCategoryTabs(
	const TMap<FName, TArray<FString>>& CustomTabPaths,
	const TArray<FString>& RawCategoryPaths,
	FFancyLayoutModel& InOutModel)
{
	InOutModel.CategoryTabs.Reset();

	for (const TPair<FName, TArray<FString>>& Pair : CustomTabPaths)
	{
		FFancyCategoryTabSpec TabSpec;
		TabSpec.TabName = Pair.Key;
		TabSpec.DisplayName = FText::FromName(Pair.Key);
		TabSpec.ExplicitPropertyPaths = Pair.Value;
		InOutModel.CategoryTabs.Add(MoveTemp(TabSpec));
	}

	// 1) 최상위 일반 카테고리가 3개 이상이면 최상위 기준으로 분할한다.
	if (InOutModel.GeneralCategories.Num() >= FancyPropertyAnalyzerPrivate::AutoSplitCategoryThreshold)
	{
		for (const FName CategoryName : InOutModel.GeneralCategories)
		{
			FFancyCategoryTabSpec TabSpec;
			TabSpec.TabName = CategoryName;
			TabSpec.DisplayName = FText::FromName(CategoryName);
			TabSpec.IncludedCategories.Add(CategoryName);
			InOutModel.CategoryTabs.Add(MoveTemp(TabSpec));
		}
		return;
	}

	// 2) 최상위 카테고리가 1개(예: "Skill")로 묶여 있고 하위에 "|" 서브카테고리가 2개 이상(예: "Skill|Data", "Skill|Presentation")이면
	//    한 단계 내려가 서브카테고리 탭을 자동 생성한다.
	if (InOutModel.GeneralCategories.Num() == 1)
	{
		TArray<TPair<FName, FText>> SubCategories;
		TSet<FName> SeenSubCats;

		for (const FString& RawPath : RawCategoryPaths)
		{
			FName FullSubCat;
			FText DisplayName;
			if (FancyPropertyAnalyzerPrivate::ExtractSecondLevelCategory(RawPath, FullSubCat, DisplayName))
			{
				if (SeenSubCats.Contains(FullSubCat) == false)
				{
					SeenSubCats.Add(FullSubCat);
					SubCategories.Emplace(FullSubCat, DisplayName);
				}
			}
		}

		if (SubCategories.Num() >= FancyPropertyAnalyzerPrivate::AutoSplitSubCategoryThreshold)
		{
			for (const TPair<FName, FText>& Pair : SubCategories)
			{
				FFancyCategoryTabSpec TabSpec;
				TabSpec.TabName = Pair.Key;
				TabSpec.DisplayName = Pair.Value;
				TabSpec.IncludedCategories.Add(Pair.Key);
				InOutModel.CategoryTabs.Add(MoveTemp(TabSpec));
			}
		}
	}
}

bool FFancyPropertyAnalyzer::ShouldUnwrapStructProperty(const FProperty* Property)
{
	const FStructProperty* StructProp = CastField<FStructProperty>(Property);
	if (StructProp == nullptr || StructProp->Struct == nullptr)
	{
		return false;
	}

	if (StructProp->ArrayDim > 1)
	{
		return false;
	}

	return Property->HasMetaData(FancyPropertyAnalyzerPrivate::MetaShowOnlyInnerProperties);
}

bool FFancyPropertyAnalyzer::IsSingleInstancedObjectProperty(const FProperty* Property)
{
	if (Property == nullptr || Property->ArrayDim > 1)
	{
		return false;
	}
	return FancyPropertyAnalyzerPrivate::IsInstancedObjectProperty(Property);
}

bool FFancyPropertyAnalyzer::ShouldPromoteToMasterDetail(
	const FProperty* Property,
	EFancyContainerKind& OutKind,
	bool& bOutValueIsStruct,
	bool& bOutValueIsInstancedObject)
{
	bOutValueIsStruct = false;
	bOutValueIsInstancedObject = false;
	if (Property == nullptr)
	{
		return false;
	}

	if (FancyPropertyAnalyzerPrivate::HasMetaOrAlias(
		Property,
		FancyPropertyAnalyzerPrivate::MetaFancyInline,
		FancyPropertyAnalyzerPrivate::MetaAliasInline))
	{
		return false;
	}

	const FProperty* ValueProperty = nullptr;
	if (const FArrayProperty* ArrayProp = CastField<FArrayProperty>(Property))
	{
		OutKind = EFancyContainerKind::Array;
		ValueProperty = ArrayProp->Inner;
	}
	else if (const FMapProperty* MapProp = CastField<FMapProperty>(Property))
	{
		OutKind = EFancyContainerKind::Map;
		ValueProperty = MapProp->ValueProp;
	}
	else
	{
		return false;
	}

	const FStructProperty* ValueStructProp = CastField<FStructProperty>(ValueProperty);
	bOutValueIsStruct = (ValueStructProp != nullptr && ValueStructProp->Struct != nullptr);
	bOutValueIsInstancedObject = FancyPropertyAnalyzerPrivate::IsInstancedObjectProperty(ValueProperty);

	if (FancyPropertyAnalyzerPrivate::HasMetaOrAlias(
		Property,
		FancyPropertyAnalyzerPrivate::MetaFancyMasterDetail,
		FancyPropertyAnalyzerPrivate::MetaAliasMasterDetail))
	{
		return true;
	}

	if (bOutValueIsInstancedObject)
	{
		return true;
	}

	if (bOutValueIsStruct == false)
	{
		return false;
	}

	if (FancyPropertyAnalyzerPrivate::IsSmallBuiltinStruct(ValueStructProp->Struct))
	{
		return false;
	}

	return FancyPropertyAnalyzerPrivate::CountEditableFields(ValueStructProp->Struct) >= 2;
}

FName FFancyPropertyAnalyzer::ResolveTitlePropertyName(const FProperty* ContainerProperty, const FProperty* ValueProperty)
{
	if (ContainerProperty != nullptr)
	{
		const FString MasterTitleRaw = FancyPropertyAnalyzerPrivate::GetMetaOrAlias(
			ContainerProperty,
			FancyPropertyAnalyzerPrivate::MetaFancyMasterTitle,
			FancyPropertyAnalyzerPrivate::MetaAliasMasterTitle);
		if (MasterTitleRaw.IsEmpty() == false)
		{
			const FName ExplicitName = FancyPropertyAnalyzerPrivate::ExtractFieldNameFromTitleMeta(MasterTitleRaw);
			if (ExplicitName.IsNone() == false)
			{
				return ExplicitName;
			}
		}

		if (ContainerProperty->HasMetaData(FancyPropertyAnalyzerPrivate::MetaTitleProperty))
		{
			const FName TitleName = FancyPropertyAnalyzerPrivate::ExtractFieldNameFromTitleMeta(
				ContainerProperty->GetMetaData(FancyPropertyAnalyzerPrivate::MetaTitleProperty));
			if (TitleName.IsNone() == false)
			{
				return TitleName;
			}
		}
	}

	const FStructProperty* ValueStructProp = CastField<FStructProperty>(ValueProperty);
	if (ValueStructProp == nullptr || ValueStructProp->Struct == nullptr)
	{
		return NAME_None;
	}

	static const TArray<FName> FallbackCandidateNames = {
		FName(TEXT("DisplayName")),
		FName(TEXT("Name")),
		FName(TEXT("Id")),
		FName(TEXT("ID")),
		FName(TEXT("Tag")),
		FName(TEXT("Title")),
	};

	for (const FName Candidate : FallbackCandidateNames)
	{
		if (ValueStructProp->Struct->FindPropertyByName(Candidate) != nullptr)
		{
			return Candidate;
		}
	}

	return NAME_None;
}

void FFancyPropertyAnalyzer::CollectNestedPreview2DFields(
	const UStruct* CurrentStruct,
	TArray<FName>& InOutChain,
	TSet<const UStruct*>& InOutVisitedStructs,
	bool bFromSelectedItem,
	TArray<FFancyPreviewFieldSpec>& OutSpecs)
{
	if (CurrentStruct == nullptr)
	{
		return;
	}

	for (TFieldIterator<FProperty> It(CurrentStruct); It; ++It)
	{
		const FProperty* Property = *It;
		if (FancyPropertyAnalyzerPrivate::IsEditableProperty(Property) == false)
		{
			continue;
		}

		if (FancyPropertyAnalyzerPrivate::HasMetaOrAlias(
			Property,
			FancyPropertyAnalyzerPrivate::MetaFancyHide,
			FancyPropertyAnalyzerPrivate::MetaAliasHide))
		{
			continue;
		}

		FFancyPropertyChain PropChain;
		PropChain.SegmentNames = InOutChain;
		PropChain.SegmentNames.Add(Property->GetFName());

		EFancyPreviewResourceKind PreviewKind = EFancyPreviewResourceKind::Texture2D;
		bool bIsSoftPreview = false;
		if (TryClassifyPreview2DProperty(Property, PreviewKind, bIsSoftPreview))
		{
			FFancyPreviewFieldSpec Spec;
			Spec.PropertyChain = MoveTemp(PropChain);
			Spec.ResourceKind = PreviewKind;
			Spec.DisplayName = Property->GetDisplayNameText();
			Spec.bIsSoftReference = bIsSoftPreview;
			Spec.bIsPrimary = FancyPropertyAnalyzerPrivate::HasMetaOrAlias(
				Property,
				FancyPropertyAnalyzerPrivate::MetaFancyPreview,
				FancyPropertyAnalyzerPrivate::MetaAliasPreview);
			Spec.bFromSelectedContainerItem = bFromSelectedItem;
			OutSpecs.Add(MoveTemp(Spec));
			continue;
		}

		if (const FStructProperty* StructProp = CastField<FStructProperty>(Property))
		{
			if (StructProp->ArrayDim == 1
				&& StructProp->Struct != nullptr
				&& FancyPropertyAnalyzerPrivate::IsSmallBuiltinStruct(StructProp->Struct) == false
				&& InOutVisitedStructs.Contains(StructProp->Struct) == false)
			{
				InOutVisitedStructs.Add(StructProp->Struct);
				InOutChain.Add(Property->GetFName());
				CollectNestedPreview2DFields(StructProp->Struct, InOutChain, InOutVisitedStructs, bFromSelectedItem, OutSpecs);
				InOutChain.Pop();
				InOutVisitedStructs.Remove(StructProp->Struct);
			}
		}
	}
}

void FFancyPropertyAnalyzer::CollectNestedPreview3DFields(
	const UStruct* CurrentStruct,
	TArray<FName>& InOutChain,
	TSet<const UStruct*>& InOutVisitedStructs,
	bool bFromSelectedItem,
	TArray<FFancyPreviewFieldSpec>& OutSpecs)
{
	if (CurrentStruct == nullptr)
	{
		return;
	}

	for (TFieldIterator<FProperty> It(CurrentStruct); It; ++It)
	{
		const FProperty* Property = *It;
		if (FancyPropertyAnalyzerPrivate::IsEditableProperty(Property) == false)
		{
			continue;
		}

		if (FancyPropertyAnalyzerPrivate::HasMetaOrAlias(
			Property,
			FancyPropertyAnalyzerPrivate::MetaFancyHide,
			FancyPropertyAnalyzerPrivate::MetaAliasHide))
		{
			continue;
		}

		FFancyPropertyChain PropChain;
		PropChain.SegmentNames = InOutChain;
		PropChain.SegmentNames.Add(Property->GetFName());

		EFancyPreviewResourceKind PreviewKind = EFancyPreviewResourceKind::StaticMesh;
		bool bIsSoftPreview = false;
		if (TryClassifyPreview3DProperty(Property, PreviewKind, bIsSoftPreview))
		{
			FFancyPreviewFieldSpec Spec;
			Spec.PropertyChain = MoveTemp(PropChain);
			Spec.ResourceKind = PreviewKind;
			Spec.DisplayName = Property->GetDisplayNameText();
			Spec.bIsSoftReference = bIsSoftPreview;
			Spec.bIsPrimary = FancyPropertyAnalyzerPrivate::HasMetaOrAlias(
				Property,
				FancyPropertyAnalyzerPrivate::MetaFancyPreview,
				FancyPropertyAnalyzerPrivate::MetaAliasPreview);
			Spec.bFromSelectedContainerItem = bFromSelectedItem;
			OutSpecs.Add(MoveTemp(Spec));
			continue;
		}

		if (const FStructProperty* StructProp = CastField<FStructProperty>(Property))
		{
			if (StructProp->ArrayDim == 1
				&& StructProp->Struct != nullptr
				&& FancyPropertyAnalyzerPrivate::IsSmallBuiltinStruct(StructProp->Struct) == false
				&& InOutVisitedStructs.Contains(StructProp->Struct) == false)
			{
				InOutVisitedStructs.Add(StructProp->Struct);
				InOutChain.Add(Property->GetFName());
				CollectNestedPreview3DFields(StructProp->Struct, InOutChain, InOutVisitedStructs, bFromSelectedItem, OutSpecs);
				InOutChain.Pop();
				InOutVisitedStructs.Remove(StructProp->Struct);
			}
		}
	}
}

bool FFancyPropertyAnalyzer::TryClassifyPreview2DProperty(
	const FProperty* Property,
	EFancyPreviewResourceKind& OutKind,
	bool& bOutIsSoftReference)
{
	bOutIsSoftReference = false;
	if (Property == nullptr || Property->ArrayDim > 1)
	{
		return false;
	}

	if (const FStructProperty* StructProp = CastField<FStructProperty>(Property))
	{
		if (StructProp->Struct == FSlateBrush::StaticStruct())
		{
			OutKind = EFancyPreviewResourceKind::SlateBrush;
			return true;
		}
		return false;
	}

	if (Property->IsA<FClassProperty>() || Property->IsA<FSoftClassProperty>())
	{
		return false;
	}

	if (const FObjectPropertyBase* ObjProp = CastField<FObjectPropertyBase>(Property))
	{
		if (ObjProp->PropertyClass == nullptr)
		{
			return false;
		}

		bOutIsSoftReference = Property->IsA<FSoftObjectProperty>();
		if (ObjProp->PropertyClass->IsChildOf(UTexture2D::StaticClass()))
		{
			OutKind = EFancyPreviewResourceKind::Texture2D;
			return true;
		}
		if (ObjProp->PropertyClass->IsChildOf(UMaterialInterface::StaticClass()))
		{
			OutKind = EFancyPreviewResourceKind::Material;
			return true;
		}
	}

	return false;
}

bool FFancyPropertyAnalyzer::TryClassifyPreview3DProperty(
	const FProperty* Property,
	EFancyPreviewResourceKind& OutKind,
	bool& bOutIsSoftReference)
{
	bOutIsSoftReference = false;
	if (Property == nullptr || Property->ArrayDim > 1)
	{
		return false;
	}

	if (const FClassProperty* ClassProp = CastField<FClassProperty>(Property))
	{
		if (ClassProp->MetaClass != nullptr && ClassProp->MetaClass->IsChildOf(AActor::StaticClass()))
		{
			OutKind = EFancyPreviewResourceKind::ActorClass;
			bOutIsSoftReference = false;
			return true;
		}
		return false;
	}

	if (const FSoftClassProperty* SoftClassProp = CastField<FSoftClassProperty>(Property))
	{
		if (SoftClassProp->MetaClass != nullptr && SoftClassProp->MetaClass->IsChildOf(AActor::StaticClass()))
		{
			OutKind = EFancyPreviewResourceKind::ActorClass;
			bOutIsSoftReference = true;
			return true;
		}
		return false;
	}

	if (const FObjectPropertyBase* ObjProp = CastField<FObjectPropertyBase>(Property))
	{
		if (ObjProp->PropertyClass == nullptr)
		{
			return false;
		}

		bOutIsSoftReference = Property->IsA<FSoftObjectProperty>();
		if (ObjProp->PropertyClass->IsChildOf(UStaticMesh::StaticClass()))
		{
			OutKind = EFancyPreviewResourceKind::StaticMesh;
			return true;
		}
		if (ObjProp->PropertyClass->IsChildOf(USkeletalMesh::StaticClass()))
		{
			OutKind = EFancyPreviewResourceKind::SkeletalMesh;
			return true;
		}
		if (ObjProp->PropertyClass->IsChildOf(UAnimationAsset::StaticClass()))
		{
			OutKind = EFancyPreviewResourceKind::AnimationAsset;
			return true;
		}
		if (FancyPropertyAnalyzerPrivate::IsNiagaraSystemClass(ObjProp->PropertyClass))
		{
			OutKind = EFancyPreviewResourceKind::NiagaraSystem;
			return true;
		}
	}

	return false;
}

bool FFancyPropertyAnalyzer::ResolveValuePtrByChain(
	const UStruct* RootStruct,
	const void* RootPtr,
	const FFancyPropertyChain& Chain,
	const FProperty*& OutProperty,
	const void*& OutContainerPtr)
{
	OutProperty = nullptr;
	OutContainerPtr = nullptr;

	if (RootStruct == nullptr || RootPtr == nullptr || Chain.IsValid() == false)
	{
		return false;
	}

	const UStruct* CurrentStruct = RootStruct;
	const void* CurrentPtr = RootPtr;

	for (int32 Index = 0; Index < Chain.SegmentNames.Num(); ++Index)
	{
		if (CurrentStruct == nullptr || CurrentPtr == nullptr)
		{
			return false;
		}

		const FProperty* FoundProp = CurrentStruct->FindPropertyByName(Chain.SegmentNames[Index]);
		if (FoundProp == nullptr)
		{
			return false;
		}

		if (Index + 1 == Chain.SegmentNames.Num())
		{
			OutProperty = FoundProp;
			OutContainerPtr = CurrentPtr;
			return true;
		}

		if (const FStructProperty* StructProp = CastField<FStructProperty>(FoundProp))
		{
			CurrentStruct = StructProp->Struct;
			CurrentPtr = StructProp->ContainerPtrToValuePtr<void>(CurrentPtr);
		}
		else if (const FObjectPropertyBase* ObjProp = CastField<FObjectPropertyBase>(FoundProp))
		{
			if (FoundProp->IsA<FSoftObjectProperty>())
			{
				// 체인 중간의 SoftObject는 강제 로드하지 않고 이미 로드된 경우에만 따라간다.
				const FSoftObjectPtr& SoftPtr = CastField<FSoftObjectProperty>(FoundProp)->GetPropertyValue_InContainer(CurrentPtr);
				UObject* LoadedObj = SoftPtr.Get();
				if (IsValid(LoadedObj) == false)
				{
					return false;
				}
				CurrentStruct = LoadedObj->GetClass();
				CurrentPtr = LoadedObj;
			}
			else
			{
				UObject* SubObj = ObjProp->GetObjectPropertyValue_InContainer(CurrentPtr);
				if (IsValid(SubObj) == false)
				{
					return false;
				}
				CurrentStruct = SubObj->GetClass();
				CurrentPtr = SubObj;
			}
		}
		else
		{
			return false;
		}
	}

	return false;
}

bool FFancyPropertyAnalyzer::ResolveSelectedContainerElement(
	const UObject* TargetObject,
	FName ContainerPath,
	int32 ElementIndex,
	const UStruct*& OutElementStruct,
	const void*& OutElementPtr)
{
	OutElementStruct = nullptr;
	OutElementPtr = nullptr;

	if (IsValid(TargetObject) == false || ContainerPath.IsNone() || ElementIndex < 0)
	{
		return false;
	}

	const FFancyPropertyChain Chain = FFancyPropertyChain::FromPathString(ContainerPath.ToString());
	const FProperty* ContainerProp = nullptr;
	const void* ContainerOwnerPtr = nullptr;
	if (ResolveValuePtrByChain(TargetObject->GetClass(), TargetObject, Chain, ContainerProp, ContainerOwnerPtr) == false)
	{
		return false;
	}

	const FProperty* ValueProp = nullptr;
	const void* ValuePtr = nullptr;

	if (const FArrayProperty* ArrayProp = CastField<FArrayProperty>(ContainerProp))
	{
		const void* ArrayAddr = ArrayProp->ContainerPtrToValuePtr<void>(ContainerOwnerPtr);
		FScriptArrayHelper ArrayHelper(ArrayProp, ArrayAddr);
		if (ArrayHelper.IsValidIndex(ElementIndex) == false)
		{
			return false;
		}
		ValueProp = ArrayProp->Inner;
		ValuePtr = ArrayHelper.GetRawPtr(ElementIndex);
	}
	else if (const FMapProperty* MapProp = CastField<FMapProperty>(ContainerProp))
	{
		const void* MapAddr = MapProp->ContainerPtrToValuePtr<void>(ContainerOwnerPtr);
		FScriptMapHelper MapHelper(MapProp, MapAddr);

		// IPropertyHandleMap::GetElement(Index)는 0..Num-1 논리 순번을 사용한다(PropertyHandleImpl.cpp:6607-6632).
		int32 LogicalIdx = 0;
		const int32 MaxSparseIdx = MapHelper.GetMaxIndex();
		for (int32 SparseIdx = 0; SparseIdx < MaxSparseIdx; ++SparseIdx)
		{
			if (MapHelper.IsValidIndex(SparseIdx) == false)
			{
				continue;
			}
			if (LogicalIdx == ElementIndex)
			{
				ValueProp = MapProp->ValueProp;
				ValuePtr = MapHelper.GetValuePtr(SparseIdx);
				break;
			}
			++LogicalIdx;
		}
	}

	if (ValueProp == nullptr || ValuePtr == nullptr)
	{
		return false;
	}

	if (const FStructProperty* StructProp = CastField<FStructProperty>(ValueProp))
	{
		OutElementStruct = StructProp->Struct;
		OutElementPtr = ValuePtr;
		return OutElementStruct != nullptr;
	}

	if (const FObjectPropertyBase* ObjProp = CastField<FObjectPropertyBase>(ValueProp))
	{
		if (ValueProp->IsA<FSoftObjectProperty>() == false)
		{
			UObject* SubObj = ObjProp->GetObjectPropertyValue(ValuePtr);
			if (IsValid(SubObj))
			{
				OutElementStruct = SubObj->GetClass();
				OutElementPtr = SubObj;
				return true;
			}
		}
	}

	return false;
}

bool FFancyPropertyAnalyzer::BuildResolvedPreview2DItem(
	const UStruct* RootStruct,
	const void* RootPtr,
	const FFancyPreviewFieldSpec& Spec,
	FFancyResolvedPreview2DItem& OutItem)
{
	const FProperty* Prop = nullptr;
	const void* ContainerPtr = nullptr;
	if (ResolveValuePtrByChain(RootStruct, RootPtr, Spec.PropertyChain, Prop, ContainerPtr) == false
		|| Prop == nullptr
		|| ContainerPtr == nullptr)
	{
		return false;
	}

	OutItem = FFancyResolvedPreview2DItem();
	OutItem.Spec = Spec;

	if (Spec.ResourceKind == EFancyPreviewResourceKind::SlateBrush)
	{
		if (const FStructProperty* StructProp = CastField<FStructProperty>(Prop))
		{
			if (StructProp->Struct == FSlateBrush::StaticStruct())
			{
				const FSlateBrush* BrushPtr = StructProp->ContainerPtrToValuePtr<FSlateBrush>(ContainerPtr);
				if (BrushPtr != nullptr)
				{
					OutItem.InlineBrush = *BrushPtr;
					UObject* BrushRes = OutItem.InlineBrush.GetResourceObject();
					OutItem.LoadedAsset = BrushRes;
					// FSlateBrush 기본 생성자는 DrawAs=Image이므로(SlateBrush.cpp:13) 실제 리소스(Object/Name)가 있을 때만 참조 존재로 본다.
					OutItem.bHasReference = (BrushRes != nullptr) || (OutItem.InlineBrush.GetResourceName() != NAME_None);
					return true;
				}
			}
		}
		return false;
	}

	if (const FSoftObjectProperty* SoftProp = CastField<FSoftObjectProperty>(Prop))
	{
		// 핵심: TSoftObjectPtr는 여기서 절대 LoadSynchronous()를 호출하지 않는다.
		const FSoftObjectPtr& SoftPtr = SoftProp->GetPropertyValue_InContainer(ContainerPtr);
		OutItem.SoftAssetPath = SoftPtr.ToSoftObjectPath();
		OutItem.LoadedAsset = SoftPtr.Get();
		OutItem.bHasReference = OutItem.SoftAssetPath.IsNull() == false || OutItem.LoadedAsset.IsValid();
		return true;
	}

	if (const FObjectPropertyBase* ObjProp = CastField<FObjectPropertyBase>(Prop))
	{
		UObject* Obj = ObjProp->GetObjectPropertyValue_InContainer(ContainerPtr);
		OutItem.LoadedAsset = Obj;
		OutItem.bHasReference = IsValid(Obj);
		return true;
	}

	return false;
}

bool FFancyPropertyAnalyzer::BuildResolvedPreview3DItem(
	const UStruct* RootStruct,
	const void* RootPtr,
	const FFancyPreviewFieldSpec& Spec,
	FFancyResolvedPreview3DItem& OutItem)
{
	const FProperty* Prop = nullptr;
	const void* ContainerPtr = nullptr;
	if (ResolveValuePtrByChain(RootStruct, RootPtr, Spec.PropertyChain, Prop, ContainerPtr) == false
		|| Prop == nullptr
		|| ContainerPtr == nullptr)
	{
		return false;
	}

	OutItem = FFancyResolvedPreview3DItem();
	OutItem.Spec = Spec;

	if (const FSoftClassProperty* SoftClassProp = CastField<FSoftClassProperty>(Prop))
	{
		// TSoftClassPtr도 TSoftObjectPtr와 동일하게 여기서 절대 LoadSynchronous()하지 않는다.
		const FSoftObjectPtr& SoftPtr = SoftClassProp->GetPropertyValue_InContainer(ContainerPtr);
		OutItem.SoftAssetPath = SoftPtr.ToSoftObjectPath();
		OutItem.LoadedActorClass = Cast<UClass>(SoftPtr.Get());
		OutItem.bHasReference = OutItem.SoftAssetPath.IsNull() == false || OutItem.LoadedActorClass.IsValid();
		return true;
	}

	if (const FClassProperty* ClassProp = CastField<FClassProperty>(Prop))
	{
		UClass* Cls = Cast<UClass>(ClassProp->GetObjectPropertyValue_InContainer(ContainerPtr));
		OutItem.LoadedActorClass = Cls;
		OutItem.bHasReference = IsValid(Cls);
		return true;
	}

	if (const FSoftObjectProperty* SoftProp = CastField<FSoftObjectProperty>(Prop))
	{
		// 핵심: TSoftObjectPtr는 여기서 절대 LoadSynchronous()를 호출하지 않는다.
		const FSoftObjectPtr& SoftPtr = SoftProp->GetPropertyValue_InContainer(ContainerPtr);
		OutItem.SoftAssetPath = SoftPtr.ToSoftObjectPath();
		OutItem.LoadedAsset = SoftPtr.Get();
		OutItem.bHasReference = OutItem.SoftAssetPath.IsNull() == false || OutItem.LoadedAsset.IsValid();
		return true;
	}

	if (const FObjectPropertyBase* ObjProp = CastField<FObjectPropertyBase>(Prop))
	{
		UObject* Obj = ObjProp->GetObjectPropertyValue_InContainer(ContainerPtr);
		OutItem.LoadedAsset = Obj;
		OutItem.bHasReference = IsValid(Obj);
		return true;
	}

	return false;
}

#include "Core/FancyPropertyAnalyzer.h"

#include "UObject/UnrealType.h"

namespace FancyPropertyAnalyzerPrivate
{
	const FName MetaShowOnlyInnerProperties(TEXT("ShowOnlyInnerProperties"));
	const FName MetaTitleProperty(TEXT("TitleProperty"));
	const FName MetaCategory(TEXT("Category"));
	const FName MetaCallInEditor(TEXT("CallInEditor"));

	// 정식 Fancy* 메타 태그 + 기존 DAEditor* 별칭 호환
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

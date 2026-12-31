#include "Serialization/FancyStyleSheetSerializer.h"

#include "Core/FancyPropertyAnalyzer.h"
#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "UObject/CoreRedirects.h"
#include "UObject/UnrealType.h"

namespace FancyStyleSheetSerializerPrivate
{
	FString ContainerKindToString(EFancyContainerKind Kind)
	{
		return (Kind == EFancyContainerKind::Map) ? TEXT("Map") : TEXT("Array");
	}

	bool TryResolveViaCoreRedirects(const UClass* TargetClass, const FString& PathStr, FFancyPropertyChain& OutChain, const FProperty*& OutProperty)
	{
		if (TargetClass == nullptr || PathStr.IsEmpty())
		{
			return false;
		}

		const FFancyPropertyChain OriginalChain = FFancyPropertyChain::FromPathString(PathStr);
		if (OriginalChain.IsValid() == false)
		{
			return false;
		}

		const FName LeafName = OriginalChain.GetLeafName();
		const FCoreRedirectObjectName OldRedirectName(LeafName, TargetClass->GetFName(), TargetClass->GetOutermost()->GetFName());
		const FCoreRedirectObjectName NewRedirectName = FCoreRedirects::GetRedirectedName(
			ECoreRedirectFlags::Type_Property,
			OldRedirectName);

		if (NewRedirectName.ObjectName.IsNone() || NewRedirectName.ObjectName == LeafName)
		{
			return false;
		}

		FFancyPropertyChain RedirectedChain = OriginalChain;
		RedirectedChain.SegmentNames.Last() = NewRedirectName.ObjectName;
		const FProperty* Found = FFancyPropertyAnalyzer::FindPropertyByChain(TargetClass, RedirectedChain);
		if (Found != nullptr)
		{
			OutChain = MoveTemp(RedirectedChain);
			OutProperty = Found;
			return true;
		}
		return false;
	}
	bool ClassHasCategory(const UClass* TargetClass, const FFancyLayoutModel& FallbackModel, FName CategoryName)
	{
		if (CategoryName.IsNone())
		{
			return false;
		}
		if (FallbackModel.GeneralCategories.Contains(CategoryName))
		{
			return true;
		}
		if (TargetClass == nullptr)
		{
			return false;
		}

		const FString Wanted = CategoryName.ToString();
		const FString WantedPrefix = Wanted + TEXT("|");
		for (TFieldIterator<FProperty> It(TargetClass, EFieldIteratorFlags::IncludeSuper); It; ++It)
		{
			const FProperty* Prop = *It;
			if (Prop == nullptr || Prop->HasAnyPropertyFlags(CPF_Edit) == false)
			{
				continue;
			}
			const FString RawCat = Prop->GetMetaData(TEXT("Category")).TrimStartAndEnd();
			if (RawCat.Equals(Wanted, ESearchCase::IgnoreCase) || RawCat.StartsWith(WantedPrefix, ESearchCase::IgnoreCase))
			{
				return true;
			}
		}
		return false;
	}
}

FString FFancyStyleSheetSerializer::ExportToJsonString(const FFancyLayoutModel& Model)
{
	TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetNumberField(TEXT("schemaVersion"), SupportedSchemaVersion);
	Root->SetStringField(TEXT("targetClass"), Model.TargetClassPath);
	Root->SetBoolField(TEXT("showAssetBrowser"), Model.bShowAssetBrowser);
	Root->SetBoolField(TEXT("validationBanner"), Model.bShowValidationBanner);
	Root->SetBoolField(TEXT("showPreviewPanel"), Model.bShowPreviewPanel);
	Root->SetBoolField(TEXT("useCardStyle"), Model.bUseCardStyle);
	if (FMath::IsNearlyEqual(Model.UIScale, 1.0f, 0.001f) == false)
	{
		Root->SetNumberField(TEXT("uiScale"), Model.UIScale);
	}
	Root->SetStringField(TEXT("theme"), Model.ThemeName.ToString());

	// 자동 분석 결과와 비교해 실제 차이(오버레이)만 직렬화한다.
	// C++에 새 프로퍼티·카테고리가 추가되거나 삭제되어도 저장된 스타일 시트가 이를 덮어쓰거나 되살리지 않게 하기 위함이다.
	const FFancyLayoutModel AutoModel = Model.TargetClass.IsValid()
		? FFancyPropertyAnalyzer::AnalyzeClass(Model.TargetClass.Get())
		: FFancyLayoutModel();

	TArray<TSharedPtr<FJsonValue>> ContainerValues;
	for (const FFancyContainerSpec& Spec : Model.Containers)
	{
		const FString PathStr = Spec.PropertyChain.ToPathString();
		const FFancyContainerSpec* AutoSpec = AutoModel.Containers.FindByPredicate(
			[&PathStr](const FFancyContainerSpec& Candidate)
			{
				return Candidate.PropertyChain.ToPathString().Equals(PathStr, ESearchCase::IgnoreCase);
			});

		const bool bIsNew = (AutoSpec == nullptr);
		const bool bDisplayChanged = (AutoSpec != nullptr && Spec.DisplayName.EqualTo(AutoSpec->DisplayName) == false);
		const bool bTitleChanged = (AutoSpec != nullptr && Spec.TitlePropertyName != AutoSpec->TitlePropertyName);
		const bool bHasAliases = (Spec.Aliases.Num() > 0);

		if (bIsNew == false && bDisplayChanged == false && bTitleChanged == false && bHasAliases == false)
		{
			continue;
		}

		TSharedRef<FJsonObject> Obj = MakeShared<FJsonObject>();
		Obj->SetStringField(TEXT("property"), PathStr);
		Obj->SetStringField(TEXT("kind"), FancyStyleSheetSerializerPrivate::ContainerKindToString(Spec.Kind));
		if (bIsNew || bDisplayChanged)
		{
			Obj->SetStringField(TEXT("displayName"), Spec.DisplayName.ToString());
		}
		if ((bIsNew || bTitleChanged) && Spec.TitlePropertyName.IsNone() == false)
		{
			Obj->SetStringField(TEXT("titleProperty"), Spec.TitlePropertyName.ToString());
		}

		if (bHasAliases)
		{
			TArray<TSharedPtr<FJsonValue>> AliasVals;
			for (const FString& Alias : Spec.Aliases)
			{
				AliasVals.Add(MakeShared<FJsonValueString>(Alias));
			}
			Obj->SetArrayField(TEXT("aliases"), AliasVals);
		}
		ContainerValues.Add(MakeShared<FJsonValueObject>(Obj));
	}
	if (ContainerValues.Num() > 0)
	{
		Root->SetArrayField(TEXT("masterDetailContainers"), ContainerValues);
	}

	TArray<FString> AllDisabledPaths = Model.DisabledContainerPaths;
	for (const FFancyContainerSpec& AutoSpec : AutoModel.Containers)
	{
		const FString AutoPath = AutoSpec.PropertyChain.ToPathString();
		const bool bStillPresent = Model.Containers.ContainsByPredicate(
			[&AutoPath](const FFancyContainerSpec& Candidate)
			{
				return Candidate.PropertyChain.ToPathString().Equals(AutoPath, ESearchCase::IgnoreCase);
			});
		if (bStillPresent == false)
		{
			AllDisabledPaths.AddUnique(AutoPath);
		}
	}
	if (AllDisabledPaths.Num() > 0)
	{
		TArray<TSharedPtr<FJsonValue>> DisabledVals;
		for (const FString& DisabledPath : AllDisabledPaths)
		{
			DisabledVals.Add(MakeShared<FJsonValueString>(DisabledPath));
		}
		Root->SetArrayField(TEXT("disabledContainers"), DisabledVals);
	}

	TArray<TSharedPtr<FJsonValue>> CategoryTabValues;
	for (const FFancyCategoryTabSpec& Tab : Model.CategoryTabs)
	{
		const FFancyCategoryTabSpec* AutoTab = AutoModel.CategoryTabs.FindByPredicate(
			[&Tab](const FFancyCategoryTabSpec& Candidate)
			{
				return Candidate.TabName == Tab.TabName;
			});

		const bool bIsNew = (AutoTab == nullptr);
		const bool bDisplayChanged = (AutoTab != nullptr && Tab.DisplayName.EqualTo(AutoTab->DisplayName) == false);

		TArray<FName> ExtraCategories;
		TArray<FString> ExtraProperties;
		if (bIsNew)
		{
			ExtraCategories = Tab.IncludedCategories;
			ExtraProperties = Tab.ExplicitPropertyPaths;
		}
		else
		{
			for (const FName Cat : Tab.IncludedCategories)
			{
				if (AutoTab->IncludedCategories.Contains(Cat) == false)
				{
					ExtraCategories.Add(Cat);
				}
			}
			for (const FString& Path : Tab.ExplicitPropertyPaths)
			{
				if (AutoTab->ExplicitPropertyPaths.Contains(Path) == false)
				{
					ExtraProperties.Add(Path);
				}
			}
		}

		if (bIsNew == false && bDisplayChanged == false && ExtraCategories.Num() == 0 && ExtraProperties.Num() == 0)
		{
			continue;
		}

		TSharedRef<FJsonObject> Obj = MakeShared<FJsonObject>();
		Obj->SetStringField(TEXT("tabName"), Tab.TabName.ToString());
		if (bIsNew || bDisplayChanged)
		{
			Obj->SetStringField(TEXT("displayName"), Tab.DisplayName.ToString());
		}

		if (ExtraCategories.Num() > 0)
		{
			TArray<TSharedPtr<FJsonValue>> CatVals;
			for (const FName Cat : ExtraCategories)
			{
				CatVals.Add(MakeShared<FJsonValueString>(Cat.ToString()));
			}
			Obj->SetArrayField(TEXT("categories"), CatVals);
		}

		if (ExtraProperties.Num() > 0)
		{
			TArray<TSharedPtr<FJsonValue>> PropVals;
			for (const FString& Path : ExtraProperties)
			{
				PropVals.Add(MakeShared<FJsonValueString>(Path));
			}
			Obj->SetArrayField(TEXT("properties"), PropVals);
		}

		CategoryTabValues.Add(MakeShared<FJsonValueObject>(Obj));
	}
	if (CategoryTabValues.Num() > 0)
	{
		Root->SetArrayField(TEXT("categoryTabs"), CategoryTabValues);
	}

	TArray<TSharedPtr<FJsonValue>> HiddenVals;
	for (const FString& HiddenPath : Model.HiddenPropertyPaths)
	{
		if (AutoModel.HiddenPropertyPaths.Contains(HiddenPath) == false)
		{
			HiddenVals.Add(MakeShared<FJsonValueString>(HiddenPath));
		}
	}
	if (HiddenVals.Num() > 0)
	{
		Root->SetArrayField(TEXT("hiddenProperties"), HiddenVals);
	}

	if (Model.PreviewWidgetClassPath != AutoModel.PreviewWidgetClassPath)
	{
		Root->SetStringField(TEXT("previewWidgetClass"), Model.PreviewWidgetClassPath);
	}

	if (Model.FullOverrideWidgetClassPath != AutoModel.FullOverrideWidgetClassPath)
	{
		Root->SetStringField(TEXT("fullOverrideWidgetClass"), Model.FullOverrideWidgetClassPath);
	}

	TArray<TSharedPtr<FJsonValue>> ExtraTabValues;
	for (const FFancyExtraTabSpec& ExtraTab : Model.ExtraTabs)
	{
		const FFancyExtraTabSpec* AutoExtraTab = AutoModel.ExtraTabs.FindByPredicate(
			[&ExtraTab](const FFancyExtraTabSpec& Candidate)
			{
				return Candidate.TabName == ExtraTab.TabName;
			});

		const bool bIsNew = (AutoExtraTab == nullptr);
		const bool bChanged = (AutoExtraTab != nullptr
			&& (AutoExtraTab->WidgetClassPath != ExtraTab.WidgetClassPath
				|| AutoExtraTab->DisplayName.EqualTo(ExtraTab.DisplayName) == false));

		if (bIsNew == false && bChanged == false)
		{
			continue;
		}

		TSharedRef<FJsonObject> Obj = MakeShared<FJsonObject>();
		Obj->SetStringField(TEXT("tabName"), ExtraTab.TabName.ToString());
		Obj->SetStringField(TEXT("displayName"), ExtraTab.DisplayName.ToString());
		Obj->SetStringField(TEXT("widgetClass"), ExtraTab.WidgetClassPath);
		ExtraTabValues.Add(MakeShared<FJsonValueObject>(Obj));
	}
	for (const FFancyExtraTabSpec& AutoExtraTab : AutoModel.ExtraTabs)
	{
		const bool bStillPresent = Model.ExtraTabs.ContainsByPredicate(
			[&AutoExtraTab](const FFancyExtraTabSpec& Candidate)
			{
				return Candidate.TabName == AutoExtraTab.TabName;
			});
		if (bStillPresent == false)
		{
			TSharedRef<FJsonObject> Obj = MakeShared<FJsonObject>();
			Obj->SetStringField(TEXT("tabName"), AutoExtraTab.TabName.ToString());
			Obj->SetStringField(TEXT("widgetClass"), FString());
			ExtraTabValues.Add(MakeShared<FJsonValueObject>(Obj));
		}
	}
	if (ExtraTabValues.Num() > 0)
	{
		Root->SetArrayField(TEXT("extraTabs"), ExtraTabValues);
	}

	FString Output;
	TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Output);
	FJsonSerializer::Serialize(Root, Writer);
	return Output;
}

bool FFancyStyleSheetSerializer::ImportFromJsonString(
	const FString& JsonString,
	const UClass* TargetClass,
	const FFancyLayoutModel& FallbackModel,
	FFancyLayoutModel& OutModel,
	TArray<FString>& OutWarnings)
{
	OutModel = FallbackModel;

	TSharedPtr<FJsonObject> Root;
	TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(JsonString);
	if (FJsonSerializer::Deserialize(Reader, Root) == false || Root.IsValid() == false)
	{
		OutWarnings.Add(TEXT("StyleSheet JSON 파싱 실패 → 자동 분석 레이아웃으로 폴백"));
		return false;
	}

	int32 SchemaVersion = 0;
	if (Root->TryGetNumberField(TEXT("schemaVersion"), SchemaVersion) == false || SchemaVersion <= 0 || SchemaVersion > SupportedSchemaVersion)
	{
		OutWarnings.Add(FString::Printf(TEXT("지원하지 않는 schemaVersion(%d) → 자동 분석 레이아웃으로 폴백"), SchemaVersion));
		return false;
	}

	FString TargetClassStr;
	if (Root->TryGetStringField(TEXT("targetClass"), TargetClassStr) && TargetClassStr.IsEmpty() == false && TargetClass != nullptr)
	{
		const bool bMatchesPath = TargetClassStr.Equals(TargetClass->GetPathName(), ESearchCase::IgnoreCase);
		const bool bMatchesName = TargetClassStr.Equals(TargetClass->GetName(), ESearchCase::IgnoreCase);
		if (bMatchesPath == false && bMatchesName == false)
		{
			OutWarnings.Add(FString::Printf(
				TEXT("targetClass 불일치 (파일='%s', 대상='%s') → 스타일 시트 무시"),
				*TargetClassStr,
				*TargetClass->GetPathName()));
			return false;
		}
	}

	bool bBoolVal = false;
	if (Root->TryGetBoolField(TEXT("showAssetBrowser"), bBoolVal))
	{
		OutModel.bShowAssetBrowser = bBoolVal;
	}
	if (Root->TryGetBoolField(TEXT("validationBanner"), bBoolVal))
	{
		OutModel.bShowValidationBanner = bBoolVal;
	}
	if (Root->TryGetBoolField(TEXT("showPreviewPanel"), bBoolVal))
	{
		OutModel.bShowPreviewPanel = bBoolVal;
	}
	if (Root->TryGetBoolField(TEXT("useCardStyle"), bBoolVal))
	{
		OutModel.bUseCardStyle = bBoolVal;
	}

	double ParsedScale = 1.0;
	if (Root->TryGetNumberField(TEXT("uiScale"), ParsedScale))
	{
		OutModel.UIScale = FMath::Clamp(static_cast<float>(ParsedScale), 0.85f, 1.35f);
	}

	FString ThemeStr;
	if (Root->TryGetStringField(TEXT("theme"), ThemeStr) && ThemeStr.IsEmpty() == false)
	{
		OutModel.ThemeName = FName(*ThemeStr);
	}

	// 자동 분석 결과(OutModel.Containers)를 보존한 채, 스타일 시트의 변경/추가 항목을 오버레이 병합한다.
	// C++에 새 배열·맵을 추가해도 기존 스타일 시트 때문에 사라지지 않도록 하기 위함이다.
	const TArray<TSharedPtr<FJsonValue>>* ContainerValues = nullptr;
	if (Root->TryGetArrayField(TEXT("masterDetailContainers"), ContainerValues) && ContainerValues != nullptr)
	{
		for (const TSharedPtr<FJsonValue>& Val : *ContainerValues)
		{
			const TSharedPtr<FJsonObject>* ObjPtr = nullptr;
			if (Val.IsValid() == false || Val->TryGetObject(ObjPtr) == false || ObjPtr == nullptr || ObjPtr->IsValid() == false)
			{
				continue;
			}

			const TSharedPtr<FJsonObject>& Obj = *ObjPtr;
			FString PropPath;
			if (Obj->TryGetStringField(TEXT("property"), PropPath) == false || PropPath.IsEmpty())
			{
				OutWarnings.Add(TEXT("masterDetailContainers 항목에 property 필드가 비어 있어 건너뜀"));
				continue;
			}

			TArray<FString> Aliases;
			const TArray<TSharedPtr<FJsonValue>>* AliasVals = nullptr;
			if (Obj->TryGetArrayField(TEXT("aliases"), AliasVals) && AliasVals != nullptr)
			{
				for (const TSharedPtr<FJsonValue>& AliasVal : *AliasVals)
				{
					FString AliasStr;
					if (AliasVal.IsValid() && AliasVal->TryGetString(AliasStr) && AliasStr.IsEmpty() == false)
					{
						Aliases.Add(AliasStr);
					}
				}
			}

			FFancyPropertyChain ResolvedChain;
			const FProperty* ResolvedProp = nullptr;
			if (ResolvePropertyChainWithRedirects(TargetClass, PropPath, Aliases, ResolvedChain, ResolvedProp) == false || ResolvedProp == nullptr)
			{
				OutWarnings.Add(FString::Printf(TEXT("프로퍼티 '%s'를 찾지 못해 스타일 항목을 건너뜀"), *PropPath));
				continue;
			}

			FFancyContainerSpec Spec;
			Spec.PropertyChain = MoveTemp(ResolvedChain);
			Spec.Aliases = MoveTemp(Aliases);

			if (const FArrayProperty* ArrayProp = CastField<FArrayProperty>(ResolvedProp))
			{
				Spec.Kind = EFancyContainerKind::Array;
				Spec.bValueIsStruct = (CastField<FStructProperty>(ArrayProp->Inner) != nullptr);
				Spec.bValueIsInstancedObject = (CastField<FObjectPropertyBase>(ArrayProp->Inner) != nullptr
					&& ArrayProp->Inner->HasAnyPropertyFlags(CPF_InstancedReference | CPF_ExportObject));
			}
			else if (const FMapProperty* MapProp = CastField<FMapProperty>(ResolvedProp))
			{
				Spec.Kind = EFancyContainerKind::Map;
				Spec.bValueIsStruct = (CastField<FStructProperty>(MapProp->ValueProp) != nullptr);
				Spec.bValueIsInstancedObject = (CastField<FObjectPropertyBase>(MapProp->ValueProp) != nullptr
					&& MapProp->ValueProp->HasAnyPropertyFlags(CPF_InstancedReference | CPF_ExportObject));
			}
			else
			{
				OutWarnings.Add(FString::Printf(TEXT("프로퍼티 '%s'는 Array/Map이 아니므로 건너뜀"), *PropPath));
				continue;
			}

			FString DisplayNameStr;
			if (Obj->TryGetStringField(TEXT("displayName"), DisplayNameStr) && DisplayNameStr.IsEmpty() == false)
			{
				Spec.DisplayName = FText::FromString(DisplayNameStr);
			}
			else
			{
				Spec.DisplayName = ResolvedProp->GetDisplayNameText();
			}

			FString TitlePropStr;
			if (Obj->TryGetStringField(TEXT("titleProperty"), TitlePropStr) && TitlePropStr.IsEmpty() == false)
			{
				Spec.TitlePropertyName = FName(*TitlePropStr);
			}

			const FString ResolvedPath = Spec.PropertyChain.ToPathString();
			FFancyContainerSpec* ExistingSpec = OutModel.Containers.FindByPredicate(
				[&ResolvedPath](const FFancyContainerSpec& Candidate)
				{
					return Candidate.PropertyChain.ToPathString().Equals(ResolvedPath, ESearchCase::IgnoreCase);
				});

			if (ExistingSpec != nullptr)
			{
				ExistingSpec->DisplayName = Spec.DisplayName;
				if (Spec.TitlePropertyName.IsNone() == false)
				{
					ExistingSpec->TitlePropertyName = Spec.TitlePropertyName;
				}
				for (const FString& Alias : Spec.Aliases)
				{
					ExistingSpec->Aliases.AddUnique(Alias);
				}
			}
			else
			{
				OutModel.Containers.Add(MoveTemp(Spec));
			}
		}
	}

	// 명시적으로 비활성화한 컨테이너 경로는 IR에 보존하고 오버레이에서 제거한다.
	const TArray<TSharedPtr<FJsonValue>>* DisabledContainerVals = nullptr;
	if (Root->TryGetArrayField(TEXT("disabledContainers"), DisabledContainerVals) && DisabledContainerVals != nullptr)
	{
		TSet<FString> DisabledPaths;
		for (const TSharedPtr<FJsonValue>& Val : *DisabledContainerVals)
		{
			FString PathStr;
			if (Val.IsValid() && Val->TryGetString(PathStr) && PathStr.IsEmpty() == false)
			{
				DisabledPaths.Add(PathStr);
				OutModel.DisabledContainerPaths.AddUnique(PathStr);
			}
		}

		OutModel.Containers.RemoveAll([&DisabledPaths](const FFancyContainerSpec& Candidate)
		{
			return DisabledPaths.Contains(Candidate.PropertyChain.ToPathString());
		});
	}

	// categoryTabs 왕복 역직렬화 (자동 분석 탭 위에 오버레이 병합).
	const TArray<TSharedPtr<FJsonValue>>* CategoryTabVals = nullptr;
	if (Root->TryGetArrayField(TEXT("categoryTabs"), CategoryTabVals) && CategoryTabVals != nullptr)
	{
		for (const TSharedPtr<FJsonValue>& Val : *CategoryTabVals)
		{
			const TSharedPtr<FJsonObject>* ObjPtr = nullptr;
			if (Val.IsValid() == false || Val->TryGetObject(ObjPtr) == false || ObjPtr == nullptr || ObjPtr->IsValid() == false)
			{
				continue;
			}

			const TSharedPtr<FJsonObject>& Obj = *ObjPtr;
			FString TabNameStr;
			if (Obj->TryGetStringField(TEXT("tabName"), TabNameStr) == false || TabNameStr.IsEmpty())
			{
				OutWarnings.Add(TEXT("categoryTabs 항목에 tabName 필드가 비어 있어 건너뜀"));
				continue;
			}

			FFancyCategoryTabSpec TabSpec;
			TabSpec.TabName = FName(*TabNameStr);

			FString DisplayNameStr;
			const bool bHasCustomDisplayName = Obj->TryGetStringField(TEXT("displayName"), DisplayNameStr) && DisplayNameStr.IsEmpty() == false;
			TabSpec.DisplayName = bHasCustomDisplayName ? FText::FromString(DisplayNameStr) : FText::FromString(TabNameStr);

			const TArray<TSharedPtr<FJsonValue>>* CatVals = nullptr;
			if (Obj->TryGetArrayField(TEXT("categories"), CatVals) && CatVals != nullptr)
			{
				for (const TSharedPtr<FJsonValue>& CatVal : *CatVals)
				{
					FString CatStr;
					if (CatVal.IsValid() && CatVal->TryGetString(CatStr) && CatStr.IsEmpty() == false)
					{
						const FName CatName(*CatStr);
						if (FancyStyleSheetSerializerPrivate::ClassHasCategory(TargetClass, FallbackModel, CatName))
						{
							TabSpec.IncludedCategories.AddUnique(CatName);
						}
					}
				}
			}

			const TArray<TSharedPtr<FJsonValue>>* PropVals = nullptr;
			if (Obj->TryGetArrayField(TEXT("properties"), PropVals) && PropVals != nullptr)
			{
				for (const TSharedPtr<FJsonValue>& PropVal : *PropVals)
				{
					FString PropStr;
					if (PropVal.IsValid() && PropVal->TryGetString(PropStr) && PropStr.IsEmpty() == false)
					{
						FFancyPropertyChain ResolvedChain;
						const FProperty* ResolvedProp = nullptr;
						if (ResolvePropertyChainWithRedirects(TargetClass, PropStr, TArray<FString>(), ResolvedChain, ResolvedProp))
						{
							TabSpec.ExplicitPropertyPaths.AddUnique(ResolvedChain.ToPathString());
						}
					}
				}
			}

			FFancyCategoryTabSpec* ExistingTab = OutModel.CategoryTabs.FindByPredicate(
				[&TabSpec](const FFancyCategoryTabSpec& Candidate)
				{
					return Candidate.TabName == TabSpec.TabName;
				});

			if (ExistingTab != nullptr)
			{
				// 기존 자동 분석 탭은 덮어쓰지 않고 병합해 C++에 새로 추가된 프로퍼티가 사라지지 않게 한다.
				if (bHasCustomDisplayName)
				{
					ExistingTab->DisplayName = TabSpec.DisplayName;
				}
				for (const FName Cat : TabSpec.IncludedCategories)
				{
					ExistingTab->IncludedCategories.AddUnique(Cat);
				}
				for (const FString& Path : TabSpec.ExplicitPropertyPaths)
				{
					ExistingTab->ExplicitPropertyPaths.AddUnique(Path);
				}
			}
			else if (TabSpec.IncludedCategories.Num() > 0 || TabSpec.ExplicitPropertyPaths.Num() > 0)
			{
				OutModel.CategoryTabs.Add(MoveTemp(TabSpec));
			}
			else
			{
				OutWarnings.Add(FString::Printf(
					TEXT("categoryTabs 항목 '%s'의 카테고리·프로퍼티가 현재 클래스에 없어 건너뜀"),
					*TabNameStr));
			}
		}
	}

	const TArray<TSharedPtr<FJsonValue>>* HiddenVals = nullptr;
	if (Root->TryGetArrayField(TEXT("hiddenProperties"), HiddenVals) && HiddenVals != nullptr)
	{
		for (const TSharedPtr<FJsonValue>& Val : *HiddenVals)
		{
			FString PathStr;
			if (Val.IsValid() && Val->TryGetString(PathStr) && PathStr.IsEmpty() == false)
			{
				OutModel.HiddenPropertyPaths.AddUnique(PathStr);
			}
		}
	}

	FString PreviewWidgetPathStr;
	if (Root->TryGetStringField(TEXT("previewWidgetClass"), PreviewWidgetPathStr))
	{
		OutModel.PreviewWidgetClassPath = PreviewWidgetPathStr.TrimStartAndEnd();
	}

	FString FullOverridePathStr;
	if (Root->TryGetStringField(TEXT("fullOverrideWidgetClass"), FullOverridePathStr))
	{
		OutModel.FullOverrideWidgetClassPath = FullOverridePathStr.TrimStartAndEnd();
	}

	const TArray<TSharedPtr<FJsonValue>>* ExtraTabVals = nullptr;
	if (Root->TryGetArrayField(TEXT("extraTabs"), ExtraTabVals) && ExtraTabVals != nullptr)
	{
		for (const TSharedPtr<FJsonValue>& Val : *ExtraTabVals)
		{
			const TSharedPtr<FJsonObject>* ObjPtr = nullptr;
			if (Val.IsValid() == false || Val->TryGetObject(ObjPtr) == false || ObjPtr == nullptr || ObjPtr->IsValid() == false)
			{
				continue;
			}

			const TSharedPtr<FJsonObject>& Obj = *ObjPtr;
			FString TabNameStr;
			if (Obj->TryGetStringField(TEXT("tabName"), TabNameStr) == false || TabNameStr.IsEmpty())
			{
				OutWarnings.Add(TEXT("extraTabs 항목에 tabName 필드가 비어 있어 건너뜀"));
				continue;
			}

			const FName TabName(*TabNameStr);
			FString WidgetClassStr;
			const bool bHasWidgetClassField = Obj->TryGetStringField(TEXT("widgetClass"), WidgetClassStr);
			WidgetClassStr.TrimStartAndEndInline();

			if (bHasWidgetClassField && WidgetClassStr.IsEmpty())
			{
				OutModel.ExtraTabs.RemoveAll([TabName](const FFancyExtraTabSpec& Candidate)
				{
					return Candidate.TabName == TabName;
				});
				continue;
			}

			if (bHasWidgetClassField == false)
			{
				OutWarnings.Add(FString::Printf(TEXT("extraTabs 항목 '%s'에 widgetClass 필드가 없어 건너뜀"), *TabNameStr));
				continue;
			}

			FString DisplayNameStr;
			const bool bHasDisplayName = Obj->TryGetStringField(TEXT("displayName"), DisplayNameStr) && DisplayNameStr.IsEmpty() == false;

			FFancyExtraTabSpec* ExistingTab = OutModel.ExtraTabs.FindByPredicate(
				[TabName](const FFancyExtraTabSpec& Candidate)
				{
					return Candidate.TabName == TabName;
				});

			if (ExistingTab != nullptr)
			{
				ExistingTab->WidgetClassPath = WidgetClassStr;
				if (bHasDisplayName)
				{
					ExistingTab->DisplayName = FText::FromString(DisplayNameStr);
				}
			}
			else
			{
				FFancyExtraTabSpec NewTab;
				NewTab.TabName = TabName;
				NewTab.DisplayName = bHasDisplayName ? FText::FromString(DisplayNameStr) : FText::FromString(TabNameStr);
				NewTab.WidgetClassPath = WidgetClassStr;
				OutModel.ExtraTabs.Add(MoveTemp(NewTab));
			}
		}
	}

	return true;
}

FString FFancyStyleSheetSerializer::GetTeamStyleDirectory()
{
	return FPaths::Combine(FPaths::ProjectConfigDir(), TEXT("FancyDetails"));
}

FString FFancyStyleSheetSerializer::GetLocalOverrideStyleDirectory()
{
	return FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Config"), TEXT("FancyDetails"));
}

FString FFancyStyleSheetSerializer::GetTeamStyleFilePath(const UClass* TargetClass)
{
	if (TargetClass == nullptr)
	{
		return FString();
	}
	return FPaths::Combine(GetTeamStyleDirectory(), TargetClass->GetName() + TEXT(".fancystyle.json"));
}

FString FFancyStyleSheetSerializer::GetLocalOverrideStyleFilePath(const UClass* TargetClass)
{
	if (TargetClass == nullptr)
	{
		return FString();
	}
	return FPaths::Combine(GetLocalOverrideStyleDirectory(), TargetClass->GetName() + TEXT(".fancystyle.json"));
}

bool FFancyStyleSheetSerializer::TryLoadStyleForClass(
	const UClass* TargetClass,
	const FFancyLayoutModel& FallbackModel,
	FFancyLayoutModel& OutModel,
	TArray<FString>& OutWarnings,
	bool bIncludeLocalOverrides)
{
	if (TargetClass == nullptr)
	{
		return false;
	}

	TArray<FString, TInlineAllocator<2>> CandidatePaths;
	if (bIncludeLocalOverrides)
	{
		CandidatePaths.Add(GetLocalOverrideStyleFilePath(TargetClass));
	}
	CandidatePaths.Add(GetTeamStyleFilePath(TargetClass));

	for (const FString& FilePath : CandidatePaths)
	{
		if (FPaths::FileExists(FilePath) == false)
		{
			continue;
		}

		FString JsonContent;
		if (FFileHelper::LoadFileToString(JsonContent, *FilePath) == false)
		{
			OutWarnings.Add(FString::Printf(TEXT("스타일 파일 읽기 실패('%s') → 다음 후보로 폴백"), *FilePath));
			continue;
		}

		if (ImportFromJsonString(JsonContent, TargetClass, FallbackModel, OutModel, OutWarnings))
		{
			return true;
		}

		// 개인 파일이 깨졌거나 불일치하면 팀 파일까지 계속 시도한다.
		OutWarnings.Add(FString::Printf(TEXT("스타일 파일 적용 실패('%s') → 다음 후보로 폴백"), *FilePath));
	}

	return false;
}

bool FFancyStyleSheetSerializer::SaveLocalOverrideStyle(const FFancyLayoutModel& Model, FString* OutSavedPath)
{
	const UClass* TargetClass = Model.TargetClass.Get();
	if (TargetClass == nullptr)
	{
		return false;
	}

	const FString FilePath = GetLocalOverrideStyleFilePath(TargetClass);
	const FString JsonText = ExportToJsonString(Model);
	if (FFileHelper::SaveStringToFile(JsonText, *FilePath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM) == false)
	{
		return false;
	}

	if (OutSavedPath != nullptr)
	{
		*OutSavedPath = FilePath;
	}
	return true;
}

bool FFancyStyleSheetSerializer::ResolvePropertyChainWithRedirects(
	const UClass* TargetClass,
	const FString& PrimaryPath,
	const TArray<FString>& Aliases,
	FFancyPropertyChain& OutResolvedChain,
	const FProperty*& OutProperty)
{
	OutProperty = nullptr;
	if (TargetClass == nullptr)
	{
		return false;
	}

	FFancyPropertyChain Candidate = FFancyPropertyChain::FromPathString(PrimaryPath);
	if (const FProperty* Found = FFancyPropertyAnalyzer::FindPropertyByChain(TargetClass, Candidate))
	{
		OutResolvedChain = MoveTemp(Candidate);
		OutProperty = Found;
		return true;
	}

	if (FancyStyleSheetSerializerPrivate::TryResolveViaCoreRedirects(TargetClass, PrimaryPath, OutResolvedChain, OutProperty))
	{
		return true;
	}

	for (const FString& Alias : Aliases)
	{
		FFancyPropertyChain AliasChain = FFancyPropertyChain::FromPathString(Alias);
		if (const FProperty* Found = FFancyPropertyAnalyzer::FindPropertyByChain(TargetClass, AliasChain))
		{
			OutResolvedChain = MoveTemp(AliasChain);
			OutProperty = Found;
			return true;
		}
	}

	return false;
}

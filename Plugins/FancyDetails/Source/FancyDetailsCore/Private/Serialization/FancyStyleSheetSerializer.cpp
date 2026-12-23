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
}

FString FFancyStyleSheetSerializer::ExportToJsonString(const FFancyLayoutModel& Model)
{
	TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetNumberField(TEXT("schemaVersion"), SupportedSchemaVersion);
	Root->SetStringField(TEXT("targetClass"), Model.TargetClassPath);
	Root->SetBoolField(TEXT("showAssetBrowser"), Model.bShowAssetBrowser);
	Root->SetBoolField(TEXT("validationBanner"), Model.bShowValidationBanner);
	Root->SetBoolField(TEXT("useCardStyle"), Model.bUseCardStyle);
	Root->SetStringField(TEXT("theme"), Model.ThemeName.ToString());

	TArray<TSharedPtr<FJsonValue>> ContainerValues;
	for (const FFancyContainerSpec& Spec : Model.Containers)
	{
		TSharedRef<FJsonObject> Obj = MakeShared<FJsonObject>();
		Obj->SetStringField(TEXT("property"), Spec.PropertyChain.ToPathString());
		Obj->SetStringField(TEXT("kind"), FancyStyleSheetSerializerPrivate::ContainerKindToString(Spec.Kind));
		Obj->SetStringField(TEXT("displayName"), Spec.DisplayName.ToString());
		if (Spec.TitlePropertyName.IsNone() == false)
		{
			Obj->SetStringField(TEXT("titleProperty"), Spec.TitlePropertyName.ToString());
		}

		if (Spec.Aliases.Num() > 0)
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
	Root->SetArrayField(TEXT("masterDetailContainers"), ContainerValues);

	TArray<TSharedPtr<FJsonValue>> CategoryTabValues;
	for (const FFancyCategoryTabSpec& Tab : Model.CategoryTabs)
	{
		TSharedRef<FJsonObject> Obj = MakeShared<FJsonObject>();
		Obj->SetStringField(TEXT("tabName"), Tab.TabName.ToString());
		Obj->SetStringField(TEXT("displayName"), Tab.DisplayName.ToString());

		TArray<TSharedPtr<FJsonValue>> CatVals;
		for (const FName Cat : Tab.IncludedCategories)
		{
			CatVals.Add(MakeShared<FJsonValueString>(Cat.ToString()));
		}
		Obj->SetArrayField(TEXT("categories"), CatVals);

		TArray<TSharedPtr<FJsonValue>> PropVals;
		for (const FString& Path : Tab.ExplicitPropertyPaths)
		{
			PropVals.Add(MakeShared<FJsonValueString>(Path));
		}
		Obj->SetArrayField(TEXT("properties"), PropVals);

		CategoryTabValues.Add(MakeShared<FJsonValueObject>(Obj));
	}
	Root->SetArrayField(TEXT("categoryTabs"), CategoryTabValues);

	TArray<TSharedPtr<FJsonValue>> HiddenVals;
	for (const FString& HiddenPath : Model.HiddenPropertyPaths)
	{
		HiddenVals.Add(MakeShared<FJsonValueString>(HiddenPath));
	}
	Root->SetArrayField(TEXT("hiddenProperties"), HiddenVals);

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

	bool bBoolVal = false;
	if (Root->TryGetBoolField(TEXT("showAssetBrowser"), bBoolVal))
	{
		OutModel.bShowAssetBrowser = bBoolVal;
	}
	if (Root->TryGetBoolField(TEXT("validationBanner"), bBoolVal))
	{
		OutModel.bShowValidationBanner = bBoolVal;
	}
	if (Root->TryGetBoolField(TEXT("useCardStyle"), bBoolVal))
	{
		OutModel.bUseCardStyle = bBoolVal;
	}

	FString ThemeStr;
	if (Root->TryGetStringField(TEXT("theme"), ThemeStr) && ThemeStr.IsEmpty() == false)
	{
		OutModel.ThemeName = FName(*ThemeStr);
	}

	const TArray<TSharedPtr<FJsonValue>>* ContainerValues = nullptr;
	if (Root->TryGetArrayField(TEXT("masterDetailContainers"), ContainerValues) && ContainerValues != nullptr)
	{
		TArray<FFancyContainerSpec> ResolvedContainers;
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

			ResolvedContainers.Add(MoveTemp(Spec));
		}

		if (ResolvedContainers.Num() > 0 || ContainerValues->Num() == 0)
		{
			OutModel.Containers = MoveTemp(ResolvedContainers);
		}
		else if (FallbackModel.Containers.Num() > 0)
		{
			OutWarnings.Add(TEXT("스타일 시트의 모든 컨테이너 경로가 무효하여 자동 분석 컨테이너로 폴백"));
		}
	}

	const TArray<TSharedPtr<FJsonValue>>* HiddenVals = nullptr;
	if (Root->TryGetArrayField(TEXT("hiddenProperties"), HiddenVals) && HiddenVals != nullptr)
	{
		OutModel.HiddenPropertyPaths.Reset();
		for (const TSharedPtr<FJsonValue>& Val : *HiddenVals)
		{
			FString PathStr;
			if (Val.IsValid() && Val->TryGetString(PathStr) && PathStr.IsEmpty() == false)
			{
				OutModel.HiddenPropertyPaths.AddUnique(PathStr);
			}
		}
	}

	return true;
}

FString FFancyStyleSheetSerializer::GetTeamStyleFilePath(const UClass* TargetClass)
{
	if (TargetClass == nullptr)
	{
		return FString();
	}
	return FPaths::Combine(FPaths::ProjectConfigDir(), TEXT("FancyDetails"), TargetClass->GetName() + TEXT(".fancystyle.json"));
}

FString FFancyStyleSheetSerializer::GetLocalOverrideStyleFilePath(const UClass* TargetClass)
{
	if (TargetClass == nullptr)
	{
		return FString();
	}
	return FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Config"), TEXT("FancyDetails"), TargetClass->GetName() + TEXT(".fancystyle.json"));
}

bool FFancyStyleSheetSerializer::TryLoadStyleForClass(
	const UClass* TargetClass,
	const FFancyLayoutModel& FallbackModel,
	FFancyLayoutModel& OutModel,
	TArray<FString>& OutWarnings)
{
	if (TargetClass == nullptr)
	{
		return false;
	}

	const FString CandidatePaths[2] = {
		GetLocalOverrideStyleFilePath(TargetClass),
		GetTeamStyleFilePath(TargetClass),
	};

	for (const FString& FilePath : CandidatePaths)
	{
		if (FPaths::FileExists(FilePath))
		{
			FString JsonContent;
			if (FFileHelper::LoadFileToString(JsonContent, *FilePath))
			{
				return ImportFromJsonString(JsonContent, TargetClass, FallbackModel, OutModel, OutWarnings);
			}
		}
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

#include "FancySidecarExporter.h"

#include "Animation/AnimationAsset.h"
#include "Core/FancyLayoutModel.h"
#include "Core/FancyPropertyAnalyzer.h"
#include "Core/FancyTheme.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "FXSystemAsset.h"
#include "FancyDetailsCoreModule.h"
#include "GameFramework/Actor.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "Internationalization/Text.h"
#include "Logging/TokenizedMessage.h"
#include "Materials/MaterialInterface.h"
#include "Misc/DataValidation.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Serialization/FancyStyleSheetSerializer.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Styling/SlateBrush.h"
#include "UObject/EnumProperty.h"
#include "UObject/SoftObjectPtr.h"
#include "UObject/TextProperty.h"
#include "UObject/UnrealType.h"

namespace FancySidecarExporterPrivate
{
	const FName InstancedStructName(TEXT("InstancedStruct"));
	const FName GameplayTagStructName(TEXT("GameplayTag"));
	const FName GameplayTagNameField(TEXT("TagName"));

	/** types 스키마 테이블에 포함할 편집/표시 가능 프로퍼티 (VisibleAnywhere 읽기전용 포함). */
	bool IsSchemaSidecarProperty(const FProperty* Property)
	{
		if (Property == nullptr)
		{
			return false;
		}
		if (Property->HasAnyPropertyFlags(CPF_Edit) == false)
		{
			return false;
		}
		if (Property->HasAnyPropertyFlags(CPF_Transient | CPF_Deprecated))
		{
			return false;
		}
		return true;
	}

	/** DataBridgeExportWalker::ShouldWalk와 동일하게 CPF_EditConst를 제외해 export.json과 1:1 경로 정합을 유지한다. */
	bool ShouldWalkInstanceProperty(const FProperty* Property)
	{
		return IsSchemaSidecarProperty(Property)
			&& Property->HasAnyPropertyFlags(CPF_EditConst) == false;
	}

	bool IsUnsupportedWeakOrLazyProperty(const FProperty* Property)
	{
		return CastField<FWeakObjectProperty>(Property) != nullptr
			|| CastField<FLazyObjectProperty>(Property) != nullptr;
	}

	bool HasMetaOrAlias(const FField* Field, const TCHAR* Primary, const TCHAR* Alias)
	{
		if (Field == nullptr)
		{
			return false;
		}
		return Field->HasMetaData(Primary) || (Alias != nullptr && Field->HasMetaData(Alias));
	}

	FString GetMetaOrAlias(const FField* Field, const TCHAR* Primary, const TCHAR* Alias)
	{
		if (Field == nullptr)
		{
			return FString();
		}
		if (Field->HasMetaData(Primary))
		{
			return Field->GetMetaData(Primary);
		}
		if (Alias != nullptr && Field->HasMetaData(Alias))
		{
			return Field->GetMetaData(Alias);
		}
		return FString();
	}

	FString CleanToolTip(const FString& RawToolTip)
	{
		if (RawToolTip.IsEmpty())
		{
			return FString();
		}

		TArray<FString> Lines;
		RawToolTip.ParseIntoArrayLines(Lines);

		TArray<FString> Cleaned;
		for (FString& Line : Lines)
		{
			Line.TrimStartAndEndInline();
			while (Line.RemoveFromStart(TEXT("*")))
			{
			}
			Line.TrimStartAndEndInline();
			if (Line.IsEmpty() == false)
			{
				Cleaned.Add(Line);
			}
		}
		return FString::Join(Cleaned, TEXT("\n"));
	}

	/** FancyPropertyAnalyzer::IsNiagaraSystemClass와 동일하게 Cascade(UParticleSystem)를 제외하고 NiagaraSystem만 판별한다. */
	bool IsNiagaraSystemClass(const UClass* Class)
	{
		if (Class == nullptr || Class->IsChildOf(UFXSystemAsset::StaticClass()) == false)
		{
			return false;
		}
		for (const UClass* Cur = Class; Cur != nullptr; Cur = Cur->GetSuperClass())
		{
			if (Cur->GetFName() == FName(TEXT("NiagaraSystem")))
			{
				return true;
			}
		}
		return false;
	}

	const TCHAR* PreviewKindToString(EFancyPreviewResourceKind Kind)
	{
		switch (Kind)
		{
		case EFancyPreviewResourceKind::Texture2D:
			return TEXT("Texture2D");
		case EFancyPreviewResourceKind::Material:
			return TEXT("Material");
		case EFancyPreviewResourceKind::SlateBrush:
			return TEXT("SlateBrush");
		case EFancyPreviewResourceKind::StaticMesh:
			return TEXT("StaticMesh");
		case EFancyPreviewResourceKind::SkeletalMesh:
			return TEXT("SkeletalMesh");
		case EFancyPreviewResourceKind::AnimationAsset:
			return TEXT("AnimationAsset");
		case EFancyPreviewResourceKind::ActorClass:
			return TEXT("ActorClass");
		case EFancyPreviewResourceKind::NiagaraSystem:
			return TEXT("NiagaraSystem");
		default:
			return TEXT("Unknown");
		}
	}

	bool TryClassifyPreviewProperty(
		const FProperty* Property,
		EFancyPreviewResourceKind& OutKind,
		bool& bOutIsSoft)
	{
		bOutIsSoft = false;
		if (Property == nullptr || IsUnsupportedWeakOrLazyProperty(Property))
		{
			return false;
		}

		if (const FStructProperty* StructProp = CastField<FStructProperty>(Property))
		{
			if (StructProp->Struct == TBaseStructure<FSlateBrush>::Get())
			{
				OutKind = EFancyPreviewResourceKind::SlateBrush;
				return true;
			}
			return false;
		}

		if (const FSoftClassProperty* SoftClassProp = CastField<FSoftClassProperty>(Property))
		{
			if (SoftClassProp->MetaClass != nullptr && SoftClassProp->MetaClass->IsChildOf(AActor::StaticClass()))
			{
				OutKind = EFancyPreviewResourceKind::ActorClass;
				bOutIsSoft = true;
				return true;
			}
			return false;
		}

		if (const FClassProperty* ClassProp = CastField<FClassProperty>(Property))
		{
			if (ClassProp->MetaClass != nullptr && ClassProp->MetaClass->IsChildOf(AActor::StaticClass()))
			{
				OutKind = EFancyPreviewResourceKind::ActorClass;
				return true;
			}
			return false;
		}

		if (const FSoftObjectProperty* SoftObjProp = CastField<FSoftObjectProperty>(Property))
		{
			const UClass* TargetCls = SoftObjProp->PropertyClass;
			if (TargetCls == nullptr)
			{
				return false;
			}
			bOutIsSoft = true;
			if (TargetCls->IsChildOf(UTexture2D::StaticClass()))
			{
				OutKind = EFancyPreviewResourceKind::Texture2D;
				return true;
			}
			if (TargetCls->IsChildOf(UMaterialInterface::StaticClass()))
			{
				OutKind = EFancyPreviewResourceKind::Material;
				return true;
			}
			if (TargetCls->IsChildOf(UStaticMesh::StaticClass()))
			{
				OutKind = EFancyPreviewResourceKind::StaticMesh;
				return true;
			}
			if (TargetCls->IsChildOf(USkeletalMesh::StaticClass()))
			{
				OutKind = EFancyPreviewResourceKind::SkeletalMesh;
				return true;
			}
			if (TargetCls->IsChildOf(UAnimationAsset::StaticClass()))
			{
				OutKind = EFancyPreviewResourceKind::AnimationAsset;
				return true;
			}
			if (IsNiagaraSystemClass(TargetCls))
			{
				OutKind = EFancyPreviewResourceKind::NiagaraSystem;
				return true;
			}
			return false;
		}

		if (const FObjectPropertyBase* ObjProp = CastField<FObjectPropertyBase>(Property))
		{
			const UClass* TargetCls = ObjProp->PropertyClass;
			if (TargetCls == nullptr)
			{
				return false;
			}
			if (TargetCls->IsChildOf(UTexture2D::StaticClass()))
			{
				OutKind = EFancyPreviewResourceKind::Texture2D;
				return true;
			}
			if (TargetCls->IsChildOf(UMaterialInterface::StaticClass()))
			{
				OutKind = EFancyPreviewResourceKind::Material;
				return true;
			}
			if (TargetCls->IsChildOf(UStaticMesh::StaticClass()))
			{
				OutKind = EFancyPreviewResourceKind::StaticMesh;
				return true;
			}
			if (TargetCls->IsChildOf(USkeletalMesh::StaticClass()))
			{
				OutKind = EFancyPreviewResourceKind::SkeletalMesh;
				return true;
			}
			if (TargetCls->IsChildOf(UAnimationAsset::StaticClass()))
			{
				OutKind = EFancyPreviewResourceKind::AnimationAsset;
				return true;
			}
			if (IsNiagaraSystemClass(TargetCls))
			{
				OutKind = EFancyPreviewResourceKind::NiagaraSystem;
				return true;
			}
		}

		return false;
	}

	FString ClassifyPropertyTypeName(const FProperty* Property)
	{
		if (Property == nullptr)
		{
			return TEXT("Unknown");
		}
		if (CastField<FWeakObjectProperty>(Property) != nullptr)
		{
			return TEXT("WeakObject");
		}
		if (CastField<FLazyObjectProperty>(Property) != nullptr)
		{
			return TEXT("LazyObject");
		}
		if (CastField<FBoolProperty>(Property) != nullptr)
		{
			return TEXT("Bool");
		}
		if (CastField<FEnumProperty>(Property) != nullptr)
		{
			return TEXT("Enum");
		}
		if (const FByteProperty* ByteProp = CastField<FByteProperty>(Property))
		{
			return (ByteProp->Enum != nullptr) ? TEXT("Enum") : TEXT("Numeric");
		}
		if (CastField<FNumericProperty>(Property) != nullptr)
		{
			return Property->HasMetaData(TEXT("Bitmask")) ? TEXT("Bitmask") : TEXT("Numeric");
		}
		if (CastField<FStrProperty>(Property) != nullptr)
		{
			return TEXT("String");
		}
		if (CastField<FNameProperty>(Property) != nullptr)
		{
			return TEXT("Name");
		}
		if (CastField<FTextProperty>(Property) != nullptr)
		{
			return TEXT("Text");
		}
		if (const FStructProperty* StructProp = CastField<FStructProperty>(Property))
		{
			if (StructProp->Struct != nullptr && StructProp->Struct->GetFName() == InstancedStructName)
			{
				return TEXT("InstancedStruct");
			}
			if (StructProp->Struct != nullptr && StructProp->Struct->GetFName() == GameplayTagStructName)
			{
				return TEXT("GameplayTag");
			}
			return TEXT("Struct");
		}
		if (CastField<FArrayProperty>(Property) != nullptr)
		{
			return TEXT("Array");
		}
		if (CastField<FSetProperty>(Property) != nullptr)
		{
			return TEXT("Set");
		}
		if (CastField<FMapProperty>(Property) != nullptr)
		{
			return TEXT("Map");
		}
		if (CastField<FSoftClassProperty>(Property) != nullptr || CastField<FClassProperty>(Property) != nullptr)
		{
			return TEXT("Class");
		}
		if (Property->HasAnyPropertyFlags(CPF_InstancedReference))
		{
			return TEXT("InstancedObject");
		}
		if (CastField<FSoftObjectProperty>(Property) != nullptr)
		{
			return TEXT("SoftObject");
		}
		if (CastField<FObjectPropertyBase>(Property) != nullptr)
		{
			return TEXT("Object");
		}
		return Property->GetClass()->GetName();
	}

	/** DataBridgeExportWalker::ExportMap과 동일한 문자열 키 판정 규칙 (Weak/Lazy 포인터 제외). */
	bool TryExtractStringMapKey(const FProperty* KeyProperty, const void* KeyPtr, FString& OutKey)
	{
		if (KeyProperty == nullptr || KeyPtr == nullptr || IsUnsupportedWeakOrLazyProperty(KeyProperty))
		{
			return false;
		}
		if (const FStrProperty* StrProp = CastField<FStrProperty>(KeyProperty))
		{
			OutKey = StrProp->GetPropertyValue(KeyPtr);
			return true;
		}
		if (const FNameProperty* NameProp = CastField<FNameProperty>(KeyProperty))
		{
			OutKey = NameProp->GetPropertyValue(KeyPtr).ToString();
			return true;
		}
		if (const FTextProperty* TextProp = CastField<FTextProperty>(KeyProperty))
		{
			const FText& TextVal = TextProp->GetPropertyValue(KeyPtr);
			const FString* Source = FTextInspector::GetSourceString(TextVal);
			OutKey = (Source != nullptr) ? *Source : TextVal.ToString();
			return true;
		}
		if (const FEnumProperty* EnumProp = CastField<FEnumProperty>(KeyProperty))
		{
			if (const UEnum* Enum = EnumProp->GetEnum())
			{
				const int64 RawVal = EnumProp->GetUnderlyingProperty()->GetSignedIntPropertyValue(KeyPtr);
				const FString EnumName = Enum->GetNameStringByValue(RawVal);
				if (EnumName.IsEmpty() == false)
				{
					OutKey = EnumName;
					return true;
				}
			}
			return false;
		}
		if (const FByteProperty* ByteProp = CastField<FByteProperty>(KeyProperty))
		{
			if (ByteProp->Enum != nullptr)
			{
				const FString EnumName = ByteProp->Enum->GetNameStringByValue(ByteProp->GetPropertyValue(KeyPtr));
				if (EnumName.IsEmpty() == false)
				{
					OutKey = EnumName;
					return true;
				}
			}
			return false;
		}
		if (const FStructProperty* StructProp = CastField<FStructProperty>(KeyProperty))
		{
			// GameplayTags 모듈에 의존하지 않고 리플렉션으로 FGameplayTag::TagName을 읽어 DataBridge 표기와 일치시킨다.
			if (StructProp->Struct != nullptr && StructProp->Struct->GetFName() == GameplayTagStructName)
			{
				if (const FNameProperty* TagNameProp = CastField<FNameProperty>(StructProp->Struct->FindPropertyByName(GameplayTagNameField)))
				{
					const FName TagName = TagNameProp->GetPropertyValue_InContainer(KeyPtr);
					OutKey = TagName.IsNone() ? FString() : TagName.ToString();
					return true;
				}
			}
			return false;
		}
		if (const FSoftObjectProperty* SoftProp = CastField<FSoftObjectProperty>(KeyProperty))
		{
			const FSoftObjectPath Path = SoftProp->GetPropertyValuePtr(KeyPtr)->ToSoftObjectPath();
			if (Path.IsNull() == false)
			{
				OutKey = FFancySidecarExporter::ToPreferredAssetPath(Path.ToString());
				return true;
			}
			return false;
		}
		if (const FObjectPropertyBase* ObjProp = CastField<FObjectPropertyBase>(KeyProperty))
		{
			if (const UObject* Obj = ObjProp->GetObjectPropertyValue(KeyPtr))
			{
				OutKey = FFancySidecarExporter::ToPreferredAssetPath(Obj->GetPathName());
				return true;
			}
			return false;
		}

		return false;
	}

	/** TSoftObjectPtr/하드 참조/FSlateBrush에서 강제 로드 없이 프리뷰 대상 경로만 추출한다 (Weak/Lazy 제외). */
	bool TryReadPreviewSoftPathWithoutLoad(const FProperty* Property, const void* ValuePtr, FSoftObjectPath& OutPath)
	{
		OutPath.Reset();
		if (Property == nullptr || ValuePtr == nullptr || IsUnsupportedWeakOrLazyProperty(Property))
		{
			return false;
		}

		if (const FStructProperty* StructProp = CastField<FStructProperty>(Property))
		{
			if (StructProp->Struct == TBaseStructure<FSlateBrush>::Get())
			{
				const FSlateBrush* Brush = static_cast<const FSlateBrush*>(ValuePtr);
				if (UObject* ResObj = Brush->GetResourceObject())
				{
					OutPath = FSoftObjectPath(ResObj);
					return OutPath.IsNull() == false;
				}
			}
			return false;
		}

		if (const FSoftObjectProperty* SoftProp = CastField<FSoftObjectProperty>(Property))
		{
			OutPath = SoftProp->GetPropertyValuePtr(ValuePtr)->ToSoftObjectPath();
			return OutPath.IsNull() == false;
		}

		if (const FObjectPropertyBase* ObjProp = CastField<FObjectPropertyBase>(Property))
		{
			if (const UObject* Obj = ObjProp->GetObjectPropertyValue(ValuePtr))
			{
				OutPath = FSoftObjectPath(Obj);
				return OutPath.IsNull() == false;
			}
		}

		return false;
	}

	TSharedRef<FJsonObject> BuildLayoutSummaryJson(const UClass* TargetClass, bool bIncludeLocalStyleOverrides)
	{
		FFancyLayoutModel BaseModel = FFancyPropertyAnalyzer::AnalyzeClass(TargetClass);
		FFancyLayoutModel MergedModel = BaseModel;
		TArray<FString> UnusedWarnings;
		FFancyStyleSheetSerializer::TryLoadStyleForClass(TargetClass, BaseModel, MergedModel, UnusedWarnings, bIncludeLocalStyleOverrides);

		TSharedRef<FJsonObject> LayoutObj = MakeShared<FJsonObject>();
		LayoutObj->SetStringField(TEXT("themeName"), MergedModel.ThemeName.ToString());
		LayoutObj->SetBoolField(TEXT("useCardStyle"), MergedModel.bUseCardStyle);
		LayoutObj->SetBoolField(TEXT("showAssetBrowser"), MergedModel.bShowAssetBrowser);
		LayoutObj->SetBoolField(TEXT("showValidationBanner"), MergedModel.bShowValidationBanner);
		LayoutObj->SetBoolField(TEXT("showPreviewPanel"), MergedModel.bShowPreviewPanel);

		TArray<TSharedPtr<FJsonValue>> TabsArr;
		for (const FFancyCategoryTabSpec& Tab : MergedModel.CategoryTabs)
		{
			TSharedRef<FJsonObject> TabObj = MakeShared<FJsonObject>();
			TabObj->SetStringField(TEXT("tabName"), Tab.TabName.ToString());
			TabObj->SetStringField(TEXT("displayName"), Tab.DisplayName.ToString());

			TArray<TSharedPtr<FJsonValue>> Cats;
			for (const FName CatName : Tab.IncludedCategories)
			{
				Cats.Add(MakeShared<FJsonValueString>(CatName.ToString()));
			}
			TabObj->SetArrayField(TEXT("includedCategories"), Cats);

			TArray<TSharedPtr<FJsonValue>> ExplicitProps;
			for (const FString& Path : Tab.ExplicitPropertyPaths)
			{
				ExplicitProps.Add(MakeShared<FJsonValueString>(Path));
			}
			TabObj->SetArrayField(TEXT("explicitPropertyPaths"), ExplicitProps);
			TabsArr.Add(MakeShared<FJsonValueObject>(TabObj));
		}
		LayoutObj->SetArrayField(TEXT("categoryTabs"), TabsArr);

		TArray<TSharedPtr<FJsonValue>> ContainersArr;
		for (const FFancyContainerSpec& Container : MergedModel.Containers)
		{
			TSharedRef<FJsonObject> ContainerObj = MakeShared<FJsonObject>();
			ContainerObj->SetStringField(TEXT("propertyPath"), Container.PropertyChain.ToPathString());
			ContainerObj->SetStringField(TEXT("kind"), Container.Kind == EFancyContainerKind::Map ? TEXT("Map") : TEXT("Array"));
			ContainerObj->SetStringField(TEXT("displayName"), Container.DisplayName.ToString());
			ContainerObj->SetStringField(TEXT("category"), Container.CategoryName.ToString());
			if (Container.TitlePropertyName.IsNone() == false)
			{
				ContainerObj->SetStringField(TEXT("titleProperty"), Container.TitlePropertyName.ToString());
			}
			ContainerObj->SetBoolField(TEXT("valueIsStruct"), Container.bValueIsStruct);
			ContainerObj->SetBoolField(TEXT("valueIsInstancedObject"), Container.bValueIsInstancedObject);
			ContainersArr.Add(MakeShared<FJsonValueObject>(ContainerObj));
		}
		LayoutObj->SetArrayField(TEXT("containers"), ContainersArr);

		TArray<TSharedPtr<FJsonValue>> HiddenArr;
		for (const FString& HiddenPath : MergedModel.HiddenPropertyPaths)
		{
			HiddenArr.Add(MakeShared<FJsonValueString>(HiddenPath));
		}
		LayoutObj->SetArrayField(TEXT("hiddenPropertyPaths"), HiddenArr);

		return LayoutObj;
	}

	struct FSidecarBuildState
	{
		const FFancySidecarExportOptions& Options;
		FFancyThumbnailExtractor ThumbnailExtractor;
		TSet<const UStruct*> VisitedTypes;
		TSharedRef<FJsonObject> TypesJson = MakeShared<FJsonObject>();
		TSet<const UClass*> CollectedClasses;
		int32 ExtractedThumbnailCount = 0;
		int32 SkippedHeadlessThumbnailCount = 0;
		int32 ThumbnailReferenceCount = 0;

		explicit FSidecarBuildState(const FFancySidecarExportOptions& InOptions)
			: Options(InOptions)
		{
		}

		void RecordStructTypeField(FJsonObject& FieldMeta, const TCHAR* FieldKey, const UScriptStruct* ScriptStruct)
		{
			if (ScriptStruct == nullptr || ScriptStruct->GetFName() == InstancedStructName)
			{
				// InstancedStruct는 types 테이블에 등록하지 않으므로 댕글링 structType 키를 남기지 않는다.
				return;
			}
			FieldMeta.SetStringField(FieldKey, ScriptStruct->GetPathName());
			CollectTypeSchemaRecursive(ScriptStruct);
		}

		void CollectTypeSchemaRecursive(const UStruct* Struct)
		{
			if (Struct == nullptr || VisitedTypes.Contains(Struct))
			{
				return;
			}
			if (Struct->GetFName() == InstancedStructName)
			{
				return;
			}

			VisitedTypes.Add(Struct);

			const UClass* AsClass = Cast<UClass>(Struct);
			if (AsClass != nullptr)
			{
				CollectedClasses.Add(AsClass);
			}

			TSharedRef<FJsonObject> TypeObj = MakeShared<FJsonObject>();
			TypeObj->SetStringField(TEXT("displayName"), Struct->GetDisplayNameText().ToString());
			TypeObj->SetBoolField(TEXT("isClass"), AsClass != nullptr);
			if (const UStruct* SuperStruct = Struct->GetSuperStruct())
			{
				TypeObj->SetStringField(TEXT("superType"), SuperStruct->GetPathName());
			}

			if (AsClass != nullptr && Options.bIncludeLayoutSummary)
			{
				TypeObj->SetObjectField(TEXT("layout"), BuildLayoutSummaryJson(AsClass, Options.bIncludeLocalStyleOverrides));
			}

			TSharedRef<FJsonObject> FieldsObj = MakeShared<FJsonObject>();
			int32 FieldOrder = 0;
			for (TFieldIterator<FProperty> It(Struct); It; ++It)
			{
				const FProperty* Prop = *It;
				if (IsSchemaSidecarProperty(Prop) == false)
				{
					continue;
				}

				TSharedRef<FJsonObject> FieldMeta = MakeShared<FJsonObject>();
				FieldMeta->SetStringField(TEXT("displayName"), Prop->GetDisplayNameText().ToString());
				FieldMeta->SetStringField(TEXT("propertyType"), ClassifyPropertyTypeName(Prop));
				FieldMeta->SetNumberField(TEXT("order"), FieldOrder++);

				if (Prop->ArrayDim > 1)
				{
					FieldMeta->SetNumberField(TEXT("arrayDim"), Prop->ArrayDim);
				}

				const FString Category = Prop->GetMetaData(TEXT("Category")).TrimStartAndEnd();
				if (Category.IsEmpty() == false)
				{
					FieldMeta->SetStringField(TEXT("category"), Category);
				}

				const FString ToolTip = CleanToolTip(Prop->GetMetaData(TEXT("ToolTip")));
				if (ToolTip.IsEmpty() == false)
				{
					FieldMeta->SetStringField(TEXT("toolTip"), ToolTip);
				}

				if (Prop->HasMetaData(TEXT("ShowOnlyInnerProperties")))
				{
					FieldMeta->SetBoolField(TEXT("showOnlyInnerProperties"), true);
				}

				const FString EditCondition = Prop->GetMetaData(TEXT("EditCondition")).TrimStartAndEnd();
				if (EditCondition.IsEmpty() == false)
				{
					FieldMeta->SetStringField(TEXT("editCondition"), EditCondition);
					if (Prop->HasMetaData(TEXT("EditConditionHides")))
					{
						FieldMeta->SetBoolField(TEXT("editConditionHides"), true);
					}
				}

				const FString Units = Prop->GetMetaData(TEXT("Units")).TrimStartAndEnd();
				if (Units.IsEmpty() == false)
				{
					FieldMeta->SetStringField(TEXT("units"), Units);
				}

				auto TrySetNumericMeta = [&FieldMeta, Prop](const TCHAR* MetaKey, const TCHAR* JsonKey)
				{
					if (Prop->HasMetaData(MetaKey))
					{
						double ParsedVal = 0.0;
						if (LexTryParseString(ParsedVal, *Prop->GetMetaData(MetaKey)))
						{
							FieldMeta->SetNumberField(JsonKey, ParsedVal);
						}
					}
				};
				TrySetNumericMeta(TEXT("ClampMin"), TEXT("clampMin"));
				TrySetNumericMeta(TEXT("ClampMax"), TEXT("clampMax"));
				TrySetNumericMeta(TEXT("UIMin"), TEXT("uiMin"));
				TrySetNumericMeta(TEXT("UIMax"), TEXT("uiMax"));

				const FString TitleProp = GetMetaOrAlias(Prop, TEXT("FancyMasterTitle"), TEXT("DAEditorMasterTitle"));
				const FString ResolvedTitleProp = TitleProp.IsEmpty() ? Prop->GetMetaData(TEXT("TitleProperty")) : TitleProp;
				if (ResolvedTitleProp.IsEmpty() == false)
				{
					FieldMeta->SetStringField(TEXT("titleProperty"), ResolvedTitleProp);
				}

				const FString FancyTab = GetMetaOrAlias(Prop, TEXT("FancyTab"), TEXT("DAEditorTab"));
				if (FancyTab.IsEmpty() == false)
				{
					FieldMeta->SetStringField(TEXT("fancyTab"), FancyTab);
				}
				if (HasMetaOrAlias(Prop, TEXT("FancyHide"), TEXT("DAEditorHide")))
				{
					FieldMeta->SetBoolField(TEXT("fancyHide"), true);
				}
				if (HasMetaOrAlias(Prop, TEXT("FancyPreview"), TEXT("DAEditorPreview")))
				{
					FieldMeta->SetBoolField(TEXT("fancyPreview"), true);
				}
				if (HasMetaOrAlias(Prop, TEXT("FancyMasterDetail"), TEXT("DAEditorMasterDetail")))
				{
					FieldMeta->SetBoolField(TEXT("fancyMasterDetail"), true);
				}
				if (HasMetaOrAlias(Prop, TEXT("FancyInline"), TEXT("DAEditorInline")))
				{
					FieldMeta->SetBoolField(TEXT("fancyInline"), true);
				}

				if (Prop->HasAnyPropertyFlags(CPF_InstancedReference))
				{
					FieldMeta->SetBoolField(TEXT("isInstanced"), true);
				}
				if (Prop->HasAnyPropertyFlags(CPF_EditConst))
				{
					FieldMeta->SetBoolField(TEXT("isReadOnly"), true);
				}
				if (Prop->HasAnyPropertyFlags(CPF_EditFixedSize))
				{
					FieldMeta->SetBoolField(TEXT("isFixedSize"), true);
				}

				EFancyPreviewResourceKind PreviewKind = EFancyPreviewResourceKind::Texture2D;
				bool bIsSoftPreview = false;
				if (TryClassifyPreviewProperty(Prop, PreviewKind, bIsSoftPreview))
				{
					FieldMeta->SetStringField(TEXT("previewKind"), PreviewKindToString(PreviewKind));
				}
				if (CastField<FSoftObjectProperty>(Prop) != nullptr)
				{
					FieldMeta->SetBoolField(TEXT("isSoftReference"), true);
				}

				if (const FStructProperty* StructProp = CastField<FStructProperty>(Prop))
				{
					RecordStructTypeField(*FieldMeta, TEXT("structType"), StructProp->Struct);
				}
				else if (const FArrayProperty* ArrayProp = CastField<FArrayProperty>(Prop))
				{
					if (ArrayProp->Inner != nullptr)
					{
						FieldMeta->SetStringField(TEXT("innerType"), ClassifyPropertyTypeName(ArrayProp->Inner));
						if (const FStructProperty* InnerStruct = CastField<FStructProperty>(ArrayProp->Inner))
						{
							RecordStructTypeField(*FieldMeta, TEXT("structType"), InnerStruct->Struct);
						}
					}
				}
				else if (const FSetProperty* SetProp = CastField<FSetProperty>(Prop))
				{
					if (SetProp->ElementProp != nullptr)
					{
						FieldMeta->SetStringField(TEXT("innerType"), ClassifyPropertyTypeName(SetProp->ElementProp));
						if (const FStructProperty* ElemStruct = CastField<FStructProperty>(SetProp->ElementProp))
						{
							RecordStructTypeField(*FieldMeta, TEXT("structType"), ElemStruct->Struct);
						}
					}
				}
				else if (const FMapProperty* MapProp = CastField<FMapProperty>(Prop))
				{
					if (MapProp->KeyProp != nullptr)
					{
						FieldMeta->SetStringField(TEXT("keyType"), ClassifyPropertyTypeName(MapProp->KeyProp));
						if (const FStructProperty* KeyStruct = CastField<FStructProperty>(MapProp->KeyProp))
						{
							RecordStructTypeField(*FieldMeta, TEXT("keyStructType"), KeyStruct->Struct);
						}
					}
					if (MapProp->ValueProp != nullptr)
					{
						FieldMeta->SetStringField(TEXT("valueType"), ClassifyPropertyTypeName(MapProp->ValueProp));
						if (const FStructProperty* ValStruct = CastField<FStructProperty>(MapProp->ValueProp))
						{
							RecordStructTypeField(*FieldMeta, TEXT("structType"), ValStruct->Struct);
						}
					}
				}

				FieldsObj->SetObjectField(Prop->GetName(), FieldMeta);
			}

			TypeObj->SetObjectField(TEXT("fields"), FieldsObj);
			TypesJson->SetObjectField(Struct->GetPathName(), TypeObj);
		}

		TSharedRef<FJsonObject> MakeThumbnailEntryJson(
			const FSoftObjectPath& SoftPath,
			EFancyPreviewResourceKind PreviewKind,
			const FFancyThumbnailExtractOptions& ResolvedThumbOpts)
		{
			++ThumbnailReferenceCount;

			TSharedRef<FJsonObject> EntryObj = MakeShared<FJsonObject>();
			const FString PreferredAssetPath = FFancySidecarExporter::ToPreferredAssetPath(SoftPath.ToString());
			EntryObj->SetStringField(TEXT("assetPath"), PreferredAssetPath);
			EntryObj->SetStringField(TEXT("kind"), PreviewKindToString(PreviewKind));

			if (Options.bExtractThumbnails)
			{
				FFancyThumbnailExtractResult ThumbResult;
				bool bWasCacheHit = false;
				ThumbnailExtractor.ExtractForAssetPath(SoftPath, ResolvedThumbOpts, ThumbResult, &bWasCacheHit);
				EntryObj->SetStringField(TEXT("status"), FFancyThumbnailExtractor::StatusToString(ThumbResult.Status));
				if (ThumbResult.RelativeFilePath.IsEmpty() == false)
				{
					EntryObj->SetStringField(TEXT("file"), ThumbResult.RelativeFilePath);
				}
				if (ThumbResult.Width > 0 && ThumbResult.Height > 0)
				{
					EntryObj->SetNumberField(TEXT("width"), ThumbResult.Width);
					EntryObj->SetNumberField(TEXT("height"), ThumbResult.Height);
				}

				// 고유 추출·스킵 통계만 집계한다(캐시 히트는 중복 가산하지 않음).
				if (bWasCacheHit == false)
				{
					if (ThumbResult.Status == EFancyThumbnailExtractStatus::ExtractedFromPackage
						|| ThumbResult.Status == EFancyThumbnailExtractStatus::Rendered)
					{
						++ExtractedThumbnailCount;
					}
					else if (ThumbResult.Status == EFancyThumbnailExtractStatus::SkippedHeadless)
					{
						++SkippedHeadlessThumbnailCount;
					}
				}
			}
			else
			{
				EntryObj->SetStringField(TEXT("status"), FFancyThumbnailExtractor::StatusToString(EFancyThumbnailExtractStatus::NotExtracted));
			}

			return EntryObj;
		}

		void WalkStructInstance(
			const UStruct* Struct,
			const void* ContainerPtr,
			const FString& BasePath,
			int32 InstancedDepth,
			FJsonObject& OutInstancedClasses,
			FJsonObject& OutThumbnails,
			const FFancyThumbnailExtractOptions& ResolvedThumbOpts)
		{
			if (Struct == nullptr || ContainerPtr == nullptr)
			{
				return;
			}
			if (Struct->GetFName() == InstancedStructName)
			{
				return;
			}

			for (TFieldIterator<FProperty> It(Struct); It; ++It)
			{
				const FProperty* Prop = *It;
				if (ShouldWalkInstanceProperty(Prop) == false)
				{
					continue;
				}

				const FString PropPath = FFancySidecarExporter::JoinPath(
					BasePath,
					FFancySidecarExporter::MakeKeySegment(Prop->GetName()));
				const void* ValuePtr = Prop->ContainerPtrToValuePtr<void>(ContainerPtr);

				if (Prop->ArrayDim == 1)
				{
					WalkPropertyValue(Prop, ValuePtr, PropPath, InstancedDepth, OutInstancedClasses, OutThumbnails, ResolvedThumbOpts);
				}
				else
				{
					for (int32 Index = 0; Index < Prop->ArrayDim; ++Index)
					{
						const void* ElemPtr = static_cast<const uint8*>(ValuePtr) + Index * Prop->GetElementSize();
						WalkPropertyValue(
							Prop,
							ElemPtr,
							FFancySidecarExporter::JoinIndexPath(PropPath, Index),
							InstancedDepth,
							OutInstancedClasses,
							OutThumbnails,
							ResolvedThumbOpts);
					}
				}
			}
		}

		void WalkPropertyValue(
			const FProperty* Property,
			const void* ValuePtr,
			const FString& CurrentPath,
			int32 InstancedDepth,
			FJsonObject& OutInstancedClasses,
			FJsonObject& OutThumbnails,
			const FFancyThumbnailExtractOptions& ResolvedThumbOpts)
		{
			if (Property == nullptr || ValuePtr == nullptr || IsUnsupportedWeakOrLazyProperty(Property))
			{
				return;
			}

			// 프리뷰 리소스 참조 수집 (TSoftObjectPtr 강제 로드 금지)
			EFancyPreviewResourceKind PreviewKind = EFancyPreviewResourceKind::Texture2D;
			bool bIsSoftPreview = false;
			if (TryClassifyPreviewProperty(Property, PreviewKind, bIsSoftPreview))
			{
				FSoftObjectPath PreviewPath;
				if (TryReadPreviewSoftPathWithoutLoad(Property, ValuePtr, PreviewPath))
				{
					OutThumbnails.SetObjectField(CurrentPath, MakeThumbnailEntryJson(PreviewPath, PreviewKind, ResolvedThumbOpts));
				}
				return;
			}

			if (const FStructProperty* StructProp = CastField<FStructProperty>(Property))
			{
				if (StructProp->Struct != nullptr && StructProp->Struct->GetFName() != InstancedStructName)
				{
					WalkStructInstance(
						StructProp->Struct,
						ValuePtr,
						CurrentPath,
						InstancedDepth,
						OutInstancedClasses,
						OutThumbnails,
						ResolvedThumbOpts);
				}
				return;
			}

			if (const FArrayProperty* ArrayProp = CastField<FArrayProperty>(Property))
			{
				FScriptArrayHelper Helper(ArrayProp, ValuePtr);
				for (int32 Index = 0; Index < Helper.Num(); ++Index)
				{
					WalkPropertyValue(
						ArrayProp->Inner,
						Helper.GetRawPtr(Index),
						FFancySidecarExporter::JoinIndexPath(CurrentPath, Index),
						InstancedDepth,
						OutInstancedClasses,
						OutThumbnails,
						ResolvedThumbOpts);
				}
				return;
			}

			if (const FSetProperty* SetProp = CastField<FSetProperty>(Property))
			{
				FScriptSetHelper Helper(SetProp, ValuePtr);
				for (int32 Index = 0, Count = 0; Index < Helper.GetMaxIndex(); ++Index)
				{
					if (Helper.IsValidIndex(Index) == false)
					{
						continue;
					}
					WalkPropertyValue(
						SetProp->ElementProp,
						Helper.GetElementPtr(Index),
						FFancySidecarExporter::JoinIndexPath(CurrentPath, Count++),
						InstancedDepth,
						OutInstancedClasses,
						OutThumbnails,
						ResolvedThumbOpts);
				}
				return;
			}

			if (const FMapProperty* MapProp = CastField<FMapProperty>(Property))
			{
				FScriptMapHelper Helper(MapProp, ValuePtr);

				// DataBridgeExportWalker::ExportMap과 동일하게, 모든 키가 문자열 계열이면 객체 키 경로, 아니면 [Index].key / [Index].value 경로 사용.
				TArray<int32> ValidIndices;
				TArray<FString> StringKeys;
				bool bAllStringKeys = true;
				for (int32 Index = 0; Index < Helper.GetMaxIndex(); ++Index)
				{
					if (Helper.IsValidIndex(Index) == false)
					{
						continue;
					}
					ValidIndices.Add(Index);
					FString KeyStr;
					if (TryExtractStringMapKey(MapProp->KeyProp, Helper.GetKeyPtr(Index), KeyStr))
					{
						StringKeys.Add(MoveTemp(KeyStr));
					}
					else
					{
						bAllStringKeys = false;
					}
				}

				for (int32 LogicalIdx = 0; LogicalIdx < ValidIndices.Num(); ++LogicalIdx)
				{
					const int32 SparseIdx = ValidIndices[LogicalIdx];
					if (bAllStringKeys == false)
					{
						const FString KeyPath = FFancySidecarExporter::JoinIndexPath(CurrentPath, LogicalIdx) + TEXT(".key");
						WalkPropertyValue(
							MapProp->KeyProp,
							Helper.GetKeyPtr(SparseIdx),
							KeyPath,
							InstancedDepth,
							OutInstancedClasses,
							OutThumbnails,
							ResolvedThumbOpts);
					}

					const FString ValuePath = bAllStringKeys
						? FFancySidecarExporter::JoinPath(CurrentPath, FFancySidecarExporter::MakeKeySegment(StringKeys[LogicalIdx]))
						: (FFancySidecarExporter::JoinIndexPath(CurrentPath, LogicalIdx) + TEXT(".value"));

					WalkPropertyValue(
						MapProp->ValueProp,
						Helper.GetValuePtr(SparseIdx),
						ValuePath,
						InstancedDepth,
						OutInstancedClasses,
						OutThumbnails,
						ResolvedThumbOpts);
				}
				return;
			}

			if (const FObjectPropertyBase* ObjProp = CastField<FObjectPropertyBase>(Property))
			{
				if (Property->HasAnyPropertyFlags(CPF_InstancedReference)
					&& CastField<FSoftObjectProperty>(Property) == nullptr)
				{
					if (InstancedDepth >= FFancySidecarExporter::MaxInstancedDepth)
					{
						return;
					}
					if (const UObject* SubObj = ObjProp->GetObjectPropertyValue(ValuePtr))
					{
						const UClass* SubClass = SubObj->GetClass();
						OutInstancedClasses.SetStringField(CurrentPath, SubClass->GetPathName());
						CollectTypeSchemaRecursive(SubClass);
						WalkStructInstance(
							SubClass,
							SubObj,
							CurrentPath,
							InstancedDepth + 1,
							OutInstancedClasses,
							OutThumbnails,
							ResolvedThumbOpts);
					}
				}
			}
		}
	};

	TSharedRef<FJsonObject> BuildValidationJson(const UObject* Asset)
	{
		FDataValidationContext ValidationCtx;
		const EDataValidationResult Result = Asset->IsDataValid(ValidationCtx);

		const TCHAR* ResultStr = TEXT("NotValidated");
		if (Result == EDataValidationResult::Valid)
		{
			ResultStr = TEXT("Valid");
		}
		else if (Result == EDataValidationResult::Invalid)
		{
			ResultStr = TEXT("Invalid");
		}

		TArray<TSharedPtr<FJsonValue>> Errors;
		TArray<TSharedPtr<FJsonValue>> Warnings;
		for (const FDataValidationContext::FIssue& Issue : ValidationCtx.GetIssues())
		{
			const FString Msg = (Issue.TokenizedMessage.IsValid() ? Issue.TokenizedMessage->ToText() : Issue.Message).ToString();
			if (Issue.Severity == EMessageSeverity::Error)
			{
				Errors.Add(MakeShared<FJsonValueString>(Msg));
			}
			else if (Issue.Severity == EMessageSeverity::Warning || Issue.Severity == EMessageSeverity::PerformanceWarning)
			{
				Warnings.Add(MakeShared<FJsonValueString>(Msg));
			}
		}

		TSharedRef<FJsonObject> Out = MakeShared<FJsonObject>();
		Out->SetStringField(TEXT("result"), ResultStr);
		Out->SetArrayField(TEXT("errors"), Errors);
		Out->SetArrayField(TEXT("warnings"), Warnings);
		return Out;
	}
}

TSharedPtr<FJsonObject> FFancySidecarExporter::BuildSidecarJson(
	TConstArrayView<const UObject*> Assets,
	const FFancySidecarExportOptions& Options,
	FFancySidecarExportStats* OutStats,
	bool* bOutAllBundleFilesWritten)
{
	const double StartTimeSec = FPlatformTime::Seconds();
	if (bOutAllBundleFilesWritten != nullptr)
	{
		*bOutAllBundleFilesWritten = true;
	}

	FancySidecarExporterPrivate::FSidecarBuildState State(Options);

	FFancyThumbnailExtractOptions ResolvedThumbOpts = Options.ThumbnailOptions;
	if (ResolvedThumbOpts.OutputDirectory.IsEmpty() && Options.OutputDirectory.IsEmpty() == false)
	{
		ResolvedThumbOpts.OutputDirectory = ResolvedThumbOpts.RelativeSubDir.IsEmpty()
			? Options.OutputDirectory
			: (Options.OutputDirectory / ResolvedThumbOpts.RelativeSubDir);
	}

	TArray<TSharedPtr<FJsonValue>> AssetsArr;
	for (const UObject* Asset : Assets)
	{
		if (IsValid(Asset) == false)
		{
			continue;
		}

		const UClass* AssetClass = Asset->GetClass();
		State.CollectTypeSchemaRecursive(AssetClass);

		TSharedRef<FJsonObject> AssetObj = MakeShared<FJsonObject>();
		const FString PreferredPath = ToPreferredAssetPath(Asset->GetPathName());
		AssetObj->SetStringField(TEXT("path"), PreferredPath);
		AssetObj->SetStringField(TEXT("class"), AssetClass->GetPathName());
		AssetObj->SetStringField(TEXT("displayName"), Asset->GetName());

		TSharedRef<FJsonObject> InstancedClassesObj = MakeShared<FJsonObject>();
		TSharedRef<FJsonObject> ThumbnailsObj = MakeShared<FJsonObject>();

		State.WalkStructInstance(
			AssetClass,
			Asset,
			FString(),
			0,
			*InstancedClassesObj,
			*ThumbnailsObj,
			ResolvedThumbOpts);

		AssetObj->SetObjectField(TEXT("instancedClasses"), InstancedClassesObj);
		AssetObj->SetObjectField(TEXT("thumbnails"), ThumbnailsObj);

		if (Options.bExtractThumbnails && Asset->IsAsset())
		{
			FFancyThumbnailExtractResult SelfThumb;
			bool bWasCacheHit = false;
			State.ThumbnailExtractor.ExtractForAssetPath(FSoftObjectPath(Asset), ResolvedThumbOpts, SelfThumb, &bWasCacheHit);
			if (SelfThumb.Status == EFancyThumbnailExtractStatus::ExtractedFromPackage
				|| SelfThumb.Status == EFancyThumbnailExtractStatus::Rendered)
			{
				TSharedRef<FJsonObject> SelfThumbObj = MakeShared<FJsonObject>();
				SelfThumbObj->SetStringField(TEXT("status"), FFancyThumbnailExtractor::StatusToString(SelfThumb.Status));
				if (SelfThumb.RelativeFilePath.IsEmpty() == false)
				{
					SelfThumbObj->SetStringField(TEXT("file"), SelfThumb.RelativeFilePath);
				}
				SelfThumbObj->SetNumberField(TEXT("width"), SelfThumb.Width);
				SelfThumbObj->SetNumberField(TEXT("height"), SelfThumb.Height);
				AssetObj->SetObjectField(TEXT("selfThumbnail"), SelfThumbObj);
				if (bWasCacheHit == false)
				{
					++State.ExtractedThumbnailCount;
				}
			}
		}

		if (Options.bIncludeValidation)
		{
			AssetObj->SetObjectField(TEXT("validation"), FancySidecarExporterPrivate::BuildValidationJson(Asset));
		}

		AssetsArr.Add(MakeShared<FJsonValueObject>(AssetObj));
	}

	TSharedRef<FJsonObject> RootObj = MakeShared<FJsonObject>();
	RootObj->SetStringField(TEXT("format"), FormatVersion);
	RootObj->SetObjectField(TEXT("types"), State.TypesJson);
	RootObj->SetArrayField(TEXT("assets"), AssetsArr);

	if (Options.bIncludeStyleAndThemeFiles && Options.OutputDirectory.IsEmpty() == false)
	{
		TArray<const UClass*> ClassList = State.CollectedClasses.Array();
		ClassList.Sort([](const UClass& A, const UClass& B)
		{
			return A.GetPathName() < B.GetPathName();
		});

		TArray<FString> WrittenBundleFiles;
		const bool bBundleOk = ExportStylesAndThemesToDirectory(
			ClassList,
			Options.OutputDirectory,
			&WrittenBundleFiles,
			Options.bIncludeLocalStyleOverrides);
		if (bOutAllBundleFilesWritten != nullptr)
		{
			*bOutAllBundleFilesWritten = bBundleOk;
		}
		if (bBundleOk == false)
		{
			UE_LOG(LogFancyDetails, Warning, TEXT("[FancyDetailsExport] 일부 스타일/테마 번들 파일 저장에 실패함 | OutDir=%s"), *Options.OutputDirectory);
		}

		TArray<TSharedPtr<FJsonValue>> BundleArr;
		for (const FString& RelFile : WrittenBundleFiles)
		{
			BundleArr.Add(MakeShared<FJsonValueString>(RelFile));
		}
		RootObj->SetArrayField(TEXT("bundleFiles"), BundleArr);
	}

	const double ElapsedMs = (FPlatformTime::Seconds() - StartTimeSec) * 1000.0;
	if (OutStats != nullptr)
	{
		OutStats->ExportedAssetCount = AssetsArr.Num();
		OutStats->UniqueTypeCount = State.VisitedTypes.Num();
		OutStats->ExtractedThumbnailCount = State.ExtractedThumbnailCount;
		OutStats->SkippedHeadlessThumbnailCount = State.SkippedHeadlessThumbnailCount;
		OutStats->ThumbnailReferenceCount = State.ThumbnailReferenceCount;
		OutStats->ElapsedMilliseconds = ElapsedMs;
	}

	return RootObj;
}

bool FFancySidecarExporter::ExportAssetsToFile(
	TConstArrayView<const UObject*> Assets,
	const FString& OutputFilePath,
	const FFancySidecarExportOptions& Options,
	FFancySidecarExportStats* OutStats)
{
	if (OutputFilePath.IsEmpty())
	{
		return false;
	}

	const double TotalStartSec = FPlatformTime::Seconds();
	const FString FullOutputFilePath = FPaths::ConvertRelativePathToFull(OutputFilePath);

	FFancySidecarExportOptions EffectiveOptions = Options;
	if (EffectiveOptions.OutputDirectory.IsEmpty())
	{
		EffectiveOptions.OutputDirectory = FPaths::GetPath(FullOutputFilePath);
	}

	bool bAllBundleFilesWritten = true;
	TSharedPtr<FJsonObject> RootObj = BuildSidecarJson(Assets, EffectiveOptions, OutStats, &bAllBundleFilesWritten);
	if (RootObj.IsValid() == false)
	{
		return false;
	}

	FString OutputText;
	TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&OutputText);
	if (FJsonSerializer::Serialize(RootObj.ToSharedRef(), Writer) == false)
	{
		return false;
	}

	const FString DirPath = FPaths::GetPath(FullOutputFilePath);
	if (DirPath.IsEmpty() == false)
	{
		IFileManager::Get().MakeDirectory(*DirPath, true);
	}

	const bool bSaved = FFileHelper::SaveStringToFile(OutputText, *FullOutputFilePath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	if (OutStats != nullptr)
	{
		// JSON 직렬화 및 디스크 저장까지 포함한 실제 총 소요 시간을 기록한다.
		OutStats->ElapsedMilliseconds = (FPlatformTime::Seconds() - TotalStartSec) * 1000.0;
	}
	return bSaved && bAllBundleFilesWritten;
}

bool FFancySidecarExporter::ExportStylesAndThemesToDirectory(
	TConstArrayView<const UClass*> Classes,
	const FString& OutputDirectory,
	TArray<FString>* OutWrittenFiles,
	bool bIncludeLocalStyleOverrides)
{
	if (OutputDirectory.IsEmpty())
	{
		return false;
	}

	const FString StylesDir = OutputDirectory / TEXT("styles");
	const FString ThemesDir = OutputDirectory / TEXT("themes");
	IFileManager::Get().MakeDirectory(*StylesDir, true);
	IFileManager::Get().MakeDirectory(*ThemesDir, true);

	bool bAllSucceeded = true;
	TArray<const UClass*> SortedClasses;
	TSet<const UClass*> SeenClasses;
	for (const UClass* Cls : Classes)
	{
		if (Cls != nullptr && SeenClasses.Contains(Cls) == false)
		{
			SeenClasses.Add(Cls);
			SortedClasses.Add(Cls);
		}
	}
	SortedClasses.Sort([](const UClass& A, const UClass& B)
	{
		return A.GetPathName() < B.GetPathName();
	});

	for (const UClass* Cls : SortedClasses)
	{
		FFancyLayoutModel BaseModel = FFancyPropertyAnalyzer::AnalyzeClass(Cls);
		FFancyLayoutModel MergedModel = BaseModel;
		TArray<FString> UnusedWarnings;
		FFancyStyleSheetSerializer::TryLoadStyleForClass(Cls, BaseModel, MergedModel, UnusedWarnings, bIncludeLocalStyleOverrides);

		const FString StyleJson = FFancyStyleSheetSerializer::ExportToJsonString(MergedModel);
		const FString FileName = Cls->GetName() + TEXT(".fancystyle.json");
		const FString AbsPath = StylesDir / FileName;
		if (FFileHelper::SaveStringToFile(StyleJson, *AbsPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
		{
			if (OutWrittenFiles != nullptr)
			{
				OutWrittenFiles->Add(TEXT("styles/") + FileName);
			}
		}
		else
		{
			bAllSucceeded = false;
		}
	}

	TArray<FFancyThemeData> Themes = FFancyThemeData::GetAvailableThemes();
	Themes.Sort([](const FFancyThemeData& A, const FFancyThemeData& B)
	{
		return A.ThemeName.LexicalLess(B.ThemeName);
	});
	for (const FFancyThemeData& Theme : Themes)
	{
		const FString ThemeJson = Theme.ToJsonString();
		const FString FileName = Theme.ThemeName.ToString() + TEXT(".fancytheme.json");
		const FString AbsPath = ThemesDir / FileName;
		if (FFileHelper::SaveStringToFile(ThemeJson, *AbsPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
		{
			if (OutWrittenFiles != nullptr)
			{
				OutWrittenFiles->Add(TEXT("themes/") + FileName);
			}
		}
		else
		{
			bAllSucceeded = false;
		}
	}

	return bAllSucceeded;
}

FString FFancySidecarExporter::MakeKeySegment(const FString& Key)
{
	const bool bNeedsQuote = Key.Contains(TEXT(".")) || Key.Contains(TEXT("[")) || Key.Contains(TEXT("]"));
	return bNeedsQuote
		? FString::Printf(TEXT("[\"%s\"]"), *Key)
		: (TEXT(".") + Key);
}

FString FFancySidecarExporter::JoinPath(const FString& BasePath, const FString& Segment)
{
	if (BasePath.IsEmpty())
	{
		FString Trimmed = Segment;
		Trimmed.RemoveFromStart(TEXT("."));
		return Trimmed;
	}
	return BasePath + Segment;
}

FString FFancySidecarExporter::JoinIndexPath(const FString& BasePath, int32 Index)
{
	return FString::Printf(TEXT("%s[%d]"), *BasePath, Index);
}

FString FFancySidecarExporter::ToPreferredAssetPath(const FString& ObjectPath)
{
	int32 DotIndex = INDEX_NONE;
	if (ObjectPath.FindChar(TEXT('.'), DotIndex) == false)
	{
		return ObjectPath;
	}

	const FString PackagePart = ObjectPath.Left(DotIndex);
	const FString ObjectPart = ObjectPath.Mid(DotIndex + 1);
	if (ObjectPart.Contains(TEXT(":")) == false && ObjectPart == FPackageName::GetShortName(PackagePart))
	{
		return PackagePart;
	}
	return ObjectPath;
}

FString FFancySidecarExporter::GetDefaultSavedExportDirectory()
{
	return FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("FancyDetailsExports"));
}

FString FFancySidecarExporter::GetDefaultSavedSidecarPath(const UObject* Asset)
{
	if (IsValid(Asset) == false)
	{
		return FString();
	}

	FString PackageName = Asset->GetOutermost()->GetName();
	PackageName.RemoveFromStart(TEXT("/"));
	PackageName.ReplaceInline(TEXT("\\"), TEXT("/"));

	return GetDefaultSavedExportDirectory() / (PackageName + TEXT(".ui.json"));
}

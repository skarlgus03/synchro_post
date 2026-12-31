#include "Panels/SFancyCategoryDetailsPanel.h"

#include "Core/FancyDetailsContext.h"
#include "DetailCategoryBuilder.h"
#include "DetailLayoutBuilder.h"
#include "DetailsViewStyleKey.h"
#include "IDetailCustomization.h"
#include "IDetailsView.h"
#include "Modules/ModuleManager.h"
#include "PropertyEditorModule.h"
#include "Style/FancyUIPrimitives.h"
#include "UObject/UnrealType.h"

namespace SFancyCategoryDetailsPanelPrivate
{
	FString BuildPropertyChainPath(const FPropertyAndParent& PropertyAndParent)
	{
		FString Result;
		for (int32 Index = PropertyAndParent.ParentProperties.Num() - 1; Index >= 0; --Index)
		{
			const FProperty* ParentProp = PropertyAndParent.ParentProperties[Index];
			if (ParentProp == nullptr)
			{
				continue;
			}
			if (Result.IsEmpty() == false)
			{
				Result.AppendChar(TEXT('.'));
			}
			Result.Append(ParentProp->GetName());
		}

		if (Result.IsEmpty() == false)
		{
			Result.AppendChar(TEXT('.'));
		}
		Result.Append(PropertyAndParent.Property.GetName());
		return Result;
	}

	FName GetTopCategory(const FProperty& Property)
	{
		FString CatStr = Property.GetMetaData(TEXT("Category"));
		if (CatStr.IsEmpty())
		{
			return FName(TEXT("Default"));
		}

		FString TopCat;
		if (CatStr.Split(TEXT("|"), &TopCat, nullptr))
		{
			TopCat.TrimStartAndEndInline();
			if (TopCat.IsEmpty() == false)
			{
				return FName(*TopCat);
			}
		}

		CatStr.TrimStartAndEndInline();
		return FName(*CatStr);
	}

	FString GetRawCategory(const FProperty& Property)
	{
		FString CatStr = Property.GetMetaData(TEXT("Category")).TrimStartAndEnd();
		return CatStr.IsEmpty() ? TEXT("Default") : CatStr;
	}

	bool MatchesIncludedCategory(const FProperty& Property, const TSet<FName>& IncludedCategories)
	{
		const FString RawCat = GetRawCategory(Property);
		const FName RawCatName(*RawCat);
		if (IncludedCategories.Contains(RawCatName))
		{
			return true;
		}

		const FName TopCat = GetTopCategory(Property);
		if (IncludedCategories.Contains(TopCat))
		{
			return true;
		}

		// "Skill|Data|Sub"가 "Skill|Data" 탭에 매칭되도록 접두사 검사
		for (const FName Included : IncludedCategories)
		{
			const FString Prefix = Included.ToString() + TEXT("|");
			if (RawCat.StartsWith(Prefix, ESearchCase::IgnoreCase))
			{
				return true;
			}
		}
		return false;
	}

	class FFancyCategoryTintCustomization : public IDetailCustomization
	{
	public:
		FFancyCategoryTintCustomization(
			TWeakPtr<FFancyDetailsContext> InContext,
			TWeakPtr<FFancyUIThemeBrushes> InBrushes)
			: ContextWeak(InContext)
			, BrushesWeak(InBrushes)
		{
		}

		virtual void CustomizeDetails(IDetailLayoutBuilder& DetailBuilder) override
		{
			TSharedPtr<FFancyDetailsContext> PinnedContext = ContextWeak.Pin();
			if (PinnedContext.IsValid() == false)
			{
				return;
			}

			TSharedPtr<FFancyUIThemeBrushes> PinnedBrushes = BrushesWeak.Pin();
			const FLinearColor Tint = PinnedContext->GetTheme().CategoryHeaderTint;
			TArray<FName> CategoryNames;
			DetailBuilder.GetCategoryNames(CategoryNames);
			for (const FName CategoryName : CategoryNames)
			{
				IDetailCategoryBuilder& Category = DetailBuilder.EditCategory(CategoryName);
				Category.SetColor(Tint);

				if (PinnedBrushes.IsValid())
				{
					TArray<TSharedRef<IPropertyHandle>> DefaultProps;
					Category.GetDefaultProperties(DefaultProps, /*bSimpleProperties*/ true, /*bAdvancedProperties*/ true);
					for (const TSharedRef<IPropertyHandle>& PropHandle : DefaultProps)
					{
						if (IDetailPropertyRow* Row = DetailBuilder.EditDefaultProperty(PropHandle))
						{
							FancyUI::ApplyFancyPropertyRowStyle(*Row, PropHandle, PinnedBrushes.ToSharedRef());
						}
					}
				}
			}
		}

	private:
		TWeakPtr<FFancyDetailsContext> ContextWeak;
		TWeakPtr<FFancyUIThemeBrushes> BrushesWeak;
	};
}

SFancyCategoryDetailsPanel::~SFancyCategoryDetailsPanel()
{
	if (Context.IsValid() && ThemeChangedHandle.IsValid())
	{
		Context->OnThemeChangedEvent.Remove(ThemeChangedHandle);
		ThemeChangedHandle.Reset();
	}
}

void SFancyCategoryDetailsPanel::Construct(const FArguments& InArgs)
{
	StandaloneTargetObject = InArgs._TargetObject;
	TabSpec = InArgs._TabSpec;
	Context = InArgs._Context;
	ThemeBrushes = InArgs._ThemeBrushes;
	if (ThemeBrushes.IsValid() == false)
	{
		bOwnsThemeBrushes = true;
		const FFancyThemeData InitialTheme = Context.IsValid() ? Context->GetTheme() : FFancyThemeData::MakeDefaultDark();
		ThemeBrushes = MakeShared<FFancyUIThemeBrushes>(InitialTheme);
	}

	UObject* Target = Context.IsValid() ? Context->GetTargetObject() : StandaloneTargetObject.Get();

	for (const FName Cat : TabSpec.IncludedCategories)
	{
		IncludedCategorySet.Add(Cat);
	}
	for (const FString& Path : TabSpec.ExplicitPropertyPaths)
	{
		ExplicitPropertyPathSet.Add(Path);
	}

	if (Context.IsValid())
	{
		const FFancyLayoutModel& Model = Context->GetLayoutModel();
		for (const FString& HiddenPath : Model.HiddenPropertyPaths)
		{
			ExcludedPropertyPathSet.Add(HiddenPath);
		}
		for (const FFancyContainerSpec& Container : Model.Containers)
		{
			ExcludedPropertyPathSet.Add(Container.PropertyChain.ToPathString());
		}
	}

	FPropertyEditorModule& PropertyEditorModule = FModuleManager::LoadModuleChecked<FPropertyEditorModule>(TEXT("PropertyEditor"));
	FDetailsViewArgs ViewArgs;
	ViewArgs.bUpdatesFromSelection = false;
	ViewArgs.bLockable = false;
	ViewArgs.bAllowSearch = true;
	ViewArgs.bHideSelectionTip = true;
	ViewArgs.NameAreaSettings = FDetailsViewArgs::HideNameArea;

	const bool bUseCard = Context.IsValid() && Context->GetUseCardStyle();
	ViewArgs.StyleKey = MakeShared<FDetailsViewStyleKey>(
		bUseCard ? FDetailsViewStyleKeys::Card() : FDetailsViewStyleKeys::Classic());

	DetailsView = PropertyEditorModule.CreateDetailView(ViewArgs);
	FancyUI::ApplyDetailsViewStyleFilter(DetailsView.ToSharedRef(), Context, bUseCard);
	DetailsView->SetIsPropertyVisibleDelegate(FIsPropertyVisible::CreateSP(this, &SFancyCategoryDetailsPanel::HandleIsPropertyVisible));
	DetailsView->OnFinishedChangingProperties().AddSP(this, &SFancyCategoryDetailsPanel::HandleFinishedChangingProperties);

	if (IsValid(Target))
	{
		if (Context.IsValid())
		{
			LastAppliedTint = Context->GetTheme().CategoryHeaderTint;
			TWeakPtr<FFancyDetailsContext> WeakContext = Context;
			TWeakPtr<FFancyUIThemeBrushes> WeakBrushes = ThemeBrushes;
			DetailsView->RegisterInstancedCustomPropertyLayout(
				Target->GetClass(),
				FOnGetDetailCustomizationInstance::CreateLambda([WeakContext, WeakBrushes]() -> TSharedRef<IDetailCustomization>
				{
					return MakeShared<SFancyCategoryDetailsPanelPrivate::FFancyCategoryTintCustomization>(WeakContext, WeakBrushes);
				}));
		}
		DetailsView->SetObject(Target, /*bForceRefresh*/ true);
	}

	if (Context.IsValid())
	{
		ThemeChangedHandle = Context->OnThemeChangedEvent.AddSP(this, &SFancyCategoryDetailsPanel::HandleThemeChanged);
	}

	ChildSlot
	[
		DetailsView.ToSharedRef()
	];
}

bool SFancyCategoryDetailsPanel::HandleIsPropertyVisible(const FPropertyAndParent& PropertyAndParent) const
{
	const FString FullPath = SFancyCategoryDetailsPanelPrivate::BuildPropertyChainPath(PropertyAndParent);
	if (ExcludedPropertyPathSet.Contains(FullPath))
	{
		return false;
	}

	if (PropertyAndParent.ParentProperties.Num() > 0)
	{
		const FProperty* RootProp = PropertyAndParent.ParentProperties.Last();
		if (RootProp != nullptr && RootProp->HasMetaData(TEXT("ShowOnlyInnerProperties")) == false)
		{
			if (ExplicitPropertyPathSet.Contains(RootProp->GetName()))
			{
				return true;
			}
			if (SFancyCategoryDetailsPanelPrivate::MatchesIncludedCategory(*RootProp, IncludedCategorySet))
			{
				return true;
			}
		}
	}

	if (ExplicitPropertyPathSet.Num() > 0 && ExplicitPropertyPathSet.Contains(FullPath))
	{
		return true;
	}

	if (IncludedCategorySet.Num() > 0)
	{
		return SFancyCategoryDetailsPanelPrivate::MatchesIncludedCategory(PropertyAndParent.Property, IncludedCategorySet);
	}

	return false;
}

void SFancyCategoryDetailsPanel::HandleFinishedChangingProperties(const FPropertyChangedEvent& PropertyChangedEvent)
{
	if (Context.IsValid())
	{
		Context->NotifyTargetEdited();
	}
	OnDataEditedEvent.ExecuteIfBound();
}

void SFancyCategoryDetailsPanel::HandleThemeChanged(const FFancyThemeData& NewTheme)
{
	if (bOwnsThemeBrushes && ThemeBrushes.IsValid())
	{
		ThemeBrushes->UpdateFromTheme(NewTheme);
	}
	if (NewTheme.CategoryHeaderTint.Equals(LastAppliedTint))
	{
		return;
	}
	LastAppliedTint = NewTheme.CategoryHeaderTint;
	if (DetailsView.IsValid())
	{
		DetailsView->ForceRefresh();
	}
}

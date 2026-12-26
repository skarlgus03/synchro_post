#include "Widgets/FancyCategoryDetailsView.h"

#include "ObjectEditorUtils.h"
#include "PropertyEditorDelegates.h"
#include "UObject/UnrealType.h"

#define LOCTEXT_NAMESPACE "FancyDetailsUMG"

namespace FancyCategoryDetailsViewPrivate
{
	bool MatchesCategoryList(const FString& RawCategoryString, const TArray<FName>& CategoryList)
	{
		if (CategoryList.Num() == 0 || RawCategoryString.IsEmpty())
		{
			return false;
		}

		FString TopCategory = RawCategoryString;
		int32 PipeIndex = INDEX_NONE;
		if (RawCategoryString.FindChar(TEXT('|'), PipeIndex))
		{
			TopCategory = RawCategoryString.Left(PipeIndex);
		}

		for (const FName& Entry : CategoryList)
		{
			const FString EntryStr = Entry.ToString();
			if (RawCategoryString.Equals(EntryStr, ESearchCase::IgnoreCase)
				|| TopCategory.Equals(EntryStr, ESearchCase::IgnoreCase))
			{
				return true;
			}
		}

		return false;
	}
}

void UFancyCategoryDetailsView::SetExcludedCategories(const TArray<FName>& NewExcludedCategories)
{
	ExcludedCategories = NewExcludedCategories;
	BuildContentWidget();
}

void UFancyCategoryDetailsView::SetExcludedProperties(const TArray<FName>& NewExcludedProperties)
{
	ExcludedProperties = NewExcludedProperties;
	BuildContentWidget();
}

bool UFancyCategoryDetailsView::IsPropertyExcluded(const FProperty* Property) const
{
	if (Property == nullptr)
	{
		return false;
	}

	if (ExcludedProperties.Contains(Property->GetFName()))
	{
		return true;
	}

	const FString CategoryString = FObjectEditorUtils::GetCategoryFName(Property).ToString();
	return FancyCategoryDetailsViewPrivate::MatchesCategoryList(CategoryString, ExcludedCategories);
}

const FText UFancyCategoryDetailsView::GetPaletteCategory()
{
	return LOCTEXT("FancyDetailsPaletteCategory", "FancyDetails");
}

void UFancyCategoryDetailsView::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	Super::PostEditChangeProperty(PropertyChangedEvent);

	if (IsDesignTime())
	{
		const FName PropName = PropertyChangedEvent.GetPropertyName();
		if (PropName == GET_MEMBER_NAME_CHECKED(UFancyCategoryDetailsView, ExcludedCategories)
			|| PropName == GET_MEMBER_NAME_CHECKED(UFancyCategoryDetailsView, ExcludedProperties))
		{
			BuildContentWidget();
		}
	}
}

bool UFancyCategoryDetailsView::IsRowVisibilityFiltered() const
{
	return Super::IsRowVisibilityFiltered() || ExcludedCategories.Num() > 0 || ExcludedProperties.Num() > 0;
}

bool UFancyCategoryDetailsView::GetIsPropertyVisible(const FPropertyAndParent& PropertyAndParent) const
{
	if (ExcludedProperties.Contains(PropertyAndParent.Property.GetFName()))
	{
		return false;
	}

	const FProperty* TopProperty = PropertyAndParent.ParentProperties.Num() > 0
		? PropertyAndParent.ParentProperties.Last()
		: &PropertyAndParent.Property;
	if (IsPropertyExcluded(TopProperty))
	{
		return false;
	}

	// 허용 목록(CategoriesToShow/PropertiesToShow)이 비어 있으면 제외 목록 외 나머지 전부를 표시한다.
	// Super::GetIsPropertyVisible는 가상 함수 IsRowVisibilityFiltered()==true일 때 허용 목록이 비어도 false를 반환하므로(DetailsView.cpp:200) 여기서 단락 반환한다.
	if (CategoriesToShow.Num() == 0 && PropertiesToShow.Num() == 0)
	{
		return true;
	}

	return Super::GetIsPropertyVisible(PropertyAndParent);
}

bool UFancyCategoryDetailsView::GetIsRowVisible(FName InRowName, FName InParentName) const
{
	if (ExcludedProperties.Contains(InRowName))
	{
		return false;
	}

	if (FancyCategoryDetailsViewPrivate::MatchesCategoryList(InParentName.ToString(), ExcludedCategories))
	{
		return false;
	}

	if (CategoriesToShow.Num() == 0 && PropertiesToShow.Num() == 0)
	{
		return true;
	}

	return Super::GetIsRowVisible(InRowName, InParentName);
}

#undef LOCTEXT_NAMESPACE

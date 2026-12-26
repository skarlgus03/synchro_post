#pragma once

#include "Components/DetailsView.h"
#include "CoreMinimal.h"

#include "FancyCategoryDetailsView.generated.h"

/**
 * 엔진 ScriptableEditorWidgets::UDetailsView를 상속해
 * 지정 카테고리/프로퍼티 제외(나머지 카테고리 자동 표시)를 지원하는 공용 UMG 빌딩블록.
 */
UCLASS(meta = (DisplayName = "Fancy Category Details View"))
class FANCYDETAILSUMG_API UFancyCategoryDetailsView : public UDetailsView
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	UFUNCTION(BlueprintCallable, Category = "FancyDetails|View")
	void SetExcludedCategories(const TArray<FName>& NewExcludedCategories);

	UFUNCTION(BlueprintCallable, Category = "FancyDetails|View")
	void SetExcludedProperties(const TArray<FName>& NewExcludedProperties);

	/** 지정 프로퍼티가 ExcludedCategories / ExcludedProperties 필터에 의해 숨겨져야 하는지 검사한다. */
	bool IsPropertyExcluded(const FProperty* Property) const;

	virtual const FText GetPaletteCategory() override;
	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;

protected:
	virtual bool IsRowVisibilityFiltered() const override;
	virtual bool GetIsPropertyVisible(const FPropertyAndParent& PropertyAndParent) const override;
	virtual bool GetIsRowVisible(FName InRowName, FName InParentName) const override;

	// ======================================== PROPERTIES ========================================
public:
	/** 숨길 카테고리 목록. CategoriesToShow가 비어 있으면 이 목록을 제외한 나머지 카테고리가 모두 자동 표시된다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "View")
	TArray<FName> ExcludedCategories;

	/** 숨길 프로퍼티 이름 목록. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "View")
	TArray<FName> ExcludedProperties;
};

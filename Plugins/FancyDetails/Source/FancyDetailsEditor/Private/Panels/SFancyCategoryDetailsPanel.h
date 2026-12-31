#pragma once

#include "CoreMinimal.h"
#include "Core/FancyLayoutModel.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"

class FFancyDetailsContext;
class IDetailsView;
struct FFancyThemeData;
struct FFancyUIThemeBrushes;
struct FPropertyAndParent;

/**
 * 특정 카테고리 탭(또는 FancyTab 커스텀 프로퍼티 그룹)만 필터링해서 보여주는 네이티브 IDetailsView 패널.
 */
class SFancyCategoryDetailsPanel : public SCompoundWidget
{
	// ========================================== EVENTS ==========================================
public:
	FSimpleDelegate OnDataEditedEvent;

	// ========================================= FUNCTIONS ========================================
public:
	SLATE_BEGIN_ARGS(SFancyCategoryDetailsPanel)
		: _TargetObject(nullptr)
	{}
		SLATE_ARGUMENT(UObject*, TargetObject)
		SLATE_ARGUMENT(FFancyCategoryTabSpec, TabSpec)
		SLATE_ARGUMENT(TSharedPtr<FFancyDetailsContext>, Context)
		SLATE_ARGUMENT(TSharedPtr<FFancyUIThemeBrushes>, ThemeBrushes)
	SLATE_END_ARGS()

	virtual ~SFancyCategoryDetailsPanel() override;

	void Construct(const FArguments& InArgs);

	const FFancyCategoryTabSpec& GetTabSpec() const { return TabSpec; }

private:
	bool HandleIsPropertyVisible(const FPropertyAndParent& PropertyAndParent) const;
	void HandleFinishedChangingProperties(const FPropertyChangedEvent& PropertyChangedEvent);
	void HandleThemeChanged(const FFancyThemeData& NewTheme);

	// ======================================== PROPERTIES ========================================
private:
	TWeakObjectPtr<UObject> StandaloneTargetObject;
	FFancyCategoryTabSpec TabSpec;
	TSharedPtr<FFancyDetailsContext> Context;
	TSharedPtr<FFancyUIThemeBrushes> ThemeBrushes;
	bool bOwnsThemeBrushes = false;
	TSharedPtr<IDetailsView> DetailsView;

	TSet<FName> IncludedCategorySet;
	TSet<FString> ExplicitPropertyPathSet;
	TSet<FString> ExcludedPropertyPathSet;

	FDelegateHandle ThemeChangedHandle;
	FLinearColor LastAppliedTint = FLinearColor::Transparent;
};

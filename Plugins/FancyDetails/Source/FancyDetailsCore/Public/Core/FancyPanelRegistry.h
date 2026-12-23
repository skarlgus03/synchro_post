#pragma once

#include "CoreMinimal.h"

class FFancyDetailsContext;
class SWidget;

struct FANCYDETAILSCORE_API FFancyPanelBuildArgs
{
	TSharedPtr<FFancyDetailsContext> Context;
	FName PanelType = NAME_None;
	int32 ItemIndex = INDEX_NONE;
};

DECLARE_DELEGATE_RetVal_OneParam(TSharedPtr<SWidget>, FOnCreateFancyPanel, const FFancyPanelBuildArgs&);

/**
 * 패널 타입 이름("CategoryDetails", "MasterDetail", 향후 "Preview2D", "Preview3D", "UMGSlot")을
 * 위젯 생성 팩토리와 매핑하는 레지스트리.
 * 외부 플러그인 툴바 확장은 UToolMenus("FancyDetails.Toolbar") + UFancyDetailsToolMenuContext 경로를 사용한다.
 */
class FANCYDETAILSCORE_API FFancyPanelRegistry
{
	// ========================================= FUNCTIONS ========================================
public:
	static FFancyPanelRegistry& Get();

	void RegisterPanelFactory(FName PanelType, FOnCreateFancyPanel Factory);
	void UnregisterPanelFactory(FName PanelType);
	bool HasPanelFactory(FName PanelType) const;

	TSharedPtr<SWidget> CreatePanel(const FFancyPanelBuildArgs& Args) const;

	// ======================================== PROPERTIES ========================================
private:
	TMap<FName, FOnCreateFancyPanel> FactoriesByType;
};

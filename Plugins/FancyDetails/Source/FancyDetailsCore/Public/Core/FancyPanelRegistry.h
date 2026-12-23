#pragma once

#include "CoreMinimal.h"
#include "Features/IModularFeature.h"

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
 * 외부 플러그인(예: FancyDetailsDataBridge)이 본체를 수정하지 않고
 * 툴바·패널을 꽂을 수 있는 IModularFeature 확장 인터페이스.
 */
class FANCYDETAILSCORE_API IFancyDetailsExtension : public IModularFeature
{
public:
	static FName GetModularFeatureName()
	{
		static const FName FeatureName(TEXT("FancyDetails.Extension"));
		return FeatureName;
	}

	virtual ~IFancyDetailsExtension() = default;
	virtual FName GetExtensionName() const = 0;
};

/**
 * 패널 타입 이름("CategoryDetails", "MasterDetail", 향후 "Preview2D", "Preview3D", "UMGSlot")을
 * 위젯 생성 팩토리와 매핑하는 레지스트리.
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

#pragma once

#include "CoreMinimal.h"
#include "ToolMenuContext.h"

#include "FancyDetailsToolMenuContext.generated.h"

class FFancyDetailsContext;

/**
 * UToolMenus("FancyDetails.Toolbar")에 창별 컨텍스트를 전달하기 위한 메뉴 컨텍스트 UObject.
 * 외부 플러그인(예: FancyDetailsDataBridge)이 InSection.FindContext<UFancyDetailsToolMenuContext>()로
 * 현재 창의 FFancyDetailsContext 약참조를 받아 툴바 버튼·다이얼로그를 본체 수정 없이 꽂을 수 있다.
 */
UCLASS()
class FANCYDETAILSEDITOR_API UFancyDetailsToolMenuContext : public UToolMenuContextBase
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	TSharedPtr<FFancyDetailsContext> GetContext() const
	{
		return ContextWeak.Pin();
	}

	// ======================================== PROPERTIES ========================================
public:
	TWeakPtr<FFancyDetailsContext> ContextWeak;
	TFunction<void()> OnToggleBrowser;
	TFunction<bool()> IsBrowserToggleVisible;
	TFunction<void()> OnTogglePreview;
	TFunction<bool()> IsPreviewToggleVisible;
	TFunction<bool()> IsPreviewVisible;
	TFunction<void()> OnRevalidateRequested;
	TFunction<void()> OnSaveStyleRequested;
	TFunction<void()> OnToggleFullOverride;
	TFunction<bool()> IsFullOverrideAvailable;
	TFunction<bool()> IsFullOverrideActive;
};

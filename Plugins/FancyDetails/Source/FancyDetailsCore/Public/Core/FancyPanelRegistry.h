#pragma once

#include "CoreMinimal.h"
#include "Core/FancyLayoutModel.h"
#include "UObject/TopLevelAssetPath.h"

class FFancyDetailsContext;
class SWidget;
class UClass;

/**
 * Slate 모듈 비의존 프리뷰 패널 공통 제어 인터페이스.
 * FancyDetailsEditor가 FancyDetailsPreview3D / FancyDetailsUMG 구체 타입을 참조하지 않고
 * 단방향 모듈 경계(Core ← Editor / Preview3D / UMG)를 유지한 채 프리뷰 표시·갱신을 통합 제어한다.
 */
class FANCYDETAILSCORE_API IFancyPreviewPanelControl
{
public:
	virtual ~IFancyPreviewPanelControl() = default;

	virtual void RefreshItems() = 0;
	virtual void SetPanelShown(bool bDoShow) = 0;
	virtual bool IsPanelShown() const = 0;
	virtual int32 GetPreviewItemCount() const = 0;
	virtual bool HasPreviewItems() const = 0;
	virtual bool HasPrimaryPreviewItem() const = 0;
	virtual FSimpleMulticastDelegate& OnPreviewItemsUpdated() = 0;
};

struct FANCYDETAILSCORE_API FFancyPanelBuildArgs
{
	TSharedPtr<FFancyDetailsContext> Context;
	FName PanelType = NAME_None;
	int32 ItemIndex = INDEX_NONE;

	/** UMGSlot / UMGExtraTab / UMGFullCustom 팩토리에 전달할 선택적 위젯 클래스 경로. */
	FString WidgetClassPath;

	/** Preview2D / Preview3D / UMGSlot 팩토리가 생성한 패널의 제어 핸들을 돌려받기 위한 선택적 출력 포인터. */
	TSharedPtr<IFancyPreviewPanelControl>* OutPreviewControl = nullptr;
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
	const FOnCreateFancyPanel* FindPanelFactory(FName PanelType) const;

	TSharedPtr<SWidget> CreatePanel(const FFancyPanelBuildArgs& Args) const;

	/** 특정 UClass에 대한 C++ UMG UI 오버라이드 경로를 등록한다. */
	void RegisterClassUIOverride(const UClass* TargetClass, const FFancyClassUIOverrideSpec& OverrideSpec);
	void UnregisterClassUIOverride(const UClass* TargetClass);
	/** TargetClass 자신에 직접 등록된 오버라이드만 정확히 조회한다(부모 상속 미포함). */
	bool FindExactClassUIOverride(const UClass* TargetClass, FFancyClassUIOverrideSpec& OutOverrideSpec) const;
	/** TargetClass의 SuperClass 계층을 조상→자식 순으로 병합해 UI 오버라이드를 조회한다(자식 우선). */
	bool FindClassUIOverride(const UClass* TargetClass, FFancyClassUIOverrideSpec& OutOverrideSpec) const;

	// ======================================== PROPERTIES ========================================
private:
	TMap<FName, FOnCreateFancyPanel> FactoriesByType;
	TMap<FTopLevelAssetPath, FFancyClassUIOverrideSpec> UIOverridesByClassPath;
};

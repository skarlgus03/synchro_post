#pragma once

#include "CoreMinimal.h"
#include "Core/FancyLayoutModel.h"
#include "Modules/ModuleInterface.h"
#include "Templates/SubclassOf.h"

class UClass;
class UUserWidget;

/**
 * FancyDetails UMG UI Override 모듈.
 * FancyDetailsCore만 단방향으로 참조하며, FFancyPanelRegistry에
 * "UMGSlot", "UMGExtraTab", "UMGFullCustom" 팩토리를 등록한다.
 */
class FANCYDETAILSUMG_API FFancyDetailsUMGModule : public IModuleInterface
{
	// ========================================= FUNCTIONS ========================================
public:
	virtual void StartupModule() override;
	virtual void ShutdownModule() override;

	static FFancyDetailsUMGModule& Get();
	static bool IsAvailable();

	/** 특정 UClass에 Preview Slot Override UMG 위젯을 등록한다(IFancyPreviewWidget 구현 필수). */
	void RegisterPreviewWidgetOverride(const UClass* TargetClass, TSubclassOf<UUserWidget> WidgetClass);

	/** 특정 UClass에 Extra Tab Override UMG 위젯을 등록한다. */
	void RegisterExtraTabOverride(const UClass* TargetClass, FName TabName, const FText& DisplayName, TSubclassOf<UUserWidget> WidgetClass);

	/** 특정 UClass에 Full Custom Override UMG 위젯을 등록한다. */
	void RegisterFullOverrideWidget(const UClass* TargetClass, TSubclassOf<UUserWidget> WidgetClass);

	/** 특정 UClass에 등록된 C++ UMG 오버라이드를 해제한다. */
	void UnregisterClassUIOverride(const UClass* TargetClass);
};

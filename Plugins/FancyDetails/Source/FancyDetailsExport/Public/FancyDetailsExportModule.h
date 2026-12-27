#pragma once

#include "CoreMinimal.h"
#include "Modules/ModuleManager.h"

class FObjectPostSaveContext;
class IConsoleObject;
class UPackage;

class FANCYDETAILSEXPORT_API FFancyDetailsExportModule : public IModuleInterface
{
	// ========================================= FUNCTIONS ========================================
public:
	virtual void StartupModule() override;
	virtual void ShutdownModule() override;

	static FFancyDetailsExportModule& Get();
	static bool IsAvailable();

	/**
	 * 패키지 저장 훅이 로컬 자동 사이드카 Export를 실행해도 되는지 판별한다.
	 * Cooking / ProceduralSave / AutoSave / 비콘텐츠 패키지 / CVar 비활성 시 false.
	 */
	static bool ShouldAutoExportOnPackageSave(const UPackage* Package, const FObjectPostSaveContext& SaveContext, bool bAllowDuringAutomationTest = false);

private:
	void HandlePackageSaved(const FString& PackageFileName, UPackage* Package, FObjectPostSaveContext SaveContext);
	void RegisterConsoleCommands();
	void UnregisterConsoleCommands();
	void HandleExportSidecarCommand(const TArray<FString>& Args);

	// ======================================== PROPERTIES ========================================
private:
	FDelegateHandle PackageSavedHandle;
	TArray<IConsoleObject*> RegisteredConsoleCommands;
};

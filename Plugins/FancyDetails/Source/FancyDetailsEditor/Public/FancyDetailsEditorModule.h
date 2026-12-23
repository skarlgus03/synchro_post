#pragma once

#include "CoreMinimal.h"
#include "Modules/ModuleManager.h"

class IConsoleObject;
class SDockTab;
class UObject;

class FANCYDETAILSEDITOR_API FFancyDetailsEditorModule : public IModuleInterface
{
	// ========================================= FUNCTIONS ========================================
public:
	virtual void StartupModule() override;
	virtual void ShutdownModule() override;

	static FFancyDetailsEditorModule& Get();
	static bool IsAvailable();

	/** 대상 UObject(또는 Data-Only Blueprint)를 비침투 독립 Nomad 탭으로 연다. 이미 열려 있으면 포커스한다. */
	TSharedPtr<SDockTab> OpenDetails(UObject* TargetObject);

private:
	void RegisterMenus();
	void RegisterConsoleCommands();
	void UnregisterConsoleCommands();
	void HandleOpenCommand(const TArray<FString>& Args);
	void CleanupClosedTabs();

	// ======================================== PROPERTIES ========================================
private:
	TMap<TWeakObjectPtr<UObject>, TWeakPtr<SDockTab>> OpenTabsByObject;
	TArray<IConsoleObject*> RegisteredConsoleCommands;
};

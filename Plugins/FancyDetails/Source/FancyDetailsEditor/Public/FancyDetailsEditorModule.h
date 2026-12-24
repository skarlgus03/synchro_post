#pragma once

#include "CoreMinimal.h"
#include "Modules/ModuleManager.h"

class FFancyDetailsContext;
class FFancyStyleHotReloadWatcher;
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

	/** FancyDetails 창 상단 UToolMenus 툴바 이름 ("FancyDetails.Toolbar"). 외부 플러그인 확장 지점. */
	static const FName ToolbarMenuName;

	/** 대상 UObject(또는 Data-Only Blueprint)를 비침투 독립 Nomad 탭으로 연다. 이미 열려 있으면 포커스한다. */
	TSharedPtr<SDockTab> OpenDetails(UObject* TargetObject);

	/** UToolMenus가 사용 가능할 때 "FancyDetails.Toolbar" 메뉴 등록을 보장한다. */
	void EnsureToolbarMenuRegistered();

	/** .fancystyle.json / .fancytheme.json 실시간 감시자를 반환한다. */
	TSharedPtr<FFancyStyleHotReloadWatcher> GetHotReloadWatcher() const { return HotReloadWatcher; }

private:
	void RegisterMenus();
	void RegisterToolbarMenu();
	void RegisterConsoleCommands();
	void UnregisterConsoleCommands();
	void HandleOpenCommand(const TArray<FString>& Args);
	void CleanupClosedTabs();
	void HandleTabTargetChanged(TWeakPtr<SDockTab> TabWeak, TWeakPtr<FFancyDetailsContext> ContextWeak);

	// ======================================== PROPERTIES ========================================
private:
	struct FOpenTabEntry
	{
		TWeakPtr<SDockTab> Tab;
		TWeakPtr<FFancyDetailsContext> Context;
	};

	TArray<FOpenTabEntry> OpenTabs;
	TArray<IConsoleObject*> RegisteredConsoleCommands;
	TSharedPtr<FFancyStyleHotReloadWatcher> HotReloadWatcher;
};

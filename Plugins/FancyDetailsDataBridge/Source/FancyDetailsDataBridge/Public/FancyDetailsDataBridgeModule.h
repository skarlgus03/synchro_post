#pragma once

#include "CoreMinimal.h"
#include "Modules/ModuleManager.h"

class FFancyDetailsContext;
class SFancyDataBridgeDiffWindow;
class SWindow;

FANCYDETAILSDATABRIDGE_API DECLARE_LOG_CATEGORY_EXTERN(LogFancyDetailsDataBridge, Log, All);

class FANCYDETAILSDATABRIDGE_API FFancyDetailsDataBridgeModule : public IModuleInterface
{
	// ========================================= FUNCTIONS ========================================
public:
	virtual void StartupModule() override;
	virtual void ShutdownModule() override;

	static FFancyDetailsDataBridgeModule& Get();
	static bool IsAvailable();

	/**
	 * 현재 컨텍스트의 대상을 DataBridge Export 할 수 있는지 검사한다.
	 * BP CDO 어댑터 활성 상태나 비에셋 객체는 DataBridge 제약에 맞춰 비활성화한다.
	 */
	static bool CanExportContext(const FFancyDetailsContext* Context, FText* OutDisabledReason = nullptr);

	/** 현재 컨텍스트의 대상 클래스를 DataBridge Describe 할 수 있는지 검사한다. */
	static bool CanDescribeContext(const FFancyDetailsContext* Context);

	/** 지정 컨텍스트의 대상 에셋을 Saved/DataBridge/에 databridge/1 + *.ui.json으로 내보낸다. */
	static bool ExportContextAsset(const FFancyDetailsContext* Context, FString* OutExportJsonPath = nullptr, FString* OutSidecarPath = nullptr);

	/** 지정 컨텍스트의 대상 클래스를 Saved/DataBridge/Describe_<Class>.json으로 내보낸다. */
	static bool DescribeContextClass(const FFancyDetailsContext* Context, FString* OutDescribeJsonPath = nullptr);

	/** Dry-Run Diff 리뷰 창을 연다. 이미 열려 있으면 포커스하고 초기 경로가 주어지면 반영한다. */
	TSharedPtr<SWindow> OpenDryRunWindow(const FString& InitialFilePath = FString());

	/** UToolMenus("FancyDetails.Toolbar")에 브릿지 버튼 확장을 등록한다. */
	void RegisterToolbarExtensions();

	const FString& GetLastExportedFilePath() const { return LastExportedFilePath; }
	void SetLastExportedFilePath(const FString& InFilePath) { LastExportedFilePath = InFilePath; }

	// ======================================== PROPERTIES ========================================
private:
	TWeakPtr<SWindow> OpenDryRunWindowWeak;
	TWeakPtr<SFancyDataBridgeDiffWindow> OpenDryRunWidgetWeak;
	FString LastExportedFilePath;
	bool bToolbarRegistered = false;
};

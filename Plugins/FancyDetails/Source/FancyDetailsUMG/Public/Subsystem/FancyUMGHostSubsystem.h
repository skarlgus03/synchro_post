#pragma once

#include "CoreMinimal.h"
#include "EditorSubsystem.h"
#include "Templates/SubclassOf.h"
#include "UnrealEdMisc.h"

#include "FancyUMGHostSubsystem.generated.h"

class SFancyUMGHostPanel;
class UBlueprintGeneratedClass;
class UClass;
class UUserWidget;
class UWorld;
enum class EMapChangeType : uint8;
enum class EModuleChangeReason;

/**
 * FancyDetailsUMG 위젯 호스팅의 GC 보호 및 에디터 월드 생명주기(맵 전환 · PIE · WBP 언로드)를 총괄하는 서브시스템.
 * - UPROPERTY(Transient) HostedWidgets 강참조로 GC 수거를 차단한다.
 * - 일반 UUserWidget의 WidgetTree 내 모든 UWidget·UPanelSlot까지 재귀 RF_Transient 마킹해 레벨 Dirty를 방지한다.
 * - TearDownWorld / OnWorldCleanup / MapChange 시 Rename(nullptr, GetTransientPackage(), REN_DoNotDirty)로
 *   World GC Leak을 차단하고, 새 맵 로드 시 활성 호스트 위젯을 자동 재생성한다.
 */
UCLASS()
class FANCYDETAILSUMG_API UFancyUMGHostSubsystem : public UEditorSubsystem
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	static UFancyUMGHostSubsystem* Get();

	/**
	 * 에디터 월드에서 IFancyPreviewWidget 계약을 만족하는 UUserWidget을 생성하고
	 * 전체 RF_Transient 재귀 마킹 + UPROPERTY 강참조 등록까지 수행한다.
	 */
	UUserWidget* CreateHostedWidget(TSubclassOf<UUserWidget> WidgetClass, FString& OutRejectReason);

	/**
	 * 호스팅 중인 위젯의 Slate 자원을 해제하고 Outer를 GetTransientPackage()로 분리한 뒤 강참조에서 제거한다.
	 */
	void ReleaseHostedWidget(UUserWidget* Widget);

	/**
	 * 루트 UUserWidget, WidgetTree, 트리 내 모든 UWidget·UPanelSlot, 중첩 UUserWidget에
	 * 재귀적으로 RF_Transient를 마킹한다(레벨 Dirty 차단).
	 */
	static void MarkWidgetTreeTransientRecursive(UUserWidget* RootWidget);

	/**
	 * 클래스 경로(/Script/..., /Game/..._C) 또는 Blueprint 에셋 경로(UWidgetBlueprint / UEditorUtilityWidgetBlueprint)를
	 * 해석하고 IFancyPreviewWidget 호스팅 계약 위반 여부를 검증한다.
	 */
	static UClass* ResolvePreviewWidgetClassFromPath(const FString& ClassOrAssetPath, FString& OutRejectReason);

	/** 현재 안전하게 위젯을 생성할 수 있는 에디터 월드를 반환한다(PIE PlayWorld는 절대 반환하지 않는다). */
	static UWorld* GetSafeEditorWorld();

	void RegisterHostPanel(TSharedRef<SFancyUMGHostPanel> HostPanel);
	void UnregisterHostPanel(const SFancyUMGHostPanel* HostPanel);

	int32 GetHostedWidgetCount() const { return HostedWidgets.Num(); }
	bool GetIsInPIE() const { return bIsInPIE; }

	/** PIE 진입/종료 상태 전환 처리(FEditorDelegates::PreBeginPIE / EndPIE 및 자동화 테스트 공용). */
	void NotifyPIEStateChanged(bool bIsStartingPIE);

private:
	void TryBindLevelEditorMapChanged();
	void UnbindLevelEditorMapChanged();
	void CompactHostPanels();

	void HandleLevelEditorMapChanged(UWorld* World, EMapChangeType MapChangeType);
	void HandleWorldCleanup(UWorld* World, bool bSessionEnded, bool bCleanupResources);
	void HandleEditorMapChange(uint32 MapChangeFlags);
	void HandlePreBeginPIE(bool bIsSimulating);
	void HandleEndPIE(bool bIsSimulating);
	void HandleBlueprintGeneratedClassUnloaded(UBlueprintGeneratedClass* UnloadedBPGC);
	void HandleObjectsReplaced(const TMap<UObject*, UObject*>& ReplacementMap);
	void HandleModulesChanged(FName ModuleName, EModuleChangeReason Reason);

	void NotifyHostsWorldTearingDown(UWorld* World);
	void NotifyHostsWorldReady();

	// ======================================== PROPERTIES ========================================
private:
	/** 에디터 탭에 호스팅 중인 UMG 위젯의 GC 보호 강참조 목록. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UUserWidget>> HostedWidgets;

	TArray<TWeakPtr<SFancyUMGHostPanel>> ActiveHostPanels;

	bool bIsInPIE = false;

	FDelegateHandle LevelEditorMapChangedHandle;
	FDelegateHandle WorldCleanupHandle;
	FDelegateHandle EditorMapChangeHandle;
	FDelegateHandle PreBeginPIEHandle;
	FDelegateHandle EndPIEHandle;
	FDelegateHandle BPGCUnloadedHandle;
	FDelegateHandle ObjectsReplacedHandle;
	FDelegateHandle ModulesChangedHandle;
};

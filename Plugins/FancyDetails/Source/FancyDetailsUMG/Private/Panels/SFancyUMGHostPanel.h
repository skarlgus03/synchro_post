#pragma once

#include "CoreMinimal.h"
#include "Core/FancyPanelRegistry.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"

class FFancyDetailsContext;
class SBox;
class UBlueprint;
class UBlueprintGeneratedClass;
class UClass;
class UUserWidget;
class UWorld;

enum class EFancyUMGHostMode : uint8
{
	PreviewSlot,
	ExtraTab,
	FullCustom,
};

/**
 * IFancyPreviewWidget 계약 위젯을 Slate 창 안에 안전하게 호스팅하는 패널.
 * - PreviewSlot 모드에서는 IFancyPreviewPanelControl을 구현해 2D/3D 프리뷰와 통합 전환된다.
 * - UFancyUMGHostSubsystem과 협력해 GC 보호, RF_Transient 전체 재귀 마킹,
 *   맵 전환 TearDown/재생성, PIE 안전성, WBP 리컴파일 라이브 리로드를 보장한다.
 */
class SFancyUMGHostPanel : public SCompoundWidget, public IFancyPreviewPanelControl
{
	// ========================================= FUNCTIONS ========================================
public:
	SLATE_BEGIN_ARGS(SFancyUMGHostPanel)
		: _HostMode(EFancyUMGHostMode::PreviewSlot)
	{}
		SLATE_ARGUMENT(TSharedPtr<FFancyDetailsContext>, Context)
		SLATE_ARGUMENT(EFancyUMGHostMode, HostMode)
		SLATE_ARGUMENT(FString, FixedWidgetClassPath)
	SLATE_END_ARGS()

	virtual ~SFancyUMGHostPanel() override;

	void Construct(const FArguments& InArgs);

	//~ IFancyPreviewPanelControl interface
	virtual void RefreshItems() override;
	virtual void SetPanelShown(bool bDoShow) override;
	virtual bool IsPanelShown() const override { return bIsPanelShown; }
	virtual int32 GetPreviewItemCount() const override;
	virtual bool HasPreviewItems() const override;
	virtual bool HasPrimaryPreviewItem() const override { return HasPreviewItems(); }
	virtual FSimpleMulticastDelegate& OnPreviewItemsUpdated() override { return PreviewItemsUpdatedEvent; }
	//~ End of IFancyPreviewPanelControl interface

	/** UFancyUMGHostSubsystem이 에디터 월드 정리 시 호출한다. */
	void HandleWorldTearingDown(UWorld* World);

	/** UFancyUMGHostSubsystem이 새 맵 준비 완료 시 호출한다. */
	void HandleWorldReady();

	/** UFancyUMGHostSubsystem이 PIE 진입/종료 시 호출한다. */
	void HandlePIEStateChanged(bool bIsStartingPIE);

	/** UFancyUMGHostSubsystem이 BPGC 언로드 시 호출한다. */
	void HandleBlueprintGeneratedClassUnloaded(UBlueprintGeneratedClass* UnloadedBPGC);

	/** UFancyUMGHostSubsystem이 WBP 리컴파일 Reinstancing 교체 시 호출한다. */
	void HandleObjectsReplaced(const TMap<UObject*, UObject*>& ReplacementMap);

	UUserWidget* GetHostedWidget() const { return HostedWidget.Get(); }
	const FString& GetLastRejectReason() const { return LastRejectReason; }
	int32 GetWidgetCreationCount() const { return WidgetCreationCount; }

private:
	FString ResolveActiveWidgetClassPath() const;
	FName BuildCurrentSubContext() const;

	void EnsureWidgetSynced();
	void RebuildHostedWidget();
	void ReleaseCurrentWidget(bool bDoKeepPendingRebuild);
	void PushDataToWidget(bool bIsDataEditedNotification);
	void ShowWarningPlaceholder(const FString& ReasonText);

	void BindBlueprintCompileDelegate(UClass* WidgetClass);
	void UnbindBlueprintCompileDelegate();

	void HandleTargetChanged(UObject* NewTarget);
	void HandleSelectionChanged(FName ContainerPath, int32 ElementIndex);
	void HandleLayoutChanged();
	void HandleDataEdited();
	void HandleWidgetBlueprintCompiled(UBlueprint* RecompiledBP);

	FSlateColor GetPanelBackgroundColor() const;

	// ======================================== PROPERTIES ========================================
private:
	TSharedPtr<FFancyDetailsContext> Context;
	EFancyUMGHostMode HostMode = EFancyUMGHostMode::PreviewSlot;
	FString FixedWidgetClassPath;

	TSharedPtr<SBox> ContentHost;
	TWeakObjectPtr<UUserWidget> HostedWidget;
	TWeakObjectPtr<UClass> ActiveWidgetClass;
	TWeakObjectPtr<UBlueprint> WatchedBlueprint;
	FString ActiveWidgetClassPath;
	FString LastRejectReason;

	bool bIsPanelShown = false;
	bool bNeedsRebuildAfterWorldChange = false;
	bool bLastHasPreviewItem = false;
	int32 WidgetCreationCount = 0;

	FSimpleMulticastDelegate PreviewItemsUpdatedEvent;

	FDelegateHandle TargetChangedHandle;
	FDelegateHandle SelectionChangedHandle;
	FDelegateHandle LayoutChangedHandle;
	FDelegateHandle DataEditedHandle;
	FDelegateHandle BlueprintCompiledHandle;
};

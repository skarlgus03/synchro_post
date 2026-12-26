#pragma once

#include "Components/Widget.h"
#include "CoreMinimal.h"

#include "FancyAssetListView.generated.h"

class FFancyDetailsContext;
class SBorder;
class SWidget;
class UObject;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnFancyAssetListSelected, UObject*, SelectedAsset);

/**
 * 동일 UClass 에셋 목록을 표시하고 선택 시 이벤트를 발행하는 공용 UMG 빌딩블록.
 * FFancyPanelRegistry("AssetBrowser")를 경유해 기존 SFancyAssetBrowserPanel을 재사용한다.
 */
UCLASS(meta = (DisplayName = "Fancy Asset List View"))
class FANCYDETAILSUMG_API UFancyAssetListView : public UWidget
{
	GENERATED_BODY()

	// ========================================== EVENTS ==========================================
public:
	/** 목록에서 다른 에셋을 선택했을 때 발행된다. */
	UPROPERTY(BlueprintAssignable, Category = "FancyDetails|Events")
	FOnFancyAssetListSelected OnAssetSelectedEvent;

	// ========================================= FUNCTIONS ========================================
public:
	UFUNCTION(BlueprintCallable, Category = "FancyDetails")
	void SetTargetObject(UObject* NewTarget);

	UFUNCTION(BlueprintPure, Category = "FancyDetails")
	UObject* GetTargetObject() const { return TargetObject.Get(); }

	virtual void ReleaseSlateResources(bool bReleaseChildren) override;
	virtual const FText GetPaletteCategory() override;

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;

private:
	void RebuildEmbeddedBrowser();
	void HandleContextTargetChanged(UObject* NewTarget);

	// ======================================== PROPERTIES ========================================
private:
	UPROPERTY(Transient)
	TWeakObjectPtr<UObject> TargetObject;

	TSharedPtr<SBorder> HostBorder;
	TSharedPtr<FFancyDetailsContext> EmbeddedContext;
	TSharedPtr<SWidget> EmbeddedPanel;
	FDelegateHandle TargetChangedHandle;
	bool bIsApplyingExternalTarget = false;
};

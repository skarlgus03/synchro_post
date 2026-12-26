#pragma once

#include "Components/Widget.h"
#include "CoreMinimal.h"

#include "FancyMasterDetailView.generated.h"

class FFancyDetailsContext;
class SBorder;
class SWidget;
class UObject;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnFancyMasterSelectionChanged, FName, ContainerPath, int32, ElementIndex);

/**
 * 대상 UObject의 Array/Map 컨테이너를 Master-Detail 뷰로 자동 임베딩하는 공용 UMG 빌딩블록.
 * FFancyPanelRegistry("MasterDetail")를 경유해 기존 SFancyMasterDetailPanel을 중복 없이 재사용한다.
 */
UCLASS(meta = (DisplayName = "Fancy Master Detail View"))
class FANCYDETAILSUMG_API UFancyMasterDetailView : public UWidget
{
	GENERATED_BODY()

	// ========================================== EVENTS ==========================================
public:
	/** Master 리스트의 선택 항목이 바뀌었을 때 발행된다. */
	UPROPERTY(BlueprintAssignable, Category = "FancyDetails|Events")
	FOnFancyMasterSelectionChanged OnSelectionChangedEvent;

	// ========================================= FUNCTIONS ========================================
public:
	UFUNCTION(BlueprintCallable, Category = "FancyDetails")
	void SetTargetObject(UObject* NewTarget);

	UFUNCTION(BlueprintPure, Category = "FancyDetails")
	UObject* GetTargetObject() const { return TargetObject.Get(); }

	UFUNCTION(BlueprintCallable, Category = "FancyDetails")
	void SetContainerPropertyPath(FName NewContainerPropertyPath);

	virtual void ReleaseSlateResources(bool bReleaseChildren) override;
	virtual const FText GetPaletteCategory() override;

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;

private:
	void RebuildEmbeddedPanel();
	void HandleContextSelectionChanged(FName ContainerPath, int32 ElementIndex);

	// ======================================== PROPERTIES ========================================
public:
	/** 표시할 컨테이너 프로퍼티 체인 경로(예: Entries, Wrapper.Items). 비어 있으면 첫 번째 Master-Detail 컨테이너를 표시한다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FancyDetails")
	FName ContainerPropertyPath = NAME_None;

private:
	UPROPERTY(Transient)
	TWeakObjectPtr<UObject> TargetObject;

	TSharedPtr<SBorder> HostBorder;
	TSharedPtr<FFancyDetailsContext> EmbeddedContext;
	TSharedPtr<SWidget> EmbeddedPanel;
	FDelegateHandle SelectionChangedHandle;
};

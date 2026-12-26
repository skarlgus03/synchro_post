#pragma once

#include "Components/Widget.h"
#include "CoreMinimal.h"

#include "FancyPreviewViewport.generated.h"

class FFancyDetailsContext;
class IFancyPreviewPanelControl;
class SBorder;
class SWidget;
class UObject;

/** UFancyPreviewViewport가 임베딩할 프리뷰 패널 종류. */
UENUM(BlueprintType)
enum class EFancyPreviewViewportMode : uint8
{
	/** 대상에 3D 리소스가 있고 Preview3D 모듈이 있으면 3D를, 아니면 2D를 자동으로 선택한다. */
	Auto UMETA(DisplayName = "Auto"),

	/** 2D 텍스처·머티리얼·브러시 프리뷰 패널을 강제로 사용한다. */
	Preview2D UMETA(DisplayName = "2D Preview"),

	/** 3D 메시·애니메이션·액터·VFX 뷰포트 프리뷰 패널을 강제로 사용한다. */
	Preview3D UMETA(DisplayName = "3D Preview"),
};

/**
 * 대상 UObject의 2D/3D Auto-Preview 패널을 임베딩하는 공용 UMG 빌딩블록.
 * FFancyPanelRegistry("Preview3D" / "Preview2D")를 경유해 단방향 모듈 경계를 유지한다.
 */
UCLASS(meta = (DisplayName = "Fancy Preview Viewport"))
class FANCYDETAILSUMG_API UFancyPreviewViewport : public UWidget
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	UFUNCTION(BlueprintCallable, Category = "FancyDetails")
	void SetTargetObject(UObject* NewTarget);

	UFUNCTION(BlueprintPure, Category = "FancyDetails")
	UObject* GetTargetObject() const { return TargetObject.Get(); }

	UFUNCTION(BlueprintCallable, Category = "FancyDetails")
	void SetPreviewMode(EFancyPreviewViewportMode NewMode);

	virtual void ReleaseSlateResources(bool bReleaseChildren) override;
	virtual const FText GetPaletteCategory() override;

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;

private:
	void RebuildEmbeddedPreview();
	FName ResolvePanelTypeToCreate() const;

	// ======================================== PROPERTIES ========================================
public:
	/** 임베딩할 프리뷰 패널 모드. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FancyDetails")
	EFancyPreviewViewportMode PreviewMode = EFancyPreviewViewportMode::Auto;

private:
	UPROPERTY(Transient)
	TWeakObjectPtr<UObject> TargetObject;

	TSharedPtr<SBorder> HostBorder;
	TSharedPtr<FFancyDetailsContext> EmbeddedContext;
	TSharedPtr<SWidget> EmbeddedPanel;
	TSharedPtr<IFancyPreviewPanelControl> PreviewControl;
};

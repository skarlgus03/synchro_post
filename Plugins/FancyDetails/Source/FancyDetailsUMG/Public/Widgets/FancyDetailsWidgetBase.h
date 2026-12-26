#pragma once

#include "Blueprint/UserWidget.h"
#include "CoreMinimal.h"
#include "Interfaces/FancyPreviewWidget.h"

#include "FancyDetailsWidgetBase.generated.h"

class FFancyDetailsContext;
class UObject;

/**
 * FancyDetails Preview Slot / Extra Tab / Full Custom 오버라이드용 공용 UMG 베이스 위젯.
 * IFancyPreviewWidget 계약을 기본 구현하며, 대상 객체·Master-Detail 선택 상태·데이터 편집 알림을 BP에 전달한다.
 */
UCLASS(Abstract, Blueprintable, BlueprintType)
class FANCYDETAILSUMG_API UFancyDetailsWidgetBase : public UUserWidget, public IFancyPreviewWidget
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	/** FancyDetails 호스트가 창 컨텍스트를 연결한다(C++ 전용). */
	void BindFancyContext(TSharedPtr<FFancyDetailsContext> InContext);

	/** 연결된 창 컨텍스트를 반환한다(없으면 nullptr). */
	TSharedPtr<FFancyDetailsContext> GetFancyContext() const { return FancyContextWeak.Pin(); }

	/** 대상 객체 데이터가 편집·Undo·CallInEditor 등으로 바뀌었을 때 호스트가 호출한다. */
	void NotifyTargetDataEdited(UObject* InTargetObject);

	UFUNCTION(BlueprintPure, Category = "FancyDetails")
	UObject* GetTargetObject() const { return TargetObject.Get(); }

	/** 논리적 대표 객체(Data-Only BP 어댑터 활성 시 원본 UBlueprint, 아니면 TargetObject). 빌딩블록 위젯에 전달할 때 사용한다. */
	UFUNCTION(BlueprintPure, Category = "FancyDetails")
	UObject* GetDisplayObject() const;

	UFUNCTION(BlueprintPure, Category = "FancyDetails")
	FName GetCurrentSubContext() const { return CurrentSubContext; }

	UFUNCTION(BlueprintPure, Category = "FancyDetails")
	FName GetSelectedContainerPath() const { return SelectedContainerPath; }

	UFUNCTION(BlueprintPure, Category = "FancyDetails")
	int32 GetSelectedElementIndex() const { return SelectedElementIndex; }

	/** 하위 빌딩블록 위젯이나 커스텀 편집 로직에서 원본 대상 편집 완료를 알린다(BP CDO Dirty 및 검증 동기화). */
	UFUNCTION(BlueprintCallable, Category = "FancyDetails")
	void NotifyTargetEdited();

	//~ IFancyPreviewWidget interface
	virtual void SetPreviewData_Implementation(UObject* InTargetObject, FName InSubContext) override;
	//~ End of IFancyPreviewWidget interface

protected:
	/** 대상 객체나 Master-Detail 선택 컨텍스트가 갱신되었을 때 블루프린트에서 UI를 다시 그린다. */
	UFUNCTION(BlueprintImplementableEvent, Category = "FancyDetails", meta = (DisplayName = "On Target Object Changed"))
	void BP_OnTargetObjectChanged(UObject* InTargetObject, FName InSubContext);

	/** 대상 객체의 프로퍼티가 수정되거나 Undo/Redo 되었을 때 블루프린트에서 표시를 갱신한다. */
	UFUNCTION(BlueprintImplementableEvent, Category = "FancyDetails", meta = (DisplayName = "On Target Data Edited"))
	void BP_OnTargetDataEdited(UObject* InTargetObject);

	// ======================================== PROPERTIES ========================================
private:
	TWeakPtr<FFancyDetailsContext> FancyContextWeak;

	UPROPERTY(Transient)
	TWeakObjectPtr<UObject> TargetObject;

	UPROPERTY(Transient)
	FName CurrentSubContext = NAME_None;

	UPROPERTY(Transient)
	FName SelectedContainerPath = NAME_None;

	UPROPERTY(Transient)
	int32 SelectedElementIndex = INDEX_NONE;
};

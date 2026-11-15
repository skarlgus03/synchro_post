
#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "NodeSelectionWidget.generated.h"

class UHorizontalBox;
class UNodeButtonWidget;


UCLASS()
class SYNCHROPOST_API UNodeSelectionWidget : public UUserWidget
{
	GENERATED_BODY()
	
public:
	UFUNCTION(BlueprintCallable, Category = "Node Selection")
	void RefreshNodeButtons();

protected:

	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UHorizontalBox> NodeButtonContainer;

	UPROPERTY(EditDefaultsOnly, Category = "Node Selection")
	TSubclassOf<UNodeButtonWidget> NodeButtonWidgetClass;

	// (선택) 투표 상태 안내. BP에 없으면 무시됨
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<class UTextBlock> WaitingText;

	UFUNCTION()
	void HandleNodeSelected(int32 NodeIndex);

private:

	// 버튼은 그대로 두고 잠금 안내만 상태에 맞춤
	void RefreshVoteState();

	UFUNCTION()
	void HandlePlayerProgressChanged();
};

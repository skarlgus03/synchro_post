#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "RunEndWidget.generated.h"

class UTextBlock;

/**
 * 런 종료 창. 지금은 결과(클리어/패배) 글자만. 로비가 생기면 돌아가기 버튼이 들어간다.
 */
UCLASS()
class SYNCHROPOST_API URunEndWidget : public UUserWidget
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	// 런 결과로 글자를 맞춘다. HUD가 창을 열 때 부른다
	void RefreshAll();

	// ======================================== PROPERTIES ========================================
protected:
	UPROPERTY(BlueprintReadOnly, meta = (BindWidget))
	TObjectPtr<UTextBlock> TextBlock_Result;
};

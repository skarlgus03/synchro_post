#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"

#include "FancyPreviewWidget.generated.h"

class UObject;

UINTERFACE(MinimalAPI, Blueprintable, BlueprintType)
class UFancyPreviewWidget : public UInterface
{
	GENERATED_BODY()
};

/**
 * FancyDetails 에디터 UMG 호스팅 계약 인터페이스.
 * 에디터 월드에는 PlayerController·GameInstance·게임플레이 서브시스템이 없으므로,
 * 런타임 게임 WBP가 실수로 꽂혀 크래시하지 않도록 이 인터페이스를 구현한 표시 전용 위젯만 호스팅을 허용한다.
 */
class FANCYDETAILSUMG_API IFancyPreviewWidget
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	/**
	 * 편집 대상 객체와 현재 Master-Detail 선택 컨텍스트를 위젯에 주입한다.
	 * SubContext는 루트 선택 시 NAME_None, Master-Detail 항목 선택 시 "ContainerPath[Index]" 형식이다.
	 */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "FancyDetails|Preview")
	void SetPreviewData(UObject* TargetObject, FName SubContext);
};

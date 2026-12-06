// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "PlayerMarkerWidget.generated.h"

class UImage;
class UTextBlock;
class ASPPlayerState;

/**
 * 플레이어 표시 (색 동그라미 + 번호). 파티 패널, 투표 현황 등에서 누구인가를 나타냄
 * 나중에 프로필 사진을 쓰면 이 위젯 안에서만 바꿈
 */
UCLASS()
class SYNCHROPOST_API UPlayerMarkerWidget : public UUserWidget
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	void SetPlayer(const ASPPlayerState* PlayerState);

	const ASPPlayerState* GetPlayer() const { return Player.Get();}

	// 발표 룰렛: 강조(커짐) / 확정
	void SetRevealHighlight(bool bHighlighted, bool bFinal);

protected:
	// 추가 꾸밈용. 값이 바뀔 때만 불린다
	UFUNCTION(BlueprintImplementableEvent, Category = "Player Marker")
	void BP_OnPlayerSet(FLinearColor Color, int32 DisplayNumber);

	// BP에서 Render Transform Scale 애니메이션으로 키우고 줄인다
	UFUNCTION(BlueprintImplementableEvent, Category = "Player Marker")
	void BP_OnRevealHighlight(bool bHighlighted, bool bFinal);

	// ======================================== PROPERTIES ========================================
protected:
	// 플레이어 색으로 칠할 이미지 (동그라미)
	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UImage> Image_Color;

	// "1P"
	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> TextBlock_Number;

private:
	TWeakObjectPtr<const ASPPlayerState> Player;
	int32 ShowNumber = INDEX_NONE;
};

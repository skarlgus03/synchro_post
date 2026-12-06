#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Types/SPGameFlowStructure.h"
#include "PlayerStatusRow.generated.h"

class UTextBlock;
class UPlayerMarkerWidget;
class ASPPlayerState;

/**
 * 파티 패널의 플레이어 한 줄: 이름 + 지금 하는 일 + 핑. 받은 값을 보여주기만 한다 (구독 없음).
 */
UCLASS()
class SYNCHROPOST_API UPlayerStatusRow : public UUserWidget
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	void SetPlayer(const ASPPlayerState& PlayerState, EPlayerActivity Activity, bool bIsLocalPlayer);

protected:
	// 색·아이콘. 값이 바뀔 때만 불린다
	UFUNCTION(BlueprintImplementableEvent, Category = "Player Status")
	void BP_OnActivitySet(EPlayerActivity Activity);

	// 내 줄 강조. 값이 바뀔 때만 불린다
	UFUNCTION(BlueprintImplementableEvent, Category = "Player Status")
	void BP_OnLocalPlayerSet(bool bIsLocalPlayer);

	// ======================================== PROPERTIES ========================================
protected:
	UPROPERTY(BlueprintReadOnly, meta = (BindWidget))
	TObjectPtr<UTextBlock> TextBlock_PlayerName;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> TextBlock_Status;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> TextBlock_Ping;

	// 플레이어 색 표시
	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UPlayerMarkerWidget> PlayerMarker_Player;

private:
	// 줄은 순서대로 재사용되고 핑 때문에 매초 갱신된다 → 바뀐 것만 BP에 알리기 위한 직전 값
	bool bHasShown = false;
	EPlayerActivity ShownActivity = EPlayerActivity::None;
	bool bShownIsLocal = false;
};

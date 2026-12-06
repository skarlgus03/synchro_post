#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Types/SPGameFlowStructure.h"
#include "PartyStatusPanel.generated.h"

class UPanelWidget;
class UPlayerStatusRow;

/**
 * 화면 왼쪽 파티 목록. 단계와 무관하게 항상 보인다.
 * 진행 이벤트가 오면 상태에서 전부 다시 계산하고, 핑만은 이벤트가 없어 주기적으로 다시 그린다.
 */
UCLASS()
class SYNCHROPOST_API UPartyStatusPanel : public UUserWidget
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

private:
	// 모든 플레이어 줄을 다시 그린다. 델리게이트로 호출
	void RefreshAll();

	// 델리게이트 용

	UFUNCTION()
	void HandlePlayerProgressChanged();

	UFUNCTION()
	void HandleRunPhaseChanged(ERunPhase NewPhase);

	// ======================================== PROPERTIES ========================================
protected:
	// 줄을 담는 상자 (VerticalBox 등)
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UPanelWidget> Panel_PlayerList;

	UPROPERTY(EditDefaultsOnly, Category = "Party")
	TSubclassOf<UPlayerStatusRow> PlayerRowClass;

	// 핑 재계산 주기
	UPROPERTY(EditDefaultsOnly, Category = "Party", meta = (ClampMin = "0.2"))
	float PingRefreshInterval = 1.f;

private:
	// 핑은 알림이 없어서 타이머로 함
	FTimerHandle PingTimerHandle;
};

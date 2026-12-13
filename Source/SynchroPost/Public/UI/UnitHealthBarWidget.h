#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "GameplayTagContainer.h"
#include "UnitHealthBarWidget.generated.h"

class UProgressBar;
class UTextBlock;
class UPanelWidget;
class UDamageNumberWidget;

UCLASS()
class SYNCHROPOST_API UUnitHealthBarWidget : public UUserWidget
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	void InitializeHealthBar(int32 InitialHealth, int32 InMaxHealth);
	// 체력바를 새로운 체력으로 애니메이션
	void AnimateToHealth(int32 NewHealth);

	// 최대 체력만 바꾼다. 서버의 현재 체력 조정(UStatComponent::RefreshAllStats)과 같은 규칙으로
	// 보이는 체력에 차이를 더하고 0~새 최대값으로 자른다 → 체력 복제 순서와 상관없이 서버 값과 맞는다
	void ApplyMaxHealthChange(int32 NewMaxHealth);
	// 데미지 숫자를 표시
	void ShowDamageNumber(int32 Amount, bool bIsCritical, const FGameplayTagContainer& TypeTags);

	bool IsAtFullHealth() const { return MaxHealth > 0 && TargetHealth >= MaxHealth; }

	// 게이지가 향하는 체력 (애니메이션 중이어도 도착할 값)
	int32 GetTargetHealth() const { return FMath::RoundToInt(TargetHealth); }

protected:
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	// ======================================== PROPERTIES ========================================
protected:
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UProgressBar> ProgressBar_Health;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UPanelWidget> Panel_DamageNumbers;

	UPROPERTY(EditDefaultsOnly, Category = "Damage Number")
	TSubclassOf<UDamageNumberWidget> DamageNumberWidgetClass;

	UPROPERTY(EditDefaultsOnly, Category = "Health Bar")
	float InterpSpeed = 5.f;

	UPROPERTY(EditDefaultsOnly, Category = "Damage Number")
	float RandomOffsetRangeX = 15.0f;

	int32 MaxHealth = 1;
	float DisplayedHealth = 0.f;
	float TargetHealth = 0.f;
};

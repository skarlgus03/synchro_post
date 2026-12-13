
#include "UI/UnitHealthBarWidget.h"
#include "UI/DamageNumberWidget.h"
#include "Components/ProgressBar.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"

void UUnitHealthBarWidget::InitializeHealthBar(int32 InitialHealth, int32 InMaxHealth)
{
	MaxHealth = FMath::Max(InMaxHealth, 1);
	DisplayedHealth = static_cast<float>(InitialHealth);
	TargetHealth = DisplayedHealth;

	if (ProgressBar_Health)
	{
		ProgressBar_Health->SetPercent(DisplayedHealth / MaxHealth);
	}
}

void UUnitHealthBarWidget::AnimateToHealth(int32 NewHealth)
{
	TargetHealth = static_cast<float>(NewHealth);
}

void UUnitHealthBarWidget::ApplyMaxHealthChange(int32 NewMaxHealth)
{
	const int32 ClampedMaxHealth = FMath::Max(NewMaxHealth, 1);
	const float HealthDelta = static_cast<float>(ClampedMaxHealth - MaxHealth);
	MaxHealth = ClampedMaxHealth;

	DisplayedHealth = FMath::Clamp(DisplayedHealth + HealthDelta, 0.f, static_cast<float>(MaxHealth));
	TargetHealth = FMath::Clamp(TargetHealth + HealthDelta, 0.f, static_cast<float>(MaxHealth));

	if (ProgressBar_Health)
	{
		ProgressBar_Health->SetPercent(DisplayedHealth / MaxHealth);
	}
}

void UUnitHealthBarWidget::ShowDamageNumber(int32 Amount, bool bIsCritical, const FGameplayTagContainer& TypeTags)
{
	if (DamageNumberWidgetClass == nullptr || Panel_DamageNumbers == nullptr)
	{
		return;
	}

	UDamageNumberWidget* NewNumber = CreateWidget<UDamageNumberWidget>(this, DamageNumberWidgetClass);
	if (NewNumber == nullptr)
	{
		return;
	}

	NewNumber->SetupDamageNumber(Amount, bIsCritical, TypeTags);

	if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(Panel_DamageNumbers->AddChild(NewNumber)))
	{
		const float RandomOffsetX = FMath::RandRange(-RandomOffsetRangeX, RandomOffsetRangeX);
		CanvasSlot->SetPosition(FVector2D(RandomOffsetX, 0.f));
		CanvasSlot->SetAutoSize(true);
	}
}

void UUnitHealthBarWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	if (FMath::IsNearlyEqual(DisplayedHealth, TargetHealth) == false && ProgressBar_Health)
	{
		DisplayedHealth = FMath::FInterpTo(DisplayedHealth, TargetHealth, InDeltaTime, InterpSpeed);
		ProgressBar_Health->SetPercent(DisplayedHealth / MaxHealth);
	}
}

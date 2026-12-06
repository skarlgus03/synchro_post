#include "UI/DeployWidget.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Components/PanelWidget.h"
#include "GameFramework/GameStateBase.h"
#include "Framework/RunProgressComponent.h"
#include "Framework/SPPlayerController.h"
#include "Framework/SPPlayerState.h"



void UDeployWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	if (Button_Ready)
	{
		Button_Ready->OnClicked.AddDynamic(this, &UDeployWidget::HandleReadyClicked);
	}
}

void UDeployWidget::NativeConstruct()
{
	Super::NativeConstruct();

	// HUD틀이 살아 있는 동안 듣는다. (숨겨져도)
	if (URunProgressComponent* RunProgress = URunProgressComponent::Get(this))
	{
		RunProgress->OnPlayerProgressChangedEvent.AddUniqueDynamic(this, &UDeployWidget::HandlePlayerProgressChanged);
		RunProgress->OnLocalDeployReadyChangedEvent.AddUniqueDynamic(this, &UDeployWidget::HandleLocalDeployReadyChanged);
	}
	RefreshAll();	// 열리는 순간 항상 정확하게 시작
}

void UDeployWidget::NativeDestruct()
{
	if (URunProgressComponent* RunProgress = URunProgressComponent::Get(this))
	{
		RunProgress->OnPlayerProgressChangedEvent.RemoveDynamic(this, &UDeployWidget::HandlePlayerProgressChanged);
		RunProgress->OnLocalDeployReadyChangedEvent.RemoveDynamic(this, &UDeployWidget::HandleLocalDeployReadyChanged);
	}
	Super::NativeDestruct();
}

void UDeployWidget::HandlePlayerProgressChanged()
{
	RefreshAll();
}

void UDeployWidget::HandleLocalDeployReadyChanged(bool bCanReady)
{
	RefreshAll();
}

bool UDeployWidget::IsLocalPlayerReady() const
{
	const URunProgressComponent* RunProgress = URunProgressComponent::Get(this);
	const APlayerController* PC = GetOwningPlayer();
	return RunProgress && PC && RunProgress->IsPlayerReady(PC->GetPlayerState<ASPPlayerState>());
}

void UDeployWidget::RefreshAll()
{
	const URunProgressComponent* RunProgress = URunProgressComponent::Get(this);
	if (RunProgress == nullptr)
	{
		return;
	}

	// ── 버튼 ──────────────────────────────────────────
	const bool bCanReady = RunProgress->CanLocalPlayerReady();
	const bool bReady = IsLocalPlayerReady();

	if (Button_Ready)
	{
		Button_Ready->SetIsEnabled(bCanReady);
	}
	if (TextBlock_Ready)
	{
		TextBlock_Ready->SetText(bCanReady == false
			? NSLOCTEXT("Deploy", "Loading", "불러오는 중…")
			: (bReady ? NSLOCTEXT("Deploy", "Cancel", "준비 취소") : NSLOCTEXT("Deploy", "Ready", "준비")));
	}
}

void UDeployWidget::HandleReadyClicked()
{
	const URunProgressComponent* RunProgress = URunProgressComponent::Get(this);
	ASPPlayerController* PC = Cast<ASPPlayerController>(GetOwningPlayer());
	if (RunProgress && PC)
	{
		// 토글: 준비돼 있으면 취소, 아니면 준비
		PC->Server_SetReady(RunProgress->GetStageLoadSerial(), IsLocalPlayerReady() == false);
	}
}
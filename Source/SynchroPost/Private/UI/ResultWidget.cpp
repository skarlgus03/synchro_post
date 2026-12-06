#include "UI/ResultWidget.h"

#include "Components/Button.h"
#include "Framework/RunProgressComponent.h"
#include "Framework/SPPlayerController.h"
#include "Framework/SPPlayerState.h"

void UResultWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	if (Button_Confirm)
	{
		Button_Confirm->OnClicked.AddDynamic(this, &UResultWidget::HandleConfirmClicked);
	}
}

void UResultWidget::NativeConstruct()
{
	Super::NativeConstruct();
	if (URunProgressComponent* RunProgress = URunProgressComponent::Get(this))
	{
		RunProgress->OnPlayerProgressChangedEvent.AddUniqueDynamic(this, &UResultWidget::HandlePlayerProgressChanged);
	}
	RefreshAll();
}

void UResultWidget::NativeDestruct()
{
	if (URunProgressComponent* RunProgress = URunProgressComponent::Get(this))
	{
		RunProgress->OnPlayerProgressChangedEvent.RemoveDynamic(this, &UResultWidget::HandlePlayerProgressChanged);
	}
	Super::NativeDestruct();
}

void UResultWidget::HandlePlayerProgressChanged()
{
	RefreshAll();
}

void UResultWidget::RefreshAll()
{
	const URunProgressComponent* RunProgress = URunProgressComponent::Get(this);
	if (RunProgress == nullptr)
	{
		return;
	}

	const APlayerController* PC = GetOwningPlayer();
	const ASPPlayerState* MyPS = PC ? PC->GetPlayerState<ASPPlayerState>() : nullptr;

	if (Button_Confirm)
	{
		// 이미 확인했으면 잠금 (창은 PC가 투표 창으로 바꿔준다)
		Button_Confirm->SetIsEnabled(RunProgress->IsRewardDone(MyPS) == false);
	}

}

void UResultWidget::HandleConfirmClicked()
{
	const URunProgressComponent* RunProgress = URunProgressComponent::Get(this);
	ASPPlayerController* PC = Cast<ASPPlayerController>(GetOwningPlayer());
	if (RunProgress && PC)
	{
		PC->Server_FinishReward(RunProgress->GetStageLoadSerial());
	}
	// 연타 방지. 서버가 완료를 복제하면 창이 바뀐다
	if (Button_Confirm)
	{
		Button_Confirm->SetIsEnabled(false);
	}
}
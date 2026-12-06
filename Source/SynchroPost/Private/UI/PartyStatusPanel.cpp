#include "UI/PartyStatusPanel.h"
#include "UI/PlayerStatusRow.h"
#include "Components/PanelWidget.h"
#include "GameFramework/GameStateBase.h"
#include "Framework/RunProgressComponent.h"
#include "Framework/SPPlayerState.h"
#include "TimerManager.h"

void UPartyStatusPanel::NativeConstruct()
{
	Super::NativeConstruct();

	if (URunProgressComponent* RunProgress = URunProgressComponent::Get(this))
	{
		RunProgress->OnPlayerProgressChangedEvent.AddUniqueDynamic(this, &UPartyStatusPanel::HandlePlayerProgressChanged);
		RunProgress->OnRunPhaseChangedEvent.AddUniqueDynamic(this, &UPartyStatusPanel::HandleRunPhaseChanged);
	}
	if (UWorld* World = GetWorld())
	{
		// 핑은 알림이 없는 값이라 폴링이 맞다
		World->GetTimerManager().SetTimer(PingTimerHandle, this, &UPartyStatusPanel::RefreshAll, PingRefreshInterval, true);
	}
	RefreshAll();
}

void UPartyStatusPanel::NativeDestruct()
{
	if (UWorld* World = GetWorld())
	{
		// 타이머 해제
		World->GetTimerManager().ClearTimer(PingTimerHandle);
	}
	if (URunProgressComponent* RunProgress = URunProgressComponent::Get(this))
	{
		RunProgress->OnPlayerProgressChangedEvent.RemoveDynamic(this, &UPartyStatusPanel::HandlePlayerProgressChanged);
		RunProgress->OnRunPhaseChangedEvent.RemoveDynamic(this, &UPartyStatusPanel::HandleRunPhaseChanged);
	}
	Super::NativeDestruct();
}

void UPartyStatusPanel::HandlePlayerProgressChanged() { RefreshAll(); }
void UPartyStatusPanel::HandleRunPhaseChanged(ERunPhase) { RefreshAll(); }

void UPartyStatusPanel::RefreshAll()
{
	const URunProgressComponent* RunProgress = URunProgressComponent::Get(this);
	const AGameStateBase* GameState = GetWorld() ? GetWorld()->GetGameState() : nullptr;
	if (RunProgress == nullptr || GameState == nullptr || Panel_PlayerList == nullptr || PlayerRowClass == nullptr)
	{
		return;
	}

	TArray<const ASPPlayerState*> Players;
	for (const APlayerState* PS : GameState->PlayerArray)
	{
		if (const ASPPlayerState* SPPS = Cast<ASPPlayerState>(PS))
		{
			Players.Add(SPPS);
		}
	}
	// PlayerArray 순서는 도착 순이라 기기마다 다를 수 있다. 서버가 매긴 PlayerId로 모두 같은 순서로
	Players.Sort([](const ASPPlayerState& A, const ASPPlayerState& B) { return A.GetPlayerId() < B.GetPlayerId(); });

	while (Panel_PlayerList->GetChildrenCount() < Players.Num())
	{
		Panel_PlayerList->AddChild(CreateWidget<UPlayerStatusRow>(this, PlayerRowClass));
	}
	while (Panel_PlayerList->GetChildrenCount() > Players.Num())
	{
		Panel_PlayerList->RemoveChildAt(Panel_PlayerList->GetChildrenCount() - 1);
	}


	// 로컬 플레이어는 자기 줄을 강조 표시한다
	const APlayerState* LocalPS = GetOwningPlayerState<APlayerState>();
	for (int32 Index = 0; Index < Players.Num(); ++Index)
	{
		if (UPlayerStatusRow* Row = Cast<UPlayerStatusRow>(Panel_PlayerList->GetChildAt(Index)))
		{
			const ASPPlayerState* PS = Players[Index];
			Row->SetPlayer(*PS, RunProgress->GetPlayerActivity(PS), PS == LocalPS);
		}
	}
}
#include "Framework/SPGameMode.h"
#include "Framework/SPPlayerController.h"
#include "Framework/SPPlayerState.h"
#include "Framework/SPGameState.h"
#include "Framework/RunProgressComponent.h"



ASPGameMode::ASPGameMode()
{
	PlayerControllerClass = ASPPlayerController::StaticClass();
	PlayerStateClass = ASPPlayerState::StaticClass();
	GameStateClass = ASPGameState::StaticClass();
}

void ASPGameMode::PostLogin(APlayerController* NewPlayer)
{
	Super::PostLogin(NewPlayer);
	AssignPlayerNumber(NewPlayer ? NewPlayer->GetPlayerState<ASPPlayerState>() : nullptr);
}

void ASPGameMode::AssignPlayerNumber(ASPPlayerState* NewPlayerState) const
{
	if (NewPlayerState == nullptr || GameState == nullptr || NewPlayerState->GetPlayerNumber() != INDEX_NONE)
	{
		return;
	}

	// 현재 접속한 플레이어들의 번호를 수집한다
	TSet<int32> UsedNumbers;
	for (const APlayerState* PS : GameState->PlayerArray)
	{
		const ASPPlayerState* SPPS = Cast<ASPPlayerState>(PS);
		if (SPPS && SPPS != NewPlayerState)
		{
			UsedNumbers.Add(SPPS->GetPlayerNumber());
		}
	}

	// 가장 작은 비어 있는 번호를 찾아서 새 플레이어에게 준다
	int32 Number = 0;
	while (UsedNumbers.Contains(Number))
	{
		++Number;
	}
	NewPlayerState->S_SetPlayerNumber(Number);
}


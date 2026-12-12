#include "Framework/SPGameMode.h"
#include "Framework/SPPlayerController.h"
#include "Framework/SPPlayerState.h"
#include "Framework/SPGameState.h"
#include "Framework/RunProgressComponent.h"
#include "Slot/UnitSlotComponent.h"
#include "SynchroPost.h"



ASPGameMode::ASPGameMode()
{
	PlayerControllerClass = ASPPlayerController::StaticClass();
	PlayerStateClass = ASPPlayerState::StaticClass();
	GameStateClass = ASPGameState::StaticClass();
}

void ASPGameMode::PostLogin(APlayerController* NewPlayer)
{
	// Super(AGameMode::PostLogin)가 FindInactivePlayer로 보관한 PS를 되살린다.
	// 되살린 PS는 CopyProperties로 번호를 갖고 있다 → 번호가 이미 있으면 재접속이다.
	Super::PostLogin(NewPlayer);

	ASPPlayerState* NewPlayerState = NewPlayer ? NewPlayer->GetPlayerState<ASPPlayerState>() : nullptr;
	if (NewPlayerState == nullptr)
	{
		return;
	}

	const bool bIsReconnect = NewPlayerState->GetPlayerNumber() != INDEX_NONE;
	AssignPlayerNumber(NewPlayerState);

	UUnitSlotComponent* UnitSlotComponent = UUnitSlotComponent::Get(this);
	if (UnitSlotComponent == nullptr)
	{
		return;
	}

	if (bIsReconnect)
	{
		UE_LOG(LogSP, Log, TEXT("[Slot] 재접속 복원 | 번호=%d 이름=%s"), NewPlayerState->GetPlayerNumber(), *NewPlayerState->GetPlayerName());
	}
	else
	{
		// 새 사람만 배분을 바꾼다. 재접속을 기다리는 사람의 번호도 넣어서, 그 사람이 돌아올 슬롯을 남긴다
		UE_LOG(LogSP, Log, TEXT("[Slot] 새 플레이어 → 슬롯 재분배 | 번호=%d 이름=%s"), NewPlayerState->GetPlayerNumber(), *NewPlayerState->GetPlayerName());
		UnitSlotComponent->S_AssignHomePlayerNumbers(GetKnownPlayerNumbers());
	}
	SyncSlotOwners();
}

void ASPGameMode::Logout(AController* Exiting)
{
	// Super보다 먼저: 엔진이 이 PS를 복제·보관하기 전, 아직 유효할 때 넘긴다 (AGameMode::Logout → AddInactivePlayer)
	if (const ASPPlayerState* LeavingPlayerState = Exiting ? Cast<ASPPlayerState>(Exiting->PlayerState) : nullptr)
	{
		UE_LOG(LogSP, Log, TEXT("[Slot] 퇴장 → 슬롯을 호스트에게 | 번호=%d 이름=%s"),
			LeavingPlayerState->GetPlayerNumber(), *LeavingPlayerState->GetPlayerName());
		SyncSlotOwners(LeavingPlayerState);
	}

	Super::Logout(Exiting);
}

void ASPGameMode::AssignPlayerNumber(ASPPlayerState* NewPlayerState) const
{
	if (NewPlayerState == nullptr || GameState == nullptr || NewPlayerState->GetPlayerNumber() != INDEX_NONE)
	{
		return;
	}

	// 현재 접속한 플레이어와 재접속을 기다리는 플레이어의 번호를 수집한다
	TSet<int32> UsedNumbers(GetKnownPlayerNumbers());

	// 가장 작은 비어 있는 번호를 찾아서 새 플레이어에게 준다
	int32 Number = 0;
	while (UsedNumbers.Contains(Number))
	{
		++Number;
	}
	NewPlayerState->S_SetPlayerNumber(Number);
}

TArray<int32> ASPGameMode::GetKnownPlayerNumbers() const
{
	TArray<int32> KnownPlayerNumbers;
	if (GameState == nullptr)
	{
		return KnownPlayerNumbers;
	}

	auto AddPlayerNumberOf = [&KnownPlayerNumbers](const APlayerState* PlayerState)
	{
		const ASPPlayerState* SPPlayerState = Cast<ASPPlayerState>(PlayerState);
		if (IsValid(SPPlayerState) && SPPlayerState->GetPlayerNumber() != INDEX_NONE)
		{
			KnownPlayerNumbers.AddUnique(SPPlayerState->GetPlayerNumber());
		}
	};

	for (const APlayerState* PlayerState : GameState->PlayerArray)
	{
		AddPlayerNumberOf(PlayerState);
	}
	// 보관 수명(InactivePlayerStateLifeSpan)이 지나면 엔진이 지우므로 그때부터는 빠진다
	for (const APlayerState* PlayerState : InactivePlayerArray)
	{
		AddPlayerNumberOf(PlayerState);
	}
	return KnownPlayerNumbers;
}

void ASPGameMode::SyncSlotOwners(const APlayerState* LeavingPlayerState) const
{
	UUnitSlotComponent* UnitSlotComponent = UUnitSlotComponent::Get(this);
	if (UnitSlotComponent == nullptr || GameState == nullptr)
	{
		return;
	}

	TMap<int32, APlayerState*> PlayerStateByNumber;
	for (APlayerState* PlayerState : GameState->PlayerArray)
	{
		const ASPPlayerState* SPPlayerState = Cast<ASPPlayerState>(PlayerState);
		if (IsValid(SPPlayerState) && SPPlayerState != LeavingPlayerState && SPPlayerState->GetPlayerNumber() != INDEX_NONE)
		{
			PlayerStateByNumber.Add(SPPlayerState->GetPlayerNumber(), PlayerState);
		}
	}

	APlayerState* HostPlayerState = GetHostPlayerState();
	if (HostPlayerState == LeavingPlayerState)
	{
		HostPlayerState = nullptr;	// 호스트가 나가는 중 = 서버 종료
	}
	UnitSlotComponent->S_SyncSlotOwners(PlayerStateByNumber, HostPlayerState);
}

APlayerState* ASPGameMode::GetHostPlayerState() const
{
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* PC = It->Get();
		if (PC && PC->IsLocalController())
		{
			return PC->PlayerState;
		}
	}
	return nullptr;
}

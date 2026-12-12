#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameMode.h"
#include "SPGameMode.generated.h"

class ASPPlayerState;

UCLASS()
class SYNCHROPOST_API ASPGameMode : public AGameMode
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	ASPGameMode();
	// 재접속(엔진이 보관한 PS를 되살림)이면 그 사람 슬롯만 돌려주고, 새 플레이어면 슬롯을 다시 나눈다.
	virtual void PostLogin(APlayerController* NewPlayer) override;

	// 나가는 사람의 슬롯을 호스트에게 맡긴다. 원래 주인 번호는 남겨서 돌아오면 돌려준다.
	virtual void Logout(AController* Exiting) override;

private:
	// 비어 있는 가장 작은 번호를 준다. 재접속을 기다리는 사람의 번호는 비어 있지 않은 것으로 본다.
	void AssignPlayerNumber(ASPPlayerState* NewPlayerState)const;

	// 접속 중인 사람 + 재접속을 기다리는 사람(InactivePlayerArray)의 번호
	TArray<int32> GetKnownPlayerNumbers() const;

	// 슬롯 담당자를 원래 주인 번호에 맞춘다. LeavingPlayerState는 접속 중으로 치지 않는다 (Logout 시점엔 아직 PlayerArray에 있음)
	void SyncSlotOwners(const APlayerState* LeavingPlayerState = nullptr) const;

	// 리슨 서버 호스트의 PS. 주인이 없는 슬롯을 맡는다
	APlayerState* GetHostPlayerState() const;
};

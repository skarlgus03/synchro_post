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
	virtual void PostLogin(APlayerController* NewPlayer) override;

private:
	// 비어 있는 가장 작은 번호를 준다.
	void AssignPlayerNumber(ASPPlayerState* NewPlayerState)const;
};

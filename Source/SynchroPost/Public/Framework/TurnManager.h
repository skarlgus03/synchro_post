
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Types/SPGameFlowStructure.h"
#include "TurnManager.generated.h"

class AUnit;
class UTurnStateComponent;
class UCombatEventComponent;


DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnCombatEnd, ECombatResult, Result);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnRoundStart, int32, RoundNumber);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnRoundEnd, int32, RoundNumber);

UCLASS()
class SYNCHROPOST_API UTurnManager : public UWorldSubsystem
{
	GENERATED_BODY()

	// ========================================== EVENTS ==========================================
public:
	UPROPERTY(BlueprintAssignable, Category = "Turn")
	FOnRoundStart OnRoundStartEvent;

	UPROPERTY(BlueprintAssignable, Category = "Turn")
	FOnRoundEnd OnRoundEndEvent;

	UPROPERTY(BlueprintAssignable, Category = "Turn")
	FOnCombatEnd OnCombatEndEvent;

	// ========================================= FUNCTIONS ========================================
public:
	UFUNCTION(BlueprintCallable, Category = "Turn")
	void StartCombat(const TArray<AUnit*>& InParticipants);

	UFUNCTION(BlueprintCallable, Category = "Turn")
	void EndCurrentUnitTurn();

	void EndCombat(ECombatResult Result);

	// 플레이어 유닛이 자기 턴의 행동(이동, 스킬)으로 죽었으면 입력을 기다리지 않고 턴을 넘긴다. 행동이 다 끝난 뒤에 부른다
	void S_FinishTurnIfDead(AUnit* Unit);

	// === Getter ===

	AUnit* GetCurrentUnit() const;
	int32 GetCurrentRound() const;
	const TArray<AUnit*>& GetPendingQueue() const;

	// 죽은 유닛도 들어 있다. 전투 중이 아니면 비어 있다
	const TArray<TObjectPtr<AUnit>>& GetParticipants() const { return Participants; }

protected:
	UFUNCTION()
	void HandleUnitRevived(AUnit* Unit);

	UFUNCTION()
	void HandleUnitDied(AUnit* Unit);  

private:
	void BeginRound();
	void EndRound();
	void AdvanceToNextUnit();
	bool IsValidParticipant(AUnit* Unit) const;
	void StartUnitTurn(AUnit* Unit);

	void CheckCombatEndCondition();

	UTurnStateComponent* GetTurnStateComponent() const;

	UCombatEventComponent* GetCombatEventComponent() const;

	void HandleActionFinished();

	// ======================================== PROPERTIES ========================================
protected:
	UPROPERTY()
	TArray<TObjectPtr<AUnit>> Participants;

	UPROPERTY()
	TArray<TObjectPtr<AUnit>> ActedThisRound;

private:
	UPROPERTY()
	bool bCombatActive = false;

	// 행동 중에 사망이 일어나 판정을 미뤄둔 상태
	bool bCombatEndCheckPending = false;

	FDelegateHandle ActionFinishedHandle;
};

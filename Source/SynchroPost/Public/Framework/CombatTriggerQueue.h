#pragma once

#include "CoreMinimal.h"
#include "UObject/ObjectKey.h"

class AUnit;
class USkillActivation_Auto;
class USkillInstance;
struct FCombatIncident;

/**
 * 사건으로 깨어난 자동 발동의 줄. 서버 전용이고 UCombatEventComponent가 가진다.
 * 사건이 나면 줄만 세우고, 하던 일이 끝날 때마다 하나씩 꺼내 실행한다.
 * 여기서는 순서와 횟수만 정한다. 조건·비용·쿨다운은 USkillInstance가 실행 직전에 본다.
 */
class SYNCHROPOST_API FCombatTriggerQueue
{
public:
	// 순서: 당한 쪽 → 일으킨 쪽 → 나머지 참가자. 한 유닛 안에서는 슬롯 순서
	void S_Enqueue(const FCombatIncident& Incident, const TArray<TObjectPtr<AUnit>>& Participants);

	// 맨 앞 하나를 꺼내 실행을 시도한다. 줄이 비어 있었으면 false
	bool S_RunNext();

	// 줄이 다 비었다. 다음 사건부터는 새 연쇄라 같은 상대에게 다시 발동할 수 있다
	void EndChain();

	// 가장 바깥 행동이 끝났다. 행동당 횟수도 다시 센다
	void EndAction();

private:
	struct FPendingTrigger
	{
		TWeakObjectPtr<USkillInstance> Skill;
		TWeakObjectPtr<const USkillActivation_Auto> Activation;
		TSharedRef<const FCombatIncident> Incident;
	};

	// 유닛의 발동 방식 하나 (DA는 여러 유닛이 같이 쓰므로 발동 방식만으로는 구분되지 않는다)
	using FTriggerKey = TPair<TObjectKey<USkillInstance>, TObjectKey<USkillActivation_Auto>>;

	void EnqueueUnit(const AUnit* Unit, const TSharedRef<const FCombatIncident>& Incident);

	TArray<FPendingTrigger> PendingTriggers;

	// 이번 연쇄에서 이미 발동한 (발동 방식, 상대)
	TSet<TPair<FTriggerKey, TObjectKey<AActor>>> FiredInChain;

	TMap<FTriggerKey, int32> UseCountByTrigger;
	int32 TotalUsesInAction = 0;

	// 설정 실수로 끝없이 이어지는 것을 끊는다. 정상 전투에서는 닿지 않는 값
	static constexpr int32 MaxTotalUsesInAction = 64;
};

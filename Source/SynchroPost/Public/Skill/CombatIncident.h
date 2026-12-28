#pragma once

#include "CoreMinimal.h"
#include "Types/SPCombatEventStructure.h"
#include "Types/SPStateStructure.h"
#include "CombatIncident.generated.h"

/** 전투에서 벌어진 일의 종류. 자동 발동이 기다리는 것. */
UENUM(BlueprintType)
enum class ECombatIncidentType : uint8
{
	/** 유닛의 턴이 시작됐다. 당한 쪽 = 턴을 시작한 유닛, 일으킨 쪽은 없다. */
	TurnStart UMETA(DisplayName = "Turn Start"),

	/** 유닛의 턴이 끝난다. 상태의 지속 시간이 줄기 전이다. 당한 쪽 = 턴을 끝내는 유닛, 일으킨 쪽은 없다. */
	TurnEnd UMETA(DisplayName = "Turn End"),

	/** 체력이 줄었다. 방어나 저항으로 0이 된 피해는 제외한다. 장애물이 맞은 것도 포함한다. */
	Damage UMETA(DisplayName = "Damage"),

	/** 체력이 늘었다. 이미 가득 찬 유닛의 회복은 제외한다. */
	Heal UMETA(DisplayName = "Heal"),

	/** 상태가 걸렸다. 지속 시간만 갱신한 것도 포함한다. */
	StateApplied UMETA(DisplayName = "State Applied"),

	/** 상태의 스택이 줄거나 풀렸다. 지속 시간이 끝나 풀린 것도 포함한다. */
	StateRemoved UMETA(DisplayName = "State Removed"),

	/** 유닛이 죽었다. 부서진 장애물은 제외한다. */
	Death UMETA(DisplayName = "Death"),
};

/**
 * 벌어진 일 하나. 본체 하나가 같은 쪽에 같은 종류의 일을 여러 번 했으면 하나로 묶는다 (피해 줄이 둘이어도 반격은 한 번).
 * 연출 큐의 FCombatEvent와 다르다: 서버에서 자동 발동을 고르는 데만 쓰고 복제하지 않는다. 행동 하나 안에서 쓰고 버린다.
 */
struct SYNCHROPOST_API FCombatIncident
{
	ECombatIncidentType Type = ECombatIncidentType::Damage;

	// 없을 수 있다 (턴, 만료된 상태, 주인 없는 함정)
	TWeakObjectPtr<AActor> Instigator;

	// 이 일을 한 본체의 DA (스킬, 상태이상). 턴 사건은 비어 있다
	TWeakObjectPtr<const UObject> SourceAsset;

	TWeakObjectPtr<AActor> Victim;
	FIntPoint VictimCoordinate = FIntPoint::ZeroValue;

	// 이 일로 묶인 결과. 실행한 순서대로. 턴 사건은 비어 있다
	TArray<FEffectRecord> Records;

	// 상태 사건에서 걸리거나 완전히 풀린 상태들. FStateRecord::ChangedStates를 모은 것
	TArray<FStateTagEntry> CollectChangedStates() const;

	// 결과 하나가 피해이면서 사망일 수 있다. 순서 = 결과가 난 순서 (피해 → 사망)
	static TArray<FCombatIncident> CollectFromRecords(const TArray<FEffectRecord>& Records, AActor* Instigator);
};

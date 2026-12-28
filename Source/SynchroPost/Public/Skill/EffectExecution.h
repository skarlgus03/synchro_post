#pragma once

#include "CoreMinimal.h"
#include "Types/SPCombatEventStructure.h"
#include "Types/SPSkillStructure.h"
#include "EffectExecution.generated.h"

struct FCombatIncident;

/** 값이나 조건이 누구를 보는가. */
UENUM(BlueprintType)
enum class ECombatValueOwner : uint8
{
	/** 효과를 일으킨 쪽 (스킬이면 시전자). 없으면 값은 0이다. */
	Instigator UMETA(DisplayName = "Instigator"),

	/** 지금 효과를 받는 대상. */
	Target UMETA(DisplayName = "Target"),
};

/** 나중에 실행되는 효과(상태이상, 설치물)가 건 사람의 스탯을 언제 것으로 읽는가. */
UENUM(BlueprintType)
enum class EInstigatorStatBasis : uint8
{
	/** 건 순간의 스탯. 그 뒤에 건 사람이 강해지거나 죽어도 바뀌지 않는다. */
	Snapshot UMETA(DisplayName = "Snapshot"),

	/** 실행하는 순간의 스탯. 건 사람이 죽었거나 없으면 건 순간의 스탯을 쓴다. */
	Live UMETA(DisplayName = "Live"),
};

/** 앞 Effect의 결과 중 무엇을 세는가. */
UENUM(BlueprintType)
enum class EEffectResultCount : uint8
{
	/** 적용된 결과 전부. */
	All UMETA(DisplayName = "All"),

	/** 치명타로 들어간 체력 변화만. */
	Critical UMETA(DisplayName = "Critical"),

	/** 이 결과로 체력이 0이 된 것만. */
	Kill UMETA(DisplayName = "Kill"),
};

/** 상태를 걸거나 설치물을 놓은 순간의 원인 제공자. 서버에서만 쓰고 복제하지 않는다. */
struct SYNCHROPOST_API FInstigatorSnapshot
{
	// 유닛이 아니면 스탯은 비어 있고 진영은 중립이다
	static FInstigatorSnapshot Capture(const AActor* Instigator);

	TMap<FGameplayTag, int32> Stats;
	int32 Health = 0;
	EFaction Faction = EFaction::Neutral;
};

/**
 * Effect 실행 한 번의 정보. 출처(스킬, 상태이상, 설치물)가 채우고 모든 Effect 줄이 같이 쓴다.
 * 서버에서만 만들고, 한 호출 안에서 쓰고 버린다 (GC가 참조를 모르므로 보관하지 말 것).
 */
struct SYNCHROPOST_API FEffectExecution
{
	// 실행을 일으킨 것 (스킬 인스턴스 등)
	const UObject* Source = nullptr;
	const UObject* SourceAsset = nullptr;

	// 기준 칸. 스킬이면 시전자가 선 칸
	FIntPoint Origin = FIntPoint::ZeroValue;

	// 처치·피해가 누구 것인가. 맵 기믹처럼 없을 수 있다
	AActor* Instigator = nullptr;

	// 나중에 실행되는 출처만 채운다. 바로 실행되는 스킬이면 nullptr이고 항상 지금 값을 읽는다
	const FInstigatorSnapshot* Snapshot = nullptr;
	EInstigatorStatBasis StatBasis = EInstigatorStatBasis::Snapshot;

	// 순회 중에 바뀌면 안 되므로 Effect는 고치지 않는다
	TArray<FAffectedTarget> Targets;

	// 시전하는 순간 참이었던 조건의 이름들. 발동 방식의 이름(Manual 등)이 맨 앞에 들어 있다
	TArray<FName> MetCastConditions;

	// 자동 발동을 일으킨 사건. 직접 쓴 스킬이면 nullptr
	const FCombatIncident* Incident = nullptr;

	// 이 본체를 실행한 상태. 실행을 시작할 때의 복사본이라 도중에 풀려도 읽을 수 있다. 상태이상이 아니면 nullptr
	const FStateTagEntry* SourceState = nullptr;

	// SourceState가 걸린 유닛
	AActor* StateBearer = nullptr;

	// 업그레이드까지 반영된 최종 파라미터
	TMap<FName, int32> Params;

	// Effect 줄이 "기록 이름"으로 남긴 중간값
	TMap<FName, int32> RecordedValues;

	// 실제로 적용된 결과. 실행한 순서대로
	TArray<FEffectRecord> Records;

	int32 ResolveNumber(const FEffectNumber& Number) const { return Number.Resolve(Params, SourceAsset); }

	// 연출에 보낼 내용. 연출 주체와 조준한 칸은 출처마다 달라 출처가 채운다
	FEffectEventPayload MakeEventPayload() const;

	const AActor* GetOwnerActor(ECombatValueOwner Owner, const AActor* Target) const
	{
		return Owner == ECombatValueOwner::Instigator ? Instigator : Target;
	}

	// 스탯과 체력은 액터에서 직접 읽지 않고 이 함수들을 거친다. 원인 제공자의 값이 스냅샷일 수 있다.
	// 유닛이 아니면 0
	int32 GetStat(ECombatValueOwner Owner, const AActor* Target, const FGameplayTag& StatTag) const;

	// 체력을 가질 수 없는 액터는 0
	int32 GetHealth(ECombatValueOwner Owner, const AActor* Target) const;

private:
	bool ReadsSnapshot(ECombatValueOwner Owner) const;
};

/** 결과 기록을 읽는 함수. 서버의 값 부품과 각 기기의 연출이 같이 쓴다. */
namespace EffectRecords
{
	// EffectName이 비어 있으면 모든 줄을 센다
	SYNCHROPOST_API int32 CountResults(const TArray<FEffectRecord>& Records, FName EffectName, EEffectResultCount CountType);
}

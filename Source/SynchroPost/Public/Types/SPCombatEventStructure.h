#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "Types/SynchroPostTypes.h"
#include "StructUtils/InstancedStruct.h"
#include "Types/SPSkillStructure.h"
#include "Types/SPGameFlowStructure.h"
#include "SPCombatEventStructure.generated.h"

class AUnit;
class USkillUpgradeDataAsset;
struct FStateTagEntry;

// 이동 중 한 번에 걸은 구간. 도중에 GridTrigger가 발동하면 거기서 끊긴다
USTRUCT(BlueprintType)
struct FMoveStep
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Combat Event")
	TArray<FIntPoint> Waypoints; // 시작 칸 포함, 끝 칸 포함
};

// Effect 한 줄이 대상 하나에 실제로 한 일. 조건·확률에서 떨어져 적용되지 않았으면 남기지 않는다
USTRUCT(BlueprintType)
struct FEffectRecord
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Combat Event")
	TWeakObjectPtr<AActor> Target;

	UPROPERTY(BlueprintReadOnly, Category = "Combat Event")
	FIntPoint Coordinate = FIntPoint::ZeroValue;

	// 어느 줄의 결과인가 (UCombatEffect::EffectName)
	UPROPERTY(BlueprintReadOnly, Category = "Combat Event")
	FName EffectName;

	// 결과 종류마다 자기 구조체 (FHealthRecord, FStateRecord)
	UPROPERTY(BlueprintReadOnly, Category = "Combat Event")
	FInstancedStruct Data;
};

// 피해·회복. 실제로 바뀐 체력 = 전후 차이, 초과 피해 = ActionData.Amount - 전후 차이
USTRUCT(BlueprintType)
struct FHealthRecord
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Combat Event")
	int32 HealthBefore = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Combat Event")
	int32 HealthAfter = 0;

	// 방어·저항까지 계산한 최종 타격
	UPROPERTY(BlueprintReadOnly, Category = "Combat Event")
	FSPHealthActionData ActionData;
};

// 상태 걸기·제거. 지속 시간만 갱신했으면 전후 스택이 같다
USTRUCT(BlueprintType)
struct FStateRecord
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Combat Event")
	FGameplayTag StateTag;

	UPROPERTY(BlueprintReadOnly, Category = "Combat Event")
	int32 StacksBefore = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Combat Event")
	int32 StacksAfter = 0;

	// 서버 전용 (UPROPERTY가 아니라 복제되지 않는다). 걸었으면 걸리거나 갱신된 상태, 제거했으면 완전히 풀린 상태.
	// 풀린 상태는 유닛에게 더는 없으므로 "풀릴 때" 발동은 이 복사본으로 실행한다
	TSharedPtr<const TArray<FStateTagEntry>> ChangedStates;
};

/*
* 스킬·상태이상·설치물이 한 일. 큐가 출처 DA의 대본으로 재생하고, 대본이 없으면 결과만 바로 보여준다.
* 연출은 여기 있는 것만 읽는다 (연출 시점의 게임 상태는 이미 더 진행됐을 수 있다)
*/
USTRUCT(BlueprintType)
struct FEffectEventPayload
{
	GENERATED_BODY()

	// 스킬 DA, 상태이상 DA 등
	UPROPERTY(BlueprintReadOnly, Category = "Combat Event")
	TObjectPtr<const UObject> SourceAsset;

	// 출처 DA의 몇 번째 본체인가. 스킬은 항상 0, 상태이상은 Triggers의 순서. INDEX_NONE이면 본체 없이 난 일 (상태의 지속 시간이 끝남)
	UPROPERTY(BlueprintReadOnly, Category = "Combat Event")
	int32 BodyIndex = 0;

	// 쓴 순간 이 스킬에 들어가 있던 업그레이드. 스킬이 아니면 비어 있다.
	// 재생할 때 유닛의 지금 목록을 읽으면, 쓰고 바로 장비를 바꿨을 때 다른 모습이 나온다
	UPROPERTY(BlueprintReadOnly, Category = "Combat Event")
	TArray<TObjectPtr<const USkillUpgradeDataAsset>> SkillUpgrades;

	// 모션과 애님 큐를 맡는 유닛. 스킬 = 시전자, 상태이상 = 걸린 유닛, 주인 없는 함정 = 없음
	UPROPERTY(BlueprintReadOnly, Category = "Combat Event")
	TWeakObjectPtr<AUnit> Subject;

	// 피해·처치가 누구 것인가. 없을 수 있다
	UPROPERTY(BlueprintReadOnly, Category = "Combat Event")
	TWeakObjectPtr<AActor> Instigator;

	// 기준 칸. 스킬이면 시전자가 섰던 칸
	UPROPERTY(BlueprintReadOnly, Category = "Combat Event")
	FIntPoint OriginCoordinate = FIntPoint::ZeroValue;

	// false면 조준 없이 발동했다 (AimCoordinate를 읽지 않는다)
	UPROPERTY(BlueprintReadOnly, Category = "Combat Event")
	bool bHasAim = false;

	UPROPERTY(BlueprintReadOnly, Category = "Combat Event")
	FIntPoint AimCoordinate = FIntPoint::ZeroValue;

	// 시전하는 순간 참이었던 조건의 이름들. 발동 방식의 이름(Manual 등)도 들어 있다
	UPROPERTY(BlueprintReadOnly, Category = "Combat Event")
	TArray<FName> MetCastConditions;

	// 맞은 대상 전부. 확률·조건에서 떨어져 기록이 없는 대상에게도 투사체와 이펙트는 나간다
	UPROPERTY(BlueprintReadOnly, Category = "Combat Event")
	TArray<FAffectedTarget> Targets;

	UPROPERTY(BlueprintReadOnly, Category = "Combat Event")
	TArray<FEffectRecord> Records;
};

USTRUCT(BlueprintType)
struct FUnitDeathEntry
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Combat Event")
	TWeakObjectPtr<AUnit> Unit;

	UPROPERTY(BlueprintReadOnly, Category = "Combat Event")
	TWeakObjectPtr<AActor> Causer;

	UPROPERTY(BlueprintReadOnly, Category = "Combat Event")
	FIntPoint DeathCoordinate = FIntPoint::ZeroValue;
};


USTRUCT(BlueprintType)
struct FUnitsDiedPayload
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Combat Event")
	TArray<FUnitDeathEntry> Deaths;
};

USTRUCT(BlueprintType)
struct FUnitRevivedPayload
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Combat Event")
	TWeakObjectPtr<AActor> Causer;

	UPROPERTY(BlueprintReadOnly, Category = "Combat Event")
	FIntPoint RevivalCoordinate = FIntPoint::ZeroValue;
};

USTRUCT(BlueprintType)
struct FMoveEventPayload
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Combat Event")
	TArray<FIntPoint> Waypoints; // 시작 칸 포함, 끝 칸 포함

	FIntPoint GetFrom() const { return Waypoints.Num() > 0 ? Waypoints[0] : FIntPoint::ZeroValue; }
	FIntPoint GetTo() const { return Waypoints.Num() > 0 ? Waypoints.Last() : FIntPoint::ZeroValue; }
};

// 상태 동기화 이벤트에 담기는 객체 하나. State는 객체 종류마다 자기 구조체 (아래 F~SyncState)
// 담는 값 = 그 객체가 연출로 화면에 보여 주는 값만. 복제값으로 바로 그리는 값(쿨다운 등)은 넣지 않는다
USTRUCT(BlueprintType)
struct FStateSyncEntry
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Combat Event")
	TWeakObjectPtr<AActor> Actor;

	UPROPERTY(BlueprintReadOnly, Category = "Combat Event")
	FInstancedStruct State;
};

// AUnit의 보이는 상태. 나중에 상태 아이콘(태그), 보호막 등이 연출로 그려지면 여기에 추가
USTRUCT(BlueprintType)
struct FUnitSyncState
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, Category = "State Sync")
	FIntPoint Coordinate = FIntPoint::ZeroValue;

	UPROPERTY(BlueprintReadWrite, Category = "State Sync")
	int32 Health = 0;

	UPROPERTY(BlueprintReadWrite, Category = "State Sync")
	bool bDead = false;
};

// AGridObstacle의 보이는 상태 (칸은 고정이라 없음)
USTRUCT(BlueprintType)
struct FObstacleSyncState
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, Category = "State Sync")
	int32 Health = 0;

	UPROPERTY(BlueprintReadWrite, Category = "State Sync")
	bool bDestroyed = false;
};

/*
* 상태 동기화 이벤트. 서버가 행동이 끝날 때마다 그 시점의 상태를 큐에 넣는다.
* 큐 안에 있으므로 앞의 연출을 다 본 뒤에 적용된다 → 따로 "어디까지 봤나"를 비교할 필요가 없다.
* 정상이면 이미 같은 값이라 아무 일도 없고, 어긋났으면(늦은 참가, 건너뛴 연출 등) 여기서 맞춘다.
*/
USTRUCT(BlueprintType)
struct FStateSyncPayload
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Combat Event")
	TArray<FStateSyncEntry> Entries;
};

USTRUCT(BlueprintType)
struct FCombatEndPayload
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Combat Event")
	ECombatResult Result = ECombatResult::Victory;

	// 어느 스테이지의 전투였나
	UPROPERTY(BlueprintReadOnly, Category = "Combat Event")
	int32 StageSerial = 0;
};


USTRUCT(BlueprintType)
struct FCombatEvent
{
	GENERATED_BODY()
	
	UPROPERTY(BlueprintReadOnly, Category = "Combat Event")
	TWeakObjectPtr<AUnit> Source;

	UPROPERTY(BlueprintReadOnly, Category = "Combat Event")
	FInstancedStruct Payload;

	// 서버가 PushEvent 때 매기는 번호 (1부터, 계속 증가). 연출 완료 통보가 "어느 연출의 끝인지" 확인하는 데 쓴다.
	// 나중에 누락 감지·상태 보정·배리어도 이 번호 하나로 한다
	UPROPERTY(BlueprintReadOnly, Category = "Combat Event")
	int32 Serial = 0;
};

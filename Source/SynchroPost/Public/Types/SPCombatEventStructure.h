#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "Types/SynchroPostTypes.h"
#include "StructUtils/InstancedStruct.h"
#include "Interfaces/TileTrigger.h"
#include "Types/SPSkillStructure.h"
#include "Types/SPGameFlowStructure.h"
#include "SPCombatEventStructure.generated.h"

class AUnit;
class USkillDataAsset;

UENUM(BlueprintType)
enum class EMoveStepType : uint8
{
	Segment,
	Trigger
};

USTRUCT(BlueprintType)
struct FMoveStep
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Combat Event")
	EMoveStepType StepType = EMoveStepType::Segment;

	UPROPERTY(BlueprintReadOnly, Category = "Combat Event")
	FIntPoint From = FIntPoint::ZeroValue;

	UPROPERTY(BlueprintReadOnly, Category = "Combat Event")
	FIntPoint To = FIntPoint::ZeroValue;

	UPROPERTY(BlueprintReadOnly, Category = "Combat Event")
	TArray<FIntPoint> Waypoints; // 시작 칸 포함, 끝 칸 포함

	UPROPERTY(BlueprintReadOnly, Category = "Combat Event")
	TScriptInterface<ITileTrigger> Trigger;

	UPROPERTY(BlueprintReadOnly, Category = "Combat Event")
	FCombatEventTarget Result;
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
};

USTRUCT(BlueprintType)
struct FSkillEventPayload
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Combat Event")
	FGameplayTag SkillTag;

	UPROPERTY(BlueprintReadOnly, Category = "Combat Event")
	FSkillExecutionContext Context;

	UPROPERTY(BlueprintReadOnly, Category = "Combat Event")
	TArray<FCombatEventTarget> Targets;

	// 실제로 나간 스킬. 연출은 슬롯으로 다시 고르지 않고 이걸로 인스턴스를 찾는다
	// (연출 시점엔 폼·스택이 바뀌어 슬롯의 스킬이 달라져 있을 수 있다)
	UPROPERTY(BlueprintReadOnly, Category = "Combat Event")
	TObjectPtr<USkillDataAsset> SkillAsset;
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
struct FItemUsePayload
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Combat Event")
	FGameplayTag ItemTag;

	UPROPERTY(BlueprintReadOnly, Category = "Combat Event")
	TArray<FCombatEventTarget> Targets;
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

USTRUCT(BlueprintType)
struct FTriggerEventPayload
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Combat Event")
	TScriptInterface<ITileTrigger> Trigger;

	UPROPERTY(BlueprintReadOnly, Category = "Combat Event")
	FCombatEventTarget Result;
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
struct FDoTDamagePayload
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Combat Event")
	FGameplayTag EffectTag;

	UPROPERTY(BlueprintReadOnly, Category = "Combat Event")
	int32 Amount = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Combat Event")
	int32 HealthAfterChange = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Combat Event")
	bool bIsCriticalHit = false;

	UPROPERTY(BlueprintReadOnly, Category = "Combat Event")
	FGameplayTagContainer ActionTypeTags;
};

USTRUCT(BlueprintType)
struct FStatusExpiredPayload
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Combat Event")
	FGameplayTag EffectTag;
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

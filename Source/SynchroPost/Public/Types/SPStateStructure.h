#pragma once

#include "CoreMinimal.h"
#include "Net/Serialization/FastArraySerializer.h"
#include "GameplayTagContainer.h"
#include "SPStateStructure.generated.h"

class UStatusEffectDataAsset;
struct FInstigatorSnapshot;

namespace StatusEffectConst
{
	constexpr int32 Infinite = -1;
}

/** 이미 걸려 있는 상태를 또 걸 때 무엇과 합치나. */
UENUM(BlueprintType)
enum class EStateStackGrouping : uint8
{
	/** 합치지 않는다. 걸 때마다 따로 걸리고 지속 시간도 따로 흐른다. */
	Separate UMETA(DisplayName = "Separate"),

	/** 같은 사람이 건 것끼리 합친다. 두 사람이 건 화상은 둘 다 피해를 준다. */
	PerInstigator UMETA(DisplayName = "Per Instigator"),

	/** 누가 걸었든 대상에게 하나만 있다. 약화, 기절 등. */
	PerTarget UMETA(DisplayName = "Per Target"),
};

/** 합칠 때 누구의 수치를 남기나. */
UENUM(BlueprintType)
enum class EStateReapplyRule : uint8
{
	/** 새로 건 것의 수치로 바꾼다. 지속 시간은 더 긴 쪽을 쓴다. */
	Latest UMETA(DisplayName = "Latest"),

	/** 세기가 더 센 것을 남긴다. 약한 것을 걸면 아무 일도 없다. 세기가 같으면 지속 시간만 더 긴 쪽을 쓴다. */
	Strongest UMETA(DisplayName = "Strongest"),
};

// 거는 쪽이 바꾼 파라미터 하나. 맵은 복제되지 않아 배열에 담는다
USTRUCT(BlueprintType)
struct FStateParamOverride
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "State")
	FName ParamName;

	UPROPERTY(BlueprintReadOnly, Category = "State")
	int32 Value = 0;
};

// 유닛에게 걸린 상태 하나
USTRUCT(BlueprintType)
struct SYNCHROPOST_API FStateTagEntry : public FFastArraySerializerItem
{
	GENERATED_BODY()

	FGameplayTag GetTag() const;

	// DA의 기본값에 거는 쪽이 바꾼 값을 덮은 것. 서버와 클라가 같은 값을 얻는다
	TMap<FName, int32> GetFinalParams() const;

	UPROPERTY(BlueprintReadOnly, Category = "State")
	TObjectPtr<const UStatusEffectDataAsset> DataAsset;

	UPROPERTY(BlueprintReadOnly, Category = "State")
	int32 RemainingDuration = StatusEffectConst::Infinite;

	UPROPERTY(BlueprintReadOnly, Category = "State")
	int32 StackCount = 1;

	UPROPERTY(BlueprintReadOnly, Category = "State")
	TArray<FStateParamOverride> ParamOverrides;

	// === 아래는 서버에만 있다 (UPROPERTY가 아니라 복제되지 않는다) ===

	// 이 유닛 안에서 걸린 순서대로 매기는 번호 (1부터)
	int32 StateId = 0;

	// 건 사람. 없을 수 있다
	TWeakObjectPtr<AActor> Instigator;
	TSharedPtr<const FInstigatorSnapshot> Snapshot;

	// "센 것" 규칙이 비교하는 값. 거는 순간 한 번 계산한다
	int32 Strength = 0;

	// 이번 턴 끝에 지속 시간이 줄어드는가. 턴 끝 효과가 새로 건 상태는 줄지 않는다
	bool bReducesThisTurnEnd = false;
};

USTRUCT(BlueprintType)
struct FStateTagList : public FFastArraySerializer
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<FStateTagEntry> Entries;

	bool NetDeltaSerialize(FNetDeltaSerializeInfo& DeltaParms)
	{
		return FFastArraySerializer::FastArrayDeltaSerialize<FStateTagEntry>(Entries, DeltaParms, *this);
	}
};

template<>
struct TStructOpsTypeTraits<FStateTagList> : public TStructOpsTypeTraitsBase2<FStateTagList>
{
	enum { WithNetDeltaSerializer = true };
};

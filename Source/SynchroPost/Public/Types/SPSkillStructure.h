
#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "Types/SynchroPostTypes.h"
#include "SPSkillStructure.generated.h"

class USkillInstance;
class USkillDataAsset;
class AActor;

// 슬롯 하나의 스킬. 복제하지 않는다 — 서버·클라가 같은 UnitDataAsset으로 각자 만든다.
USTRUCT()
struct FSkillEntry
{
	GENERATED_BODY()

	UPROPERTY()
	FGameplayTag SkillSlotTag;

	UPROPERTY()
	TObjectPtr<USkillInstance> Skill;
};

USTRUCT()
struct FSkillCooldown
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<USkillDataAsset> SkillAsset;

	// 어느 발동 방식의 쿨다운인가 (USkillActivation::Label)
	UPROPERTY()
	FName ActivationLabel;

	UPROPERTY()
	int32 RemainingTurns = 0;

	bool operator==(const FSkillCooldown& Other) const
	{
		return SkillAsset == Other.SkillAsset && ActivationLabel == Other.ActivationLabel && RemainingTurns == Other.RemainingTurns;
	}
};


// 유닛이 가진 자원 하나의 양
USTRUCT(BlueprintType)
struct FSkillResource
{
	GENERATED_BODY()

	// 스킬을 시전하기 위해 필요한 자원의 종류를 설정합니다. ResourceTag는 Skill.Resource 카테고리의 GameplayTag를 사용해야 합니다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skill", meta = (Categories = "Skill.Resource"))
	FGameplayTag ResourceTag;

	// 스킬을 시전하기 위해 필요한 자원의 양을 설정합니다. Value는 0 이상이어야 합니다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skill")
	int32 Value = 0;

};



USTRUCT(BlueprintType)
struct FSkillTargetData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skill")
	TArray<FIntPoint> SelectedTiles;
};

USTRUCT(BlueprintType)
struct FAffectedTarget
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Skill")
	TObjectPtr<AActor> Actor = nullptr;

	UPROPERTY(BlueprintReadOnly, Category = "Skill")
	FIntPoint Coordinate = FIntPoint::ZeroValue;
};

UENUM(BlueprintType, meta = (Bitflags, UseEnumValuesAsMaskValuesInEditor = "true"))
enum class ESkillTargetFlags : uint8
{
	None = 0 UMETA(Hidden),
	Self		= 1 << 0,
	Ally		= 1 << 1, // 자신 제외 같은 진영
	Enemy		= 1 << 2, // 다른 진영 중립 포함
	Obstacle	= 1 << 3,
	EmptyTile	= 1 << 4, // 빈 칸
};
ENUM_CLASS_FLAGS(ESkillTargetFlags)

// 숫자 칸 하나 (Effect·값·조건·비용·사거리 등)
USTRUCT(BlueprintType)
struct SYNCHROPOST_API FEffectNumber
{
	GENERATED_BODY()

	FEffectNumber() = default;
	FEffectNumber(int32 InValue) : Value(InValue) {}

	// 파라미터 이름이 있으면 그 값, 없는 이름이면 경고하고 칸에 적힌 값. SourceAsset은 로그용
	int32 Resolve(const TMap<FName, int32>& Params, const UObject* SourceAsset) const;

	// 퍼센트 칸이면 0.1% 단위 (1000 = 100%)
	UPROPERTY(EditAnywhere, Category = "Number")
	int32 Value = 0;

	// 적으면 Value 대신 이 이름의 파라미터를 읽는다 (업그레이드가 바꿀 수 있는 수치)
	UPROPERTY(EditAnywhere, Category = "Number")
	FName ParamName;
};

// 발동할 때 내는 자원
USTRUCT(BlueprintType)
struct FSkillCost
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Cost", meta = (Categories = "Skill.Resource"))
	FGameplayTag ResourceTag;

	// 0보다 작으면 0으로 본다
	UPROPERTY(EditAnywhere, Category = "Cost")
	FEffectNumber Amount;
};

/** 파라미터 값의 단위. 표시와 DA 검사에만 쓰고 계산은 보지 않는다. */
UENUM(BlueprintType)
enum class ESkillParamUnit : uint8
{
	/** 숫자 그대로. 턴 수, 칸 수, 스택 수, 고정 피해 등. */
	Flat UMETA(DisplayName = "Flat"),

	/** 0.1% 단위. 1000 = 100%. 퍼센트 칸이 읽는 파라미터는 이것이어야 한다. */
	Percent UMETA(DisplayName = "Percent"),
};

// DA에 적는 파라미터 하나의 기본값
USTRUCT(BlueprintType)
struct FSkillParam
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Param")
	int32 Value = 0;

	UPROPERTY(EditAnywhere, Category = "Param")
	ESkillParamUnit Unit = ESkillParamUnit::Flat;
};

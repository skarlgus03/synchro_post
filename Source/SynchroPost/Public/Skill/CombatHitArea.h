#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "GameplayTagContainer.h"
#include "Types/SPSkillStructure.h"
#include "CombatHitArea.generated.h"

enum class ETargetRelation : uint8;
struct FCombatTargetingContext;

/** 맞는 범위: 기준 칸에서 어디까지 퍼지고 그 안의 누가 맞나. 기준 칸은 발동 방식이 정한다 (수동 = 찍은 칸). */
UCLASS(Abstract, EditInlineNew, DefaultToInstanced)
class SYNCHROPOST_API UCombatHitArea : public UObject
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	// 범위에 드는 칸. 그리드 밖 좌표가 섞일 수 있다
	virtual TArray<FIntPoint> GetTiles(const FCombatTargetingContext& Context, const FIntPoint& Center) const PURE_VIRTUAL(UCombatHitArea::GetTiles, return {};);

	bool CanHit(ETargetRelation Relation) const;

	// 시전자 → 기준 칸 방향이 있어야 하는 범위인가
	virtual bool NeedsDirection() const { return false; }

	// 기준 칸이 여럿이면 범위를 합치고, 같은 칸은 한 번만 센다
	TArray<FAffectedTarget> GatherTargets(const FCombatTargetingContext& Context, const TArray<FIntPoint>& Centers) const;

	// ======================================== PROPERTIES ========================================
public:
	// 범위 안에서 누가 맞나. EmptyTile은 의미 없음
	UPROPERTY(EditAnywhere, Category = "Hit Area", meta = (Bitmask, BitmaskEnum = "/Script/SynchroPost.ESkillTargetFlags"))
	int32 TargetMask = static_cast<int32>(ESkillTargetFlags::Enemy | ESkillTargetFlags::Obstacle);
};

/** 기준 칸에서의 좌표 목록으로 모양을 정한다. */
UCLASS(DisplayName = "좌표 패턴")
class SYNCHROPOST_API UCombatHitArea_Pattern : public UCombatHitArea
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	virtual TArray<FIntPoint> GetTiles(const FCombatTargetingContext& Context, const FIntPoint& Center) const override;
	virtual bool NeedsDirection() const override { return bRotateToCasterDirection; }

	// ======================================== PROPERTIES ========================================
public:
	// 기준 칸에서의 거리. 비우면 기준 칸 하나. 채우면 기준 칸도 (0, 0)으로 적어야 맞는다
	UPROPERTY(EditAnywhere, Category = "Hit Area")
	TArray<FIntPoint> Offsets;

	// 시전자 → 기준 칸 방향에 맞춰 돌린다. 패턴은 +Y를 앞으로 보고 적는다
	UPROPERTY(EditAnywhere, Category = "Hit Area")
	bool bRotateToCasterDirection = false;
};

/**
 * 시전자에게 쌓인 상태의 스택에 따라 모양을 바꾼다 (예: 3타마다 넓게 휩쓴다).
 * 스택은 복제되므로 클라의 미리보기도 서버와 같은 모양을 고른다. 효과를 실행하기 전의 스택을 본다.
 */
UCLASS(DisplayName = "시전자 스택에 따라")
class SYNCHROPOST_API UCombatHitArea_ByCasterStack : public UCombatHitArea
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	virtual TArray<FIntPoint> GetTiles(const FCombatTargetingContext& Context, const FIntPoint& Center) const override;
	virtual bool NeedsDirection() const override;

	// ======================================== PROPERTIES ========================================
public:
	UPROPERTY(EditAnywhere, Category = "Hit Area", meta = (Categories = "StatusEffect"))
	FGameplayTag StateTag;

	// 스택이 이만큼 이상이면 Area When Reached를 쓴다
	UPROPERTY(EditAnywhere, Category = "Hit Area")
	FEffectNumber RequiredStacks = 1;

	// 안쪽 범위는 모양만 쓴다. 누가 맞는지는 바깥의 Target Mask가 정한다
	UPROPERTY(EditAnywhere, Instanced, Category = "Hit Area")
	TObjectPtr<UCombatHitArea> AreaWhenReached;

	// 스택이 모자랄 때. 안쪽 범위는 모양만 쓴다
	UPROPERTY(EditAnywhere, Instanced, Category = "Hit Area")
	TObjectPtr<UCombatHitArea> AreaOtherwise;
};

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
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

	// ======================================== PROPERTIES ========================================
public:
	// 기준 칸에서의 거리. 비우면 기준 칸 하나. 채우면 기준 칸도 (0, 0)으로 적어야 맞는다
	UPROPERTY(EditAnywhere, Category = "Hit Area")
	TArray<FIntPoint> Offsets;

	// 시전자 → 기준 칸 방향에 맞춰 돌린다. 패턴은 +Y를 앞으로 보고 적는다
	UPROPERTY(EditAnywhere, Category = "Hit Area")
	bool bRotateToCasterDirection = false;
};

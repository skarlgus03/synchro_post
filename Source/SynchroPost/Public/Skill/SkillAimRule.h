#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "Types/SPSkillStructure.h"
#include "SkillAimRule.generated.h"

struct FCombatTargetingContext;

/** 찍기 규칙: 플레이어나 AI가 어느 칸을 찍을 수 있나. 누가 맞는지는 UCombatHitArea가 정한다. */
UCLASS(Abstract, EditInlineNew, DefaultToInstanced)
class SYNCHROPOST_API USkillAimRule : public UObject
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	// 찍어야 하는 칸 수. 항상 1 이상
	virtual int32 GetSelectionCount(const FCombatTargetingContext& Context) const { return 1; }

	// 사거리 안인가. 화면에 범위로 칠하는 칸
	virtual bool IsInRange(const FCombatTargetingContext& Context, const FIntPoint& Coord) const PURE_VIRTUAL(USkillAimRule::IsInRange, return false;);

	// 이 칸을 찍을 수 있나. Coord는 그리드 안의 칸이어야 한다
	virtual bool CanSelect(const FCombatTargetingContext& Context, const FIntPoint& Coord) const PURE_VIRTUAL(USkillAimRule::CanSelect, return false;);

	// 클라가 보낸 선택을 서버가 검증한다: 개수, 중복, 그리드 밖, 칸마다 CanSelect
	bool CanSelectAll(const FCombatTargetingContext& Context, const TArray<FIntPoint>& SelectedTiles) const;

	TArray<FIntPoint> GetRangeTiles(const FCombatTargetingContext& Context) const;
	TArray<FIntPoint> GetSelectableTiles(const FCombatTargetingContext& Context) const;
};

/** 사거리 안의 칸을 정해진 수만큼 찍는다. */
UCLASS(DisplayName = "칸 고르기")
class SYNCHROPOST_API USkillAimRule_SelectTiles : public USkillAimRule
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	virtual int32 GetSelectionCount(const FCombatTargetingContext& Context) const override;
	virtual bool IsInRange(const FCombatTargetingContext& Context, const FIntPoint& Coord) const override;
	virtual bool CanSelect(const FCombatTargetingContext& Context, const FIntPoint& Coord) const override;

	// ======================================== PROPERTIES ========================================
public:
	// 찍어야 하는 칸 수. 서로 다른 칸이어야 한다
	UPROPERTY(EditAnywhere, Category = "Aim", meta = (ClampMin = "1"))
	int32 SelectionCount = 1;

	// 시전자로부터의 칸 거리 (가로 + 세로). 0이면 자기 칸만
	UPROPERTY(EditAnywhere, Category = "Aim", meta = (ClampMin = "0"))
	int32 CastRange = 1;

	// 어느 칸을 찍을 수 있나 (칸 위의 것과 시전자의 관계). 범위 스킬이 빈 칸을 고르려면 EmptyTile
	UPROPERTY(EditAnywhere, Category = "Aim", meta = (Bitmask, BitmaskEnum = "/Script/SynchroPost.ESkillTargetFlags"))
	int32 SelectionMask = static_cast<int32>(ESkillTargetFlags::Enemy | ESkillTargetFlags::Obstacle);
};

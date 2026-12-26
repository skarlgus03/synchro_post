#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "Types/SPSkillStructure.h"
#include "SkillInstance.generated.h"

class AUnit;
class USkillDataAsset;
class USkillComponent;

/**
 * 유닛이 가진 스킬 하나. 서버와 클라가 각자 만들고 복제하지 않는다.
 * 실행 흐름은 고정이라 자식 클래스를 만들지 않는다. 스킬마다 다른 동작은 DA에 끼우는 부품(Effect, 값, 조건)으로 만든다.
 */
UCLASS()
class SYNCHROPOST_API USkillInstance final : public UObject
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	void InitializeSkill(USkillDataAsset* InSkillDataAsset, USkillComponent* InOwnerComp);

	const FSkillData& GetSkillData() const;
	const FSkillTargetingRule& GetTargetingRule() const { return GetSkillData().TargetingRule; }
	const USkillDataAsset* GetSkillAsset() const { return SkillDataAsset; }
	AUnit* GetOwnerUnit() const;

	int32 GetCurrentCooldown() const { return CurrentCooldown; }
	void DecreaseCooldown();

	void S_ExecuteSkill(const FSkillTargetData& TargetData, const FSkillExecutionContext& Context);

	bool CanExecuteOnTarget(const FSkillTargetData& TargetData, const FSkillExecutionContext& Context) const;
	bool IsValidSingleTargetTile(const FIntPoint& Coord, const FSkillExecutionContext& Context) const;

	TArray<FIntPoint> GetAffectedTiles(const FIntPoint& TargetCoord, const FSkillExecutionContext& Context) const;
	TArray<FIntPoint> GetRangeTiles(const FSkillExecutionContext& Context) const;
	TArray<FIntPoint> GetValidTargetTiles(const FSkillExecutionContext& Context) const;

private:
	bool IsWithinCastRange(const FIntPoint& TargetCoord, int32 CastRange, const FSkillExecutionContext& Context) const;

	// 이 칸이 마스크를 만족하는가. 빈 칸은 EmptyTile 비트로 판단
	bool IsTileAllowed(const FIntPoint& Coord, int32 Mask, const FSkillExecutionContext& Context) const;

	// 선택 타일들의 영향 범위에서 대상을 모은다. 중복 제거 + TargetMask 적용
	TArray<FAffectedTarget> GatherAffectedTargets(const FSkillTargetData& TargetData, const FSkillExecutionContext& Context) const;

	// ======================================== PROPERTIES ========================================
private:
	UPROPERTY()
	TObjectPtr<USkillDataAsset> SkillDataAsset;

	UPROPERTY()
	TObjectPtr<USkillComponent> OwnerComp;

	int32 CurrentCooldown = 0;
};

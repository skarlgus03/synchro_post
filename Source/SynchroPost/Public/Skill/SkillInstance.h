#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "Types/SPSkillStructure.h"
#include "SkillInstance.generated.h"

class AUnit;
class USkillActivation;
class USkillActivation_Manual;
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

	// 수동 발동 방식. 자동 발동만 있는 스킬이면 nullptr
	const USkillActivation_Manual* GetManualActivation() const;

	// 막는 상태·쿨다운·비용 검사. 쿨다운은 서버에만 있으므로 서버에서 판정한다
	bool S_CanActivate(const USkillActivation& Activation) const;

	// 수동 발동: 검사 → 비용·쿨다운 확정 → 실행. 못 쓰는 상황이면 아무것도 바꾸지 않고 false
	bool S_ExecuteManual(const FSkillTargetData& TargetData, const FSkillExecutionContext& Context);

	void S_ReduceCooldownsByOneTurn();

	// 쿨다운이 남은 발동 방식만 들어 있다
	const TMap<FName, int32>& GetRemainingTurnsByLabel() const { return RemainingTurnsByLabel; }

	bool CanExecuteOnTarget(const FSkillTargetData& TargetData, const FSkillExecutionContext& Context) const;
	bool IsValidSingleTargetTile(const FIntPoint& Coord, const FSkillExecutionContext& Context) const;

	TArray<FIntPoint> GetAffectedTiles(const FIntPoint& TargetCoord, const FSkillExecutionContext& Context) const;
	TArray<FIntPoint> GetRangeTiles(const FSkillExecutionContext& Context) const;
	TArray<FIntPoint> GetValidTargetTiles(const FSkillExecutionContext& Context) const;

private:
	void S_CommitCost(const USkillActivation& Activation);
	void S_Execute(const FSkillTargetData& TargetData, const FSkillExecutionContext& Context);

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

	// 서버 전용. 클라는 USkillComponent가 복제한 값을 읽는다
	TMap<FName, int32> RemainingTurnsByLabel;
};

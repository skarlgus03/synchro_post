#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "Types/SPSkillStructure.h"
#include "SkillInstance.generated.h"

class AUnit;
class USkillActivation;
class USkillActivation_Manual;
class USkillAimRule;
class USkillDataAsset;
class USkillComponent;
enum class ETargetRelation : uint8;
struct FCombatTargetingContext;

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

	const USkillDataAsset* GetSkillAsset() const { return SkillDataAsset; }
	AUnit* GetOwnerUnit() const;

	// 수동 발동 방식. 자동 발동만 있는 스킬이면 nullptr
	const USkillActivation_Manual* GetManualActivation() const;

	// 막는 상태·쿨다운·비용 검사. 쿨다운은 서버에만 있으므로 서버에서 판정한다
	bool S_CanActivate(const USkillActivation& Activation) const;

	// 수동 발동: 검사 → 비용·쿨다운 확정 → 실행. 못 쓰는 상황이면 아무것도 바꾸지 않고 false
	bool S_ExecuteManual(const FSkillTargetData& TargetData);

	void S_ReduceCooldownsByOneTurn();

	// 쿨다운이 남은 발동 방식만 들어 있다
	const TMap<FName, int32>& GetRemainingTurnsByLabel() const { return RemainingTurnsByLabel; }

	// === 수동 조준. 클라의 미리보기와 AI도 쓴다 ===

	int32 GetSelectionCount() const;
	TArray<FIntPoint> GetRangeTiles() const;
	TArray<FIntPoint> GetSelectableTiles() const;

	// 이 칸을 기준으로 했을 때 범위에 드는 칸
	TArray<FIntPoint> GetAffectedTiles(const FIntPoint& Center) const;
	bool CanHit(ETargetRelation Relation) const;

private:
	int32 ResolveNonNegative(const FEffectNumber& Number) const;
	void S_CommitCost(const USkillActivation& Activation);
	void S_Execute(const USkillActivation& Activation, const TArray<FIntPoint>& Centers);

	const USkillAimRule* GetAimRule() const;
	FCombatTargetingContext MakeTargetingContext() const;

	// ======================================== PROPERTIES ========================================
private:
	UPROPERTY()
	TObjectPtr<USkillDataAsset> SkillDataAsset;

	UPROPERTY()
	TObjectPtr<USkillComponent> OwnerComp;

	// 최종 파라미터. 서버와 클라가 같은 DA로 각자 계산한다
	TMap<FName, int32> FinalParams;

	// 서버 전용. 클라는 USkillComponent가 복제한 값을 읽는다
	TMap<FName, int32> RemainingTurnsByLabel;
};

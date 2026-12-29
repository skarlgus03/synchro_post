#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "Skill/FinalSkill.h"
#include "Types/SPSkillStructure.h"
#include "SkillInstance.generated.h"

class AUnit;
class USkillActivation;
class USkillActivation_Auto;
class USkillActivation_Manual;
class USkillAimRule;
class USkillDataAsset;
class USkillComponent;
class USkillUpgradeDataAsset;
enum class ETargetRelation : uint8;
struct FCombatIncident;
struct FCombatTargetingContext;
struct FEffectExecution;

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

	// 최종 스킬을 다시 만든다. 다른 스킬의 업그레이드가 섞여 있어도 된다.
	// 쿨다운은 없어진 발동 방식의 것까지 남긴다: 지우면 장비를 뺐다 껴서 쿨다운을 없앨 수 있다
	void ApplyUpgrades(const TArray<TObjectPtr<const USkillUpgradeDataAsset>>& Upgrades);

	// 어느 스킬인가 (인스턴스와 쿨다운의 열쇠, 로그). 스킬의 내용은 GetFinalSkill로 읽는다
	const USkillDataAsset* GetSkillAsset() const { return SkillDataAsset; }
	const FFinalSkill& GetFinalSkill() const { return FinalSkill; }
	const TArray<TObjectPtr<const USkillUpgradeDataAsset>>& GetAppliedUpgrades() const { return AppliedUpgrades; }
	AUnit* GetOwnerUnit() const;

	// 수동 발동 방식. 자동 발동만 있는 스킬이면 nullptr
	const USkillActivation_Manual* GetManualActivation() const { return FinalSkill.GetManualActivation(); }

	// 막는 상태·쿨다운·비용 검사. 쿨다운은 서버에만 있으므로 서버에서 판정한다
	bool S_CanActivate(const USkillActivation& Activation) const;

	// 수동 발동: 검사 → 비용·쿨다운 확정 → 실행. 못 쓰는 상황이면 아무것도 바꾸지 않고 false
	bool S_ExecuteManual(const FSkillTargetData& TargetData);

	// 자동 발동: 기준 → 맞는 대상 → 조건 → 막는 상태·쿨다운·비용을 보고 실행한다. 어디서든 막히면 아무것도 바꾸지 않고 false.
	// 맞을 대상이 없어도 발동한다. 막으려면 조건에 "맞는 대상 수"를 쓴다
	bool S_TryExecuteAuto(const USkillActivation_Auto& Auto, const FCombatIncident& Incident);

	// 0이면 제한 없음
	int32 GetMaxUsesPerAction(const USkillActivation_Auto& Auto) const;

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

	// 맞는 대상까지 모은 실행 정보. 게임 상태를 바꾸지 않는다
	FEffectExecution MakeExecution(const USkillActivation& Activation, const TArray<FIntPoint>& Centers) const;

	// Effect를 실행하고 연출에 보낸다. BaseTarget은 시전 시 조건의 대상이고 없을 수 있다
	void S_Execute(FEffectExecution& Execution, const TArray<FIntPoint>& Centers, const AActor* BaseTarget);

	const USkillAimRule* GetAimRule() const;
	FCombatTargetingContext MakeTargetingContext() const;

	// ======================================== PROPERTIES ========================================
private:
	UPROPERTY()
	TObjectPtr<USkillDataAsset> SkillDataAsset;

	UPROPERTY()
	TObjectPtr<USkillComponent> OwnerComp;

	// 서버와 클라가 같은 DA와 업그레이드 목록으로 각자 만든다
	UPROPERTY(Transient)
	FFinalSkill FinalSkill;

	// FinalSkill에 들어간 업그레이드. 이 스킬의 것만, 받은 순서대로
	UPROPERTY(Transient)
	TArray<TObjectPtr<const USkillUpgradeDataAsset>> AppliedUpgrades;

	// FinalSkill.Params에서 단위를 뺀 값. 실행 정보와 숫자 칸이 이 모양으로 읽는다
	TMap<FName, int32> FinalParams;

	// 서버 전용. 클라는 USkillComponent가 복제한 값을 읽는다
	TMap<FName, int32> RemainingTurnsByLabel;
};

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "Types/SynchroPostTypes.h"
#include "Types/SPCombatEventStructure.h"
#include "Types/SPSkillStructure.h"
#include "SkillBase.generated.h"


class AUnit;
class USkillDataAsset;
class USkillComponent;
class USkillPresentation;

UCLASS(Abstract, BlueprintType, EditInlineNew, Blueprintable)
class SYNCHROPOST_API USkillBase : public UObject
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	// 스킬 데이터를 조회한다.
	UFUNCTION(BlueprintCallable, Category = "Skill")
	const FSkillData& GetSkillData() const;

	const FSkillTargetingRule& GetTargetingRule() const { return GetSkillData().TargetingRule; }

	const USkillDataAsset* GetSkillAsset() const;
	int32 GetCurrentCooldown() const { return CurrentCooldown; }

	// 주인의 위치와, 타겟의 위치가 사거리 내인지 확인하는 함수
	bool IsWithinCastRange(const FIntPoint& TargetCoord, const int32& CastRange, const FSkillExecutionContext& Context) const;

	UFUNCTION(BlueprintCallable, Category = "Skill")
	bool IsValidSingleTargetTile(const FIntPoint& Coord, const FSkillExecutionContext& Context) const;

	void InitializeSkill(USkillDataAsset* InSkillDataAsset);

	void SetOwnerComponent(USkillComponent* InOwnerComp) { OwnerComp = InOwnerComp; }

	// === 이벤트 관련 ===

	// 컴뱃 이벤트를 푸시한다.
	UFUNCTION(BlueprintCallable , Category = "Skill")
	void PushSkillCombatEvent(const FSkillExecutionContext& Context, const TArray<FCombatEventTarget>& Targets) ;

	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Skill")
	void PresentSkillEffect(const FCombatEvent& Event);
	virtual void PresentSkillEffect_Implementation(const FCombatEvent& Event);

	// 타임아웃으로 잘린 스킬 연출을 마무리한다: 대본을 멈추고, 대상 체력바를 결과 값으로 맞춘다. 완료 통보는 하지 않는다
	void FinalizeSkillEffect(const FCombatEvent& Event);

	// Serial = 연출을 시작한 이벤트의 번호 (FCombatEvent::Serial)
	UFUNCTION(BlueprintCallable, Category = "Skill")
	void NotifySkillEffectPresentationFinished(int32 Serial) const;

	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Skill")
	void ExecuteSkill(const FSkillTargetData& TargetData, const FSkillExecutionContext& Context);

	virtual void ExecuteSkill_Implementation(const FSkillTargetData& TargetData, const FSkillExecutionContext& Context);

	// === 외부에서 호출될 조건 검사 함수들 ===

	// 스킬이 타겟에 대해 실행 가능한지 확인하는 함수
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Skill")
	bool CanExecuteOnTarget(const FSkillTargetData& TargetData, const FSkillExecutionContext& Context) const;

	virtual bool CanExecuteOnTarget_Implementation(const FSkillTargetData& TargetData, const FSkillExecutionContext& Context) const;

	// 스킬에 있는 특수한 조건을 확인하는 함수.
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Skill")
	bool CheckSkillCondition(const FSkillExecutionContext& Context) const;

	virtual bool CheckSkillCondition_Implementation(const FSkillExecutionContext& Context) const
	{
		return true;
	}

	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Skill")
	TArray<FIntPoint> GetAffectedTiles(const FIntPoint& TargetCoord, const FSkillExecutionContext& Context) const;

	TArray<FIntPoint> GetAffectedTiles_Implementation(const FIntPoint& TargetCoord, const FSkillExecutionContext& Context) const;

	// 스킬이 사거리 내에 있는 타일들의 좌표를 반환합니다.
	UFUNCTION(BlueprintCallable, Category = "Skill")
	TArray<FIntPoint> GetRangeTiles(const FSkillExecutionContext& Context) const;

	// 스킬이 실행 가능한 타일들의 좌표를 반환합니다.
	UFUNCTION(BlueprintCallable, Category = "Skill")
	TArray<FIntPoint> GetValidTargetTiles(const FSkillExecutionContext& Context) const;

	void DecreaseCooldown();

	// ──────── BP에서 스킬 로직 짤때 사용할 헬퍼 함수들 ────────

	UFUNCTION(BlueprintCallable, Category = "Skill|Helper")
	AUnit* GetOwnerUnit() const;

	/** 선택 타일들의 영향 범위에서 대상을 모은다. 중복 제거 + TargetMask 적용 */
	UFUNCTION(BlueprintCallable, Category = "Skill|Helper")
	TArray<FAffectedTarget> GatherAffectedTargets(const FSkillTargetData& TargetData,
		const FSkillExecutionContext& Context);

	/** 적용 전후 HP와 좌표를 채워 결과 하나를 만든다. 이 경로로만 데미지를 넣을 것 */
	UFUNCTION(BlueprintCallable, Category = "Skill|Helper")
	FCombatEventTarget ApplyToTarget(const FAffectedTarget& Target, const FSPHealthActionData& ActionData);

protected:
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Skill")
	void ApplyEffectToTargets(const FSkillTargetData& TargetData, const FSkillExecutionContext& Context);

	virtual void ApplyEffectToTargets_Implementation(const FSkillTargetData& TargetData, const FSkillExecutionContext& Context);

	// 이 칸이 마스크를 만족하는가. 빈 칸은 EmptyTile 비트로 판단
	bool IsTileAllowed(const FIntPoint& Coord, int32 Mask, const FSkillExecutionContext& Context) const;

private:
	void HandlePresentationFinished(int32 Serial);

	// ======================================== PROPERTIES ========================================
protected:
	UPROPERTY(BlueprintReadOnly, Category = "Skill")
	TObjectPtr<USkillDataAsset> SkillDataAsset;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Skill Cooldown")
	int32 CurrentCooldown = 0;

	UPROPERTY(BlueprintReadOnly)
	TObjectPtr<USkillComponent> OwnerComp;

	UPROPERTY()
	TObjectPtr<USkillPresentation> ActivePresentation;
};

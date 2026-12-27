#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "GameplayTagContainer.h"
#include "Skill/AutoTrigger.h"
#include "Types/SPSkillStructure.h"
#include "SkillActivation.generated.h"

class USkillAimRule;

/**
 * 스킬이 어떻게 발동하는가. 한 스킬이 여러 개를 가질 수 있고 전부 동시에 살아 있다.
 * 비용·쿨다운·막는 상태를 발동 방식마다 따로 둔다: 자동 발동이 수동의 비용과 쿨다운을 쓰지 않게 하기 위해.
 */
UCLASS(Abstract, EditInlineNew, DefaultToInstanced)
class SYNCHROPOST_API USkillActivation : public UObject
{
	GENERATED_BODY()

	// ======================================== PROPERTIES ========================================
public:
	// 이 발동 방식의 이름. 쿨다운을 구분하고, "시전 시 조건이 참이었음"으로도 읽을 수 있다. 시전 시 조건의 이름까지 통틀어 겹치면 안 된다
	UPROPERTY(EditAnywhere, Category = "Activation")
	FName Label;

	// 비우면 무료
	UPROPERTY(EditAnywhere, Category = "Activation")
	TArray<FSkillCost> Cost;

	// 다시 쓸 수 있을 때까지의 턴 수. 자기 턴이 끝날 때마다 1 줄어든다. 0 이하면 쿨다운 없음
	UPROPERTY(EditAnywhere, Category = "Activation")
	FEffectNumber Cooldown;

	// 시전자에게 이 상태가 하나라도 있으면 발동하지 못한다
	UPROPERTY(EditAnywhere, Category = "Activation", meta = (Categories = "StatusEffect"))
	FGameplayTagContainer BlockingTags;
};

/** 플레이어나 AI가 직접 쓴다. 스킬 하나에 최대 하나 */
UCLASS(DisplayName = "수동")
class SYNCHROPOST_API USkillActivation_Manual : public USkillActivation
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	// 침묵 + 기절에 막힌다. 침묵 중에도 쓰는 1스킬은 DA에서 침묵을 뺀다
	USkillActivation_Manual();

	// ======================================== PROPERTIES ========================================
public:
	// 어느 칸을 찍을 수 있나
	UPROPERTY(EditAnywhere, Instanced, Category = "Activation")
	TObjectPtr<USkillAimRule> AimRule;
};

/** 어떤 일이 벌어지면 저절로 쓴다. 한 스킬에 여러 개 둘 수 있다. 맞는 범위와 Effect는 수동과 같은 것을 쓴다 */
UCLASS(DisplayName = "자동")
class SYNCHROPOST_API USkillActivation_Auto : public USkillActivation
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	// 기절에만 막힌다. 침묵은 직접 쓰는 것만 막는다
	USkillActivation_Auto();

	// ======================================== PROPERTIES ========================================
public:
	UPROPERTY(EditAnywhere, Category = "Activation")
	FAutoTrigger Trigger;

	// 나에게서 기준 유닛까지의 거리가 이 칸 수보다 멀면 발동하지 않는다. 0 이하면 제한 없음
	UPROPERTY(EditAnywhere, Category = "Activation")
	FEffectNumber TriggerRange;

	// 행동 하나(스킬 한 번, 이동 한 번, 턴 끝 등)에 뒤따르는 발동까지 합쳐 최대 몇 번. 0 이하면 제한 없음.
	// 이 칸과 상관없이, 이어지는 반응 안에서 같은 상대에게는 한 번만 나간다
	UPROPERTY(EditAnywhere, Category = "Activation")
	FEffectNumber MaxUsesPerAction;
};

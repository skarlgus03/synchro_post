#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Skill/CombatEffectSet.h"
#include "Types/SPSkillStructure.h"
#include "SkillUpgradeDataAsset.generated.h"

class UCombatEffect;
class UCombatHitArea;
class UPresentationStep;
class USkillActivation;
class USkillDataAsset;
class UTexture2D;

/** 스킬의 목록(효과, 연출, 발동 방식, 시전 시 조건)에서 한 줄을 어떻게 바꾸나. */
UENUM(BlueprintType)
enum class ESkillPartChangeType : uint8
{
	/** 새 줄을 넣는다. Target Name을 적으면 그 줄의 앞이나 뒤, 비우면 맨 끝. */
	Add UMETA(DisplayName = "Add"),

	/** Target Name의 줄을 새 줄로 바꾼다. 새 줄은 원래 이름을 그대로 가진다. */
	Replace UMETA(DisplayName = "Replace"),

	/** Target Name의 줄을 뺀다. */
	Remove UMETA(DisplayName = "Remove"),
};

/** 새 줄을 가리킨 줄의 어느 쪽에 넣나. */
UENUM(BlueprintType)
enum class ESkillPartPosition : uint8
{
	/** 가리킨 줄 바로 앞. */
	Before UMETA(DisplayName = "Before"),

	/** 가리킨 줄 바로 뒤. */
	After UMETA(DisplayName = "After"),
};

/** 기본 스킬의 수치를 어떻게 바꾸나. 최종 값 = (기본 + 더하기 합) x (1 + 곱하기 합). */
UENUM(BlueprintType)
enum class ESkillParamChangeType : uint8
{
	/** 더한다. 줄이려면 음수. */
	Add UMETA(DisplayName = "Add"),

	/** 0.1% 단위로 늘린다. 500 = +50%. 곱하기끼리는 합쳐서 한 번만 곱한다. */
	Multiply UMETA(DisplayName = "Multiply"),

	/** 이 값으로 정한다. 더하기와 곱하기는 무시한다. */
	Set UMETA(DisplayName = "Set"),
};

// 네 가지 목록이 같이 쓰는 칸
USTRUCT(BlueprintType)
struct FSkillPartChange
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Change")
	ESkillPartChangeType Type = ESkillPartChangeType::Add;

	// 기본 스킬에서 가리킬 줄의 이름. 다른 업그레이드가 넣은 줄은 가리킬 수 없다
	UPROPERTY(EditAnywhere, Category = "Change")
	FName TargetName;

	UPROPERTY(EditAnywhere, Category = "Change", meta = (EditCondition = "Type == ESkillPartChangeType::Add", EditConditionHides))
	ESkillPartPosition Position = ESkillPartPosition::After;
};

USTRUCT(BlueprintType)
struct FSkillEffectChange : public FSkillPartChange
{
	GENERATED_BODY()

	// 새 이름에는 업그레이드 이름을 앞에 붙인다 (예: Frost_Hit). 다른 업그레이드와 겹치지 않게 하기 위해
	UPROPERTY(EditAnywhere, Instanced, Category = "Change", meta = (EditCondition = "Type != ESkillPartChangeType::Remove", EditConditionHides))
	TObjectPtr<UCombatEffect> Effect;
};

USTRUCT(BlueprintType)
struct FSkillStepChange : public FSkillPartChange
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Instanced, Category = "Change", meta = (EditCondition = "Type != ESkillPartChangeType::Remove", EditConditionHides))
	TObjectPtr<UPresentationStep> Step;
};

USTRUCT(BlueprintType)
struct FSkillActivationChange : public FSkillPartChange
{
	GENERATED_BODY()

	// 비용, 쿨다운, 찍기 규칙은 발동 방식 안에 있어 통째로 바꾼다
	UPROPERTY(EditAnywhere, Instanced, Category = "Change", meta = (EditCondition = "Type != ESkillPartChangeType::Remove", EditConditionHides))
	TObjectPtr<USkillActivation> Activation;
};

USTRUCT(BlueprintType)
struct FSkillCastConditionChange : public FSkillPartChange
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Change", meta = (EditCondition = "Type != ESkillPartChangeType::Remove", EditConditionHides))
	FCombatCastCondition CastCondition;
};

USTRUCT(BlueprintType)
struct FSkillParamChange
{
	GENERATED_BODY()

	// 기본 스킬의 Params에 있는 이름
	UPROPERTY(EditAnywhere, Category = "Change")
	FName ParamName;

	UPROPERTY(EditAnywhere, Category = "Change")
	ESkillParamChangeType Type = ESkillParamChangeType::Add;

	UPROPERTY(EditAnywhere, Category = "Change")
	int32 Value = 0;
};

/**
 * 스킬 하나를 어떻게 고치나. 바뀌는 부분만 적고, 기본 스킬은 업그레이드를 모른다.
 * 여러 개를 합치는 규칙은 SkillUpgradeMerge에 있다. 게임 중에 내용이 바뀌지 않고 인스턴스를 만들지 않는다.
 */
UCLASS()
class SYNCHROPOST_API USkillUpgradeDataAsset : public UPrimaryDataAsset
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif

	// ======================================== PROPERTIES ========================================
public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Upgrade")
	TObjectPtr<USkillDataAsset> TargetSkill;

	// 이 업그레이드의 새 줄이 쓰는 수치. 기본 스킬에 있는 이름은 쓸 수 없다
	UPROPERTY(EditAnywhere, Category = "Upgrade|Params")
	TMap<FName, FSkillParam> NewParams;

	UPROPERTY(EditAnywhere, Category = "Upgrade|Params")
	TArray<FSkillParamChange> ParamChanges;

	UPROPERTY(EditAnywhere, Category = "Upgrade|Rules")
	TArray<FSkillActivationChange> ActivationChanges;

	UPROPERTY(EditAnywhere, Category = "Upgrade|Rules")
	TArray<FSkillCastConditionChange> CastConditionChanges;

	UPROPERTY(EditAnywhere, Category = "Upgrade|Rules")
	TArray<FSkillEffectChange> EffectChanges;

	// 비우면 그대로
	UPROPERTY(EditAnywhere, Instanced, Category = "Upgrade|Rules")
	TObjectPtr<UCombatHitArea> HitArea;

	// 분기 안쪽의 Step도 이름으로 가리킬 수 있다
	UPROPERTY(EditAnywhere, Category = "Upgrade|Presentation")
	TArray<FSkillStepChange> StepChanges;

	// 대본을 통째로 바꾼다. 비우면 그대로. Step Changes와 같이 쓰지 않는다
	UPROPERTY(EditAnywhere, Instanced, Category = "Upgrade|Presentation")
	TArray<TObjectPtr<UPresentationStep>> PresentationSteps;

	// 스킬의 이름을 바꾼다. 비우면 그대로
	UPROPERTY(EditAnywhere, Category = "Upgrade|Display")
	FText SkillName;

	// 비우면 그대로
	UPROPERTY(EditAnywhere, Category = "Upgrade|Display")
	TObjectPtr<UTexture2D> SkillIcon;
};

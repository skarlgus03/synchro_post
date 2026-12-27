#pragma once

#include "CoreMinimal.h"
#include "Skill/CombatIncident.h"
#include "AutoTrigger.generated.h"

class UCombatCondition;

/** 벌어진 일에서 내가 어느 쪽이어야 발동하나. "나" = 스킬 주인. */
UENUM(BlueprintType)
enum class ECombatIncidentRole : uint8
{
	/** 내가 당했을 때. 맞으면 반격, 내 턴이 끝나면 등. */
	Victim UMETA(DisplayName = "Victim"),

	/** 내가 일으켰을 때. 때릴 때마다 회복 등. */
	Instigator UMETA(DisplayName = "Instigator"),

	/** 누구에게 일어났든. 누구인지 가리려면 조건을 쓴다. */
	Any UMETA(DisplayName = "Any"),
};

/** 자동 발동의 기준. 맞는 범위를 펼치는 중심이고, 조건의 Target이다. */
UENUM(BlueprintType)
enum class EAutoTriggerCenter : uint8
{
	/** 나. 방향이 없으므로 맞는 범위를 돌릴 수 없다. */
	Self UMETA(DisplayName = "Self"),

	/** 당한 쪽. 죽었으면 죽은 칸. */
	Victim UMETA(DisplayName = "Victim"),

	/** 일으킨 쪽. 죽었으면 죽은 칸. 일으킨 유닛이 없으면 발동하지 않는다. */
	Instigator UMETA(DisplayName = "Instigator"),
};

/** 언제 저절로 발동하나. 스킬의 자동 발동이 쓰고, 상태이상도 같이 쓸 수 있게 스킬을 모른다. */
USTRUCT(BlueprintType)
struct SYNCHROPOST_API FAutoTrigger
{
	GENERATED_BODY()

	// 사건과 내 역할만 본다. 조건은 실행하기 직전에 따로 검사한다
	bool Matches(const FCombatIncident& Incident, const AActor* Me) const;

	// 기준 유닛과 그 칸. 없으면 false
	bool FindCenter(const FCombatIncident& Incident, AActor* Me, const AActor*& OutActor, FIntPoint& OutCoordinate) const;

	// 어떤 일이 벌어지면
	UPROPERTY(EditAnywhere, Category = "Trigger")
	ECombatIncidentType IncidentType = ECombatIncidentType::Damage;

	// 그 일에서 내가 어느 쪽일 때
	UPROPERTY(EditAnywhere, Category = "Trigger")
	ECombatIncidentRole MyRole = ECombatIncidentRole::Victim;

	// 어디를 중심으로
	UPROPERTY(EditAnywhere, Category = "Trigger")
	EAutoTriggerCenter Center = EAutoTriggerCenter::Self;

	// 비우면 항상. 대상(Target)은 위에서 고른 기준 유닛이다. 실행하기 직전에 한 번 검사하고, 거짓이면 비용·쿨다운·횟수를 쓰지 않는다
	UPROPERTY(EditAnywhere, Instanced, Category = "Trigger")
	TObjectPtr<UCombatCondition> Condition;
};

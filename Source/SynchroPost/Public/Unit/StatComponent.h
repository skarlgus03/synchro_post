#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Types/SynchroPostTypes.h"
#include "Types/SPGameplayTags.h"
#include "StatComponent.generated.h"

class UUnitStatDataAsset;
class UUnitDataAsset;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnHealthChanged, int32, NewHealth, const FSPHealthActionData&, ActionData);



UCLASS( ClassGroup=(Custom), meta=(BlueprintSpawnableComponent) )
class SYNCHROPOST_API UStatComponent : public UActorComponent
{
	GENERATED_BODY()

	// ========================================== EVENTS ==========================================
public:
	UPROPERTY(BlueprintAssignable, Category = "Unit Stat")
	FOnHealthChanged OnHealthChangedEvent;

	// ========================================= FUNCTIONS ========================================
public:
	// Sets default values for this component's properties
	UStatComponent();

	// Called every frame
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// 스탯 초기화
	void InitializeStats(const UUnitStatDataAsset* StatData, int32 Level);

	// 기믹 스탯을 유닛 데이터로 초기화하는 헬퍼 함수
	void InitializeGimmickStats(const UUnitDataAsset* UnitData);

	// 모든 스탯 업데이트
	void RefreshAllStats();

	// 체력 변화 적용
	FSPHealthActionData ApplyHealthChange(const FSPHealthActionData& ActionData);

	// 장비 모디파이어를 받아 저장합니다.
	UFUNCTION(BlueprintCallable, Category = "Stat")
	void SetSlotModifiers(const TArray<FStatModifierEntry>& NewModifiers);

	// 상태이상 모디파이어를 받아 저장합니다.
	UFUNCTION(BlueprintCallable, Category = "Stat")
	void AddStatusEffectModifiers(const TArray<FStatModifierEntry>& NewModifiers);

	// this를 소스로 가진 상태이상 모디파이어를 제거합니다.
	UFUNCTION(BlueprintCallable, Category = "Stat")
	void RemoveStatusEffectModifiers(UObject* Source);

	UFUNCTION(BlueprintCallable, Category = "Gimmick Stat")
	void ModifyGimmickStat(FGameplayTag StatTag, int32 Delta);

	UFUNCTION(BlueprintCallable, Category = "Unit Stat")
	int32 GetStat(FGameplayTag StatTag) const;

	UFUNCTION(BlueprintCallable, Category = "Unit Stat")
	int32 GetResistance(FGameplayTag StatTag) const;

	UFUNCTION(BlueprintCallable, Category = "Unit Stat")
	int32 GetCurrentHealth() const { return CurrentHealth; }

	UFUNCTION(BlueprintCallable, Category = "Gimmick Stat")
	int32 GetGimmickStat(FGameplayTag StatTag) const;

protected:
	// Called when the game starts
	virtual void BeginPlay() override;

	UFUNCTION()
	void OnRep_CurrentHealth();

	// 유닛 스탯 데이터로 초기화하는 헬퍼 함수
	void InitializeStatsFromUnitStatData(const UUnitStatDataAsset* StatData);

	// 슬롯 레벨로 초기화하는 헬퍼 함수
	void InitializeStatsFromLevel(int32 Level);

	void InitializeResistancesFromUnitStatData(const UUnitStatDataAsset* StatData);

	// 기본 값으로 초기화하는 헬퍼 함수
	void InitializeStatsToGlobalBaseValue();

	// 방어력 배율 (1 = 감소 없음). 물리/마법 피해가 아니면 1
	float GetDefenseMultiplier(const FGameplayTagContainer& Tags, const FPenetrationData& Penetration) const;

	// 저항 배율. 태그마다 (1 - 저항)을 곱한다. 태그 하나당 0 밑으로 안 내려감 (0 = 면역)
	float GetResistanceMultiplier(const FGameplayTagContainer& Tags) const;

	void UpdateCachedStatModifier();

	FSPHealthActionData ApplyDamage(FSPHealthActionData ActionData);

	FSPHealthActionData ApplyHeal(FSPHealthActionData HealData);

	// ======================================== PROPERTIES ========================================
protected:
	// 스탯 맵
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Unit Stat")
	TMap<FGameplayTag, FUnitStat> StatMap;

	// 저항 수치 (없으면 0으로 간주)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Unit Stat")
	TMap<FGameplayTag, int32> Resistances;

	// 기믹 스탯 맵
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Unit Stat")
	TMap<FGameplayTag, int32> GimmickStatMap;

	// ===== 캐싱용 스탯 모디파이어 배열 =====

	// UnitSlot에서 받아온 FStatModifierEntry 배열 캐싱용
	UPROPERTY()
	TArray<FStatModifierEntry> SlotStatModifiers;

	// 상태이상으로 인한 FStatModifierEntry 배열 캐싱용
	UPROPERTY()
	TArray<FStatModifierEntry> StatusEffectModifiers;

	UPROPERTY(ReplicatedUsing = OnRep_CurrentHealth, BlueprintReadOnly, Category = "Unit Stat")
	int32 CurrentHealth = 0;

	// 현재 적용중인 스탯 데이터 에셋
	UPROPERTY(BlueprintReadOnly, Category = "Unit Stat")
	TObjectPtr<const UUnitStatDataAsset> CurrentStatData;

	TObjectPtr<class AUnit> OwnerUnit;
};

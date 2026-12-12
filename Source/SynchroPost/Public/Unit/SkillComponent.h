#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Types/SPSkillStructure.h"
#include "SkillComponent.generated.h"


class USkillBase;
class USkillDataAsset;
class UUnitDataAsset;
class AUnit;
class UStateComponent;
class UTurnManager;
class UUnitStatDataAsset;

DECLARE_MULTICAST_DELEGATE_OneParam(FOnSkillCue, FGameplayTag /*CueTag*/);
DECLARE_MULTICAST_DELEGATE(FOnSkillEntriesChanged);
DECLARE_MULTICAST_DELEGATE(FOnSkillCooldownsChanged);


UCLASS( ClassGroup=(Custom), meta=(BlueprintSpawnableComponent) )
class SYNCHROPOST_API USkillComponent : public UActorComponent
{
	GENERATED_BODY()

	// ========================================== EVENTS ==========================================
public:
	FOnSkillCue OnSkillCueEvent;
	FOnSkillEntriesChanged OnSkillEntriesChangedEvent;
	FOnSkillCooldownsChanged OnSkillCooldownsChangedEvent;

	// ========================================= FUNCTIONS ========================================
public:
	// Sets default values for this component's properties
	USkillComponent();

	// Replication
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// Initialize the skill component with the provided unit data asset
	void InitializeSkillComponent(const UUnitDataAsset* UnitDataAsset);

	UFUNCTION(BlueprintCallable, Category = "Skill")
	USkillBase* FindSkillByTag(const FGameplayTag& SkillSlotTag) const;

	const TArray<FSkillEntry>& GetSkillEntries() const { return SkillEntries; }
	int32 GetRemainingCooldownTurns(const FGameplayTag& SkillSlotTag) const;

	// 서버의 스킬 인스턴스로 판정한다. 클라이언트 UI는 GetRemainingCooldownTurns로 복제된 쿨다운을 읽는다.
	bool CanExecuteSkill(const FGameplayTag& SkillSlotTag) const;
	bool CanExecuteSkill(const FGameplayTag& SkillSlotTag, const FSkillExecutionContext& Context) const;

	UFUNCTION(BlueprintCallable, Category = "Skill")
	bool ExecuteSkill(const FGameplayTag& SkillSlotTag, const FSkillTargetData& Target);

	// Get the tiles that are within the skill's range.
	UFUNCTION(BlueprintCallable, Category = "Skill")
	TArray<FIntPoint> GetSkillRangeTiles(const FGameplayTag& SkillSlotTag) const;

	// Get the valid target tiles for the skill.
	UFUNCTION(BlueprintCallable, Category = "Skill")
	TArray<FIntPoint> GetValidTargetTiles(const FGameplayTag& SkillSlotTag) const;

	// Get the tiles that will be affected by the skill when targeting a specific tile.
	UFUNCTION(BlueprintCallable, Category = "Skill")
	TArray<FIntPoint> GetAffectedTiles(const FGameplayTag& SkillSlotTag, const FIntPoint& TargetCoord) const;

	/*
	* 이 DA의 스킬 인스턴스를 찾고 없으면 생성한다. 서버,클라가 각자 로컬로 생성한다.
	* 슬롯 기본 스킬, 덮어쓰기 스킬, 연출이 받은 스킬 모두 이 입구를 거친다.
	*/
	USkillBase* GetOrCreateInstance(USkillDataAsset* SkillAsset);

	FORCEINLINE const FSkillResource* FindResource(const FGameplayTag& ResourceTag) const
	{
		return CurrentResources.FindByPredicate(
			[&ResourceTag](const FSkillResource& Res)
			{
				return Res.ResourceTag == ResourceTag;
			});
	}

	FORCEINLINE FSkillResource* FindResource(const FGameplayTag& ResourceTag)
	{
		return CurrentResources.FindByPredicate(
			[&ResourceTag](FSkillResource& Res)
			{
				return Res.ResourceTag == ResourceTag;
			});
	}

	UFUNCTION()
	void HandleUnitTurnStart(AUnit* Unit);

	UFUNCTION()
	void HandleUnitTurnEnd(AUnit* Unit);

	void ReduceCooldownsByOneTurn();

	// SkillCue 를 브로드캐스트하는 함수. (AnimNotify_SkillCue에서 호출)
	void BroadcastSkillCue(FGameplayTag CueTag) { OnSkillCueEvent.Broadcast(CueTag); }

	// Getter

	UFUNCTION(BlueprintCallable, Category = "Skill")
	FSkillData GetSkillData(const FGameplayTag& SkillSlotTag) const;

protected:
	// Called when the game starts
	virtual void BeginPlay() override;

	UFUNCTION()
	void OnRep_CurrentResources();

	bool HasEnoughResource(const FGameplayTag& ResourceTag, int32 RequireValue) const;

	bool CheckCommonState() const;

	UFUNCTION(BlueprintCallable, Category = "Skill")
	FGameplayTagContainer GetSiblingStateTag() const;

	UFUNCTION(BlueprintCallable, Category = "Skill")
	FSkillExecutionContext BuildExecutionContext() const;

	UFUNCTION(BlueprintCallable, Category = "Skill")
	void ConsumeResource(const FGameplayTag& ResourceTag, int32 Amount);

	/*자원을 스탯 최대치로 채움*/
	void RefillResource();

	void RebuildMaxResources();

private:
	void S_RefreshSkillCooldowns();

	UFUNCTION()
	void OnRep_SkillCooldowns();

	// ======================================== PROPERTIES ========================================
protected:
	UPROPERTY()
	TArray<FSkillEntry> SkillEntries;

	UPROPERTY()
	TMap<TObjectPtr<USkillDataAsset>, TObjectPtr<USkillBase>> SkillInstanceByAsset;

	UPROPERTY()
	TObjectPtr<AUnit> OwnerUnit;

	UPROPERTY()
	TObjectPtr<UStateComponent> CachedStateComponent;

	UPROPERTY()
	TObjectPtr<UTurnManager> CachedTurnManager;

	// Resource management
	UPROPERTY(ReplicatedUsing = OnRep_CurrentResources)
	TArray<FSkillResource> CurrentResources;

	UPROPERTY()
	TArray<FSkillResource> MaxResources;

	UPROPERTY()
	TObjectPtr<UUnitStatDataAsset> CachedUnitStatData;

private:
	UPROPERTY(ReplicatedUsing = OnRep_SkillCooldowns)
	TArray<FSkillCooldown> SkillCooldowns;
};

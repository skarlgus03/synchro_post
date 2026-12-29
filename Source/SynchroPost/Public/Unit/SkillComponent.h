#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Types/SPSkillStructure.h"
#include "SkillComponent.generated.h"


class USkillInstance;
class USkillDataAsset;
class USkillUpgradeDataAsset;
class UUnitDataAsset;
class AUnit;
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

	// 이 유닛의 모든 스킬에 걸린 업그레이드를 이 목록으로 바꾸고 다시 합친다. 서버와 클라가 각자 부른다.
	// 유닛 데이터보다 먼저 와도 기억해 두었다가 스킬을 만들 때 넣는다.
	// 서버가 행동을 처리하는 중이면 뒤따르는 자동 발동까지 끝난 뒤에 합친다
	void SetSkillUpgrades(const TArray<TObjectPtr<const USkillUpgradeDataAsset>>& NewUpgrades);

	USkillInstance* FindSkillByTag(const FGameplayTag& SkillSlotTag) const;

	const TArray<FSkillEntry>& GetSkillEntries() const { return SkillEntries; }

	// 자동 발동의 순서. 엔트리는 DA의 맵에 적은 순서라 슬롯 순서와 다를 수 있다. 두 슬롯에 같은 스킬이 있으면 한 번만 나온다
	TArray<USkillInstance*> GetSkillsInSlotOrder() const;

	// 수동 발동 방식의 남은 쿨다운
	int32 GetRemainingCooldownTurns(const FGameplayTag& SkillSlotTag) const;

	// 수동 발동 방식의 상태·쿨다운·비용을 서버의 스킬 인스턴스로 판정한다. 클라이언트 UI는 GetRemainingCooldownTurns로 복제된 쿨다운을 읽는다.
	bool CanExecuteSkill(const FGameplayTag& SkillSlotTag) const;

	// 서버 전용. 수동 발동 방식으로 쓴다
	bool ExecuteSkill(const FGameplayTag& SkillSlotTag, const FSkillTargetData& Target);

	// === 수동 조준 (클라 미리보기용). 없는 슬롯이면 빈 목록 ===

	int32 GetSelectionCount(const FGameplayTag& SkillSlotTag) const;
	TArray<FIntPoint> GetSkillRangeTiles(const FGameplayTag& SkillSlotTag) const;
	TArray<FIntPoint> GetSelectableTiles(const FGameplayTag& SkillSlotTag) const;
	TArray<FIntPoint> GetAffectedTiles(const FGameplayTag& SkillSlotTag, const FIntPoint& Center) const;

	/*
	* 이 DA의 스킬 인스턴스를 찾고 없으면 생성한다. 서버,클라가 각자 로컬로 생성한다.
	* 슬롯 기본 스킬, 덮어쓰기 스킬, 연출이 받은 스킬 모두 이 입구를 거친다.
	*/
	USkillInstance* GetOrCreateInstance(USkillDataAsset* SkillAsset);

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

	// 스킬 인스턴스의 쿨다운이 바뀌었다. 클라가 볼 값을 다시 만든다
	void S_RefreshSkillCooldowns();

	bool HasEnoughResource(const FGameplayTag& ResourceTag, int32 RequireValue) const;
	void S_ConsumeResource(const FGameplayTag& ResourceTag, int32 Amount);

	// SkillCue 를 브로드캐스트하는 함수. (AnimNotify_SkillCue에서 호출)
	void BroadcastSkillCue(FGameplayTag CueTag) { OnSkillCueEvent.Broadcast(CueTag); }

protected:
	// Called when the game starts
	virtual void BeginPlay() override;

	UFUNCTION()
	void OnRep_CurrentResources();

	/*자원을 스탯 최대치로 채움*/
	void RefillResource();

	void RebuildMaxResources();

private:
	UFUNCTION()
	void OnRep_SkillCooldowns();

	void ApplySkillUpgrades();
	void HandleActionFinished();

	// ======================================== PROPERTIES ========================================
protected:
	UPROPERTY()
	TArray<FSkillEntry> SkillEntries;

	UPROPERTY()
	TMap<TObjectPtr<USkillDataAsset>, TObjectPtr<USkillInstance>> SkillInstanceByAsset;

	UPROPERTY()
	TObjectPtr<AUnit> OwnerUnit;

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

	// 슬롯이 넘겨준 목록. 복제는 슬롯이 한다 (UUnitSlot::SkillUpgrades)
	UPROPERTY(Transient)
	TArray<TObjectPtr<const USkillUpgradeDataAsset>> SkillUpgrades;

	// 유효하면 행동이 끝나기를 기다리는 중
	FDelegateHandle ActionFinishedHandle;
};

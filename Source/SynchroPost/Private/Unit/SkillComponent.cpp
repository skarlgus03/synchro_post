
#include "Unit/SkillComponent.h"
#include "Algo/StableSort.h"
#include "Skill/SkillInstance.h"
#include "Unit/UnitDataAsset.h"
#include "Unit/UnitStatDataAsset.h"
#include "Net/UnrealNetwork.h"
#include "Skill/SkillDataAsset.h"
#include "Skill/SkillActivation.h"
#include "Skill/SkillUpgradeDataAsset.h"
#include "Unit/StatComponent.h"
#include "Framework/TurnManager.h"
#include "Framework/CombatEventComponent.h"
#include "Unit/Unit.h"
#include "SynchroPost.h"
#include "Types/SPGameplayTags.h"

// Sets default values for this component's properties
USkillComponent::USkillComponent()
{
	PrimaryComponentTick.bCanEverTick = false;

	SetIsReplicatedByDefault(true);

}

// Called when the game starts
void USkillComponent::BeginPlay()
{
	Super::BeginPlay();

	OwnerUnit = Cast<AUnit>(GetOwner());
}


void USkillComponent::InitializeSkillComponent(const UUnitDataAsset* UnitDataAsset)
{
	if (UnitDataAsset == nullptr)
	{
		UE_LOG(LogTemp, Warning, TEXT("USkillComponent::InitializeSkillComponent - UnitDataAsset is null."));
		return;
	}

	SkillEntries.Empty();
	CurrentResources.Empty();
	SkillInstanceByAsset.Empty();

	for (const auto& Pair : UnitDataAsset->SkillDataAssetMap)
	{
		const FGameplayTag& SkillSlotTag = Pair.Key;
		USkillDataAsset* SkillDataAsset = Pair.Value;

		if (SkillDataAsset == nullptr)
		{
			UE_LOG(LogTemp, Warning, TEXT("USkillComponent::InitializeSkillComponent - SkillDataAsset is null for tag: %s"), *SkillSlotTag.ToString());
			continue;
		}

		// Create the skill instance
		USkillInstance* SkillInstance = GetOrCreateInstance(SkillDataAsset);
		if (SkillInstance)
		{
			FSkillEntry& Entry = SkillEntries.AddDefaulted_GetRef();
			Entry.SkillSlotTag = SkillSlotTag;
			Entry.Skill = SkillInstance;
		}
				
	}


	if (UnitDataAsset->UnitStatData)
	{
		CachedUnitStatData = UnitDataAsset->UnitStatData;
		for (const FSkillResource& Resource : UnitDataAsset->UnitStatData->SkillResources)
		{
			CurrentResources.Add(Resource);
		}
	}

	S_RefreshSkillCooldowns();
	OnSkillEntriesChangedEvent.Broadcast();
}

void USkillComponent::SetSkillUpgrades(const TArray<TObjectPtr<const USkillUpgradeDataAsset>>& NewUpgrades)
{
	if (SkillUpgrades == NewUpgrades)
	{
		return;
	}
	SkillUpgrades = NewUpgrades;

	const AUnit* Unit = Cast<AUnit>(GetOwner());
	UCombatEventComponent* EventComp = Unit != nullptr ? Unit->GetCombatEventComponent() : nullptr;
	if (EventComp == nullptr || EventComp->IsInAction() == false)
	{
		ApplySkillUpgrades();
		return;
	}
	// 나중에 묶인 것이 먼저 불리므로 (MulticastDelegateBase.h Broadcast) 턴 매니저가 다음 턴을 시작하기 전에 합쳐진다
	if (ActionFinishedHandle.IsValid() == false)
	{
		ActionFinishedHandle = EventComp->OnActionFinishedEvent.AddUObject(this, &USkillComponent::HandleActionFinished);
	}
}

void USkillComponent::HandleActionFinished()
{
	const AUnit* Unit = Cast<AUnit>(GetOwner());
	if (UCombatEventComponent* EventComp = Unit != nullptr ? Unit->GetCombatEventComponent() : nullptr)
	{
		EventComp->OnActionFinishedEvent.Remove(ActionFinishedHandle);
	}
	ActionFinishedHandle.Reset();
	ApplySkillUpgrades();
}

void USkillComponent::ApplySkillUpgrades()
{
	for (const TPair<TObjectPtr<USkillDataAsset>, TObjectPtr<USkillInstance>>& Pair : SkillInstanceByAsset)
	{
		if (Pair.Value != nullptr)
		{
			Pair.Value->ApplyUpgrades(SkillUpgrades);
		}
	}
	OnSkillEntriesChangedEvent.Broadcast();
}

TArray<USkillInstance*> USkillComponent::GetSkillsInSlotOrder() const
{
	const TArray<FGameplayTag> SlotOrder = {
		SPTags::Skill::Slot::Unit::Passive,
		SPTags::Skill::Slot::Unit::Skill1,
		SPTags::Skill::Slot::Unit::Skill2,
		SPTags::Skill::Slot::Unit::Skill3,
		SPTags::Skill::Slot::Unit::Ultimate };

	TArray<FSkillEntry> SortedEntries = SkillEntries;
	// 목록에 없는 슬롯은 맨 뒤 (INDEX_NONE을 부호 없는 수로 바꾸면 가장 크다)
	Algo::StableSortBy(SortedEntries, [&SlotOrder](const FSkillEntry& Entry)
	{
		return static_cast<uint32>(SlotOrder.IndexOfByKey(Entry.SkillSlotTag));
	});

	TArray<USkillInstance*> Result;
	for (const FSkillEntry& Entry : SortedEntries)
	{
		if (Entry.Skill != nullptr)
		{
			Result.AddUnique(Entry.Skill);
		}
	}
	return Result;
}

int32 USkillComponent::GetRemainingCooldownTurns(const FGameplayTag& SkillSlotTag) const
{
	const FSkillEntry* Entry = SkillEntries.FindByPredicate([&SkillSlotTag](const FSkillEntry& SkillEntry)
	{
		return SkillEntry.SkillSlotTag == SkillSlotTag;
	});
	if (Entry == nullptr || Entry->Skill == nullptr)
	{
		return 0;
	}

	const USkillActivation_Manual* Manual = Entry->Skill->GetManualActivation();
	if (Manual == nullptr)
	{
		return 0;
	}

	const USkillDataAsset* SkillAsset = Entry->Skill->GetSkillAsset();
	const FSkillCooldown* Cooldown = SkillCooldowns.FindByPredicate([SkillAsset, Manual](const FSkillCooldown& SkillCooldown)
	{
		return SkillCooldown.SkillAsset.Get() == SkillAsset && SkillCooldown.ActivationLabel == Manual->Label;
	});
	return Cooldown != nullptr ? Cooldown->RemainingTurns : 0;
}

USkillInstance* USkillComponent::FindSkillByTag(const FGameplayTag& SkillSlotTag) const
{
	
	for (const FSkillEntry& Entry : SkillEntries)
	{
		if (Entry.SkillSlotTag == SkillSlotTag)
		{
			// 태그는 맞는데 객체가 비어 있는 경우를 조용히 넘기지 않는다.
			// (이 침묵이 클라 연출 누락 버그의 진단을 며칠 늦췄다)
			if (Entry.Skill == nullptr)
			{
				UE_LOG(LogTemp, Error, TEXT("[Skill] 엔트리는 있으나 Skill이 null | Owner=%s Auth=%d Tag=%s"),
					*GetNameSafe(GetOwner()),
					GetOwnerRole() == ROLE_Authority ? 1 : 0,
					*SkillSlotTag.ToString());
			}
			return Entry.Skill;
		}
	}

	UE_LOG(LogTemp, Warning, TEXT("[Skill] FindSkillByTag 실패 - 엔트리 없음 | Owner=%s Auth=%d Tag=%s (보유 %d개)"),
		*GetNameSafe(GetOwner()),
		GetOwnerRole() == ROLE_Authority ? 1 : 0,
		*SkillSlotTag.ToString(),
		SkillEntries.Num());
	return nullptr;
}

bool USkillComponent::CanExecuteSkill(const FGameplayTag& SkillSlotTag) const
{
	const USkillInstance* Skill = FindSkillByTag(SkillSlotTag);
	const USkillActivation_Manual* Manual = Skill != nullptr ? Skill->GetManualActivation() : nullptr;
	return Manual != nullptr && Skill->S_CanActivate(*Manual);
}

bool USkillComponent::ExecuteSkill(const FGameplayTag& SkillSlotTag, const FSkillTargetData& Target)
{
	if (GetOwnerRole() != ROLE_Authority)
	{
		UE_LOG(LogSP, Warning, TEXT("[Skill] 서버가 아닌 곳에서 실행 시도 | Owner=%s"), *GetNameSafe(GetOwner()));
		return false;
	}

	USkillInstance* Skill = FindSkillByTag(SkillSlotTag);
	if (Skill == nullptr)
	{
		return false;
	}

	{
		// 스킬을 하나의 액션으로 묶기
		FCombatActionScope ActionScope(OwnerUnit ? OwnerUnit->GetCombatEventComponent() : nullptr);
		if (Skill->S_ExecuteManual(Target) == false)
		{
			UE_LOG(LogSP, Warning, TEXT("[Skill] 실행 거부 | Owner=%s 슬롯=%s 찍은 칸=%d개"),
				*GetNameSafe(GetOwner()), *SkillSlotTag.ToString(), Target.SelectedTiles.Num());
			return false;
		}
	}

	if (UTurnManager* Turns = GetWorld()->GetSubsystem<UTurnManager>())
	{
		Turns->S_FinishTurnIfDead(OwnerUnit);
	}
	return true;
}

int32 USkillComponent::GetSelectionCount(const FGameplayTag& SkillSlotTag) const
{
	const USkillInstance* Skill = FindSkillByTag(SkillSlotTag);
	return Skill != nullptr ? Skill->GetSelectionCount() : 1;
}

TArray<FIntPoint> USkillComponent::GetSkillRangeTiles(const FGameplayTag& SkillSlotTag) const
{
	const USkillInstance* Skill = FindSkillByTag(SkillSlotTag);
	return Skill != nullptr ? Skill->GetRangeTiles() : TArray<FIntPoint>();
}

TArray<FIntPoint> USkillComponent::GetSelectableTiles(const FGameplayTag& SkillSlotTag) const
{
	const USkillInstance* Skill = FindSkillByTag(SkillSlotTag);
	return Skill != nullptr ? Skill->GetSelectableTiles() : TArray<FIntPoint>();
}

TArray<FIntPoint> USkillComponent::GetAffectedTiles(const FGameplayTag& SkillSlotTag, const FIntPoint& Center) const
{
	const USkillInstance* Skill = FindSkillByTag(SkillSlotTag);
	return Skill != nullptr ? Skill->GetAffectedTiles(Center) : TArray<FIntPoint>();
}

USkillInstance* USkillComponent::GetOrCreateInstance(USkillDataAsset* SkillAsset)
{
	if (SkillAsset == nullptr)
	{
		UE_LOG(LogSP, Warning, TEXT("[Skill] 인스턴스 생성 실패: DA 없음 | Owner=%s"), *GetNameSafe(GetOwner()));
		return nullptr;
	}

	if (TObjectPtr<USkillInstance>* Found = SkillInstanceByAsset.Find(SkillAsset))
	{
		return *Found;
	}

	USkillInstance* Instance = NewObject<USkillInstance>(this);
	Instance->InitializeSkill(SkillAsset, this);
	Instance->ApplyUpgrades(SkillUpgrades);
	SkillInstanceByAsset.Add(SkillAsset, Instance);
	return Instance;
}

void USkillComponent::HandleUnitTurnStart(AUnit* Unit)
{
	if (Unit == OwnerUnit)
	{
		RefillResource();
	}
}

void USkillComponent::HandleUnitTurnEnd(AUnit* Unit)
{
	if (Unit == OwnerUnit)
	{
		ReduceCooldownsByOneTurn();
	}
}

void USkillComponent::ReduceCooldownsByOneTurn()
{
	if (GetOwnerRole() != ROLE_Authority)
	{
		return;
	}
	for (const TPair<TObjectPtr<USkillDataAsset>, TObjectPtr<USkillInstance>>& Pair : SkillInstanceByAsset)
	{
		if (Pair.Value)
		{
			Pair.Value->S_ReduceCooldownsByOneTurn();
		}
	}
	S_RefreshSkillCooldowns();
}

void USkillComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(USkillComponent, CurrentResources);
	DOREPLIFETIME(USkillComponent, SkillCooldowns);
}

void USkillComponent::OnRep_CurrentResources()
{
}

bool USkillComponent::HasEnoughResource(const FGameplayTag& ResourceTag, int32 RequireValue) const
{
	if (const FSkillResource* Found = FindResource(ResourceTag))
	{
		return Found->Value >= RequireValue;
	}
	return false;
}

void USkillComponent::S_ConsumeResource(const FGameplayTag& ResourceTag, int32 Amount)
{
	if (GetOwnerRole() != ROLE_Authority)
	{
		return;
	}
	if (FSkillResource* Found = FindResource(ResourceTag))
	{
		Found->Value = FMath::Max(0, Found->Value - Amount);
	}
}

void USkillComponent::RefillResource()
{
	if (GetOwnerRole() != ROLE_Authority)
	{
		return;
	}

	const UStatComponent* StatComp = OwnerUnit ? OwnerUnit->GetStatComponent() : nullptr;
	if (StatComp == nullptr)
	{
		return;
	}

	RebuildMaxResources();
	CurrentResources = MaxResources;
}

void USkillComponent::RebuildMaxResources()
{
	MaxResources.Reset();
	if (CachedUnitStatData)
	{
		MaxResources = CachedUnitStatData->SkillResources;
	}
}

void USkillComponent::S_RefreshSkillCooldowns()
{
	if (GetOwnerRole() != ROLE_Authority)
	{
		return;
	}

	TArray<FSkillCooldown> UpdatedCooldowns;
	for (const auto& [SkillAsset, Skill] : SkillInstanceByAsset)
	{
		if (Skill == nullptr)
		{
			continue;
		}
		for (const TPair<FName, int32>& Pair : Skill->GetRemainingTurnsByLabel())
		{
			FSkillCooldown& Cooldown = UpdatedCooldowns.AddDefaulted_GetRef();
			Cooldown.SkillAsset = SkillAsset;
			Cooldown.ActivationLabel = Pair.Key;
			Cooldown.RemainingTurns = Pair.Value;
		}
	}

	if (SkillCooldowns != UpdatedCooldowns)
	{
		SkillCooldowns = MoveTemp(UpdatedCooldowns);
		OnRep_SkillCooldowns();
	}
}

void USkillComponent::OnRep_SkillCooldowns()
{
	OnSkillCooldownsChangedEvent.Broadcast();
}



#include "Unit/StatComponent.h"
#include "Unit/UnitDataAsset.h"
#include "FrameWork/SynchroPostSettings.h"
#include "UObject/UObjectGlobals.h"
#include "Unit/UnitResistanceDataAsset.h"
#include "Net/UnrealNetwork.h"
#include "Unit/Unit.h"
#include "Slot/UnitSlot.h"
#include "Math/DamageMath.h"



static constexpr int32 GimmickStatDefault = 1;
static constexpr int32 GimmickStatMin = 1;
static constexpr int32 GimmickStatMax = 10;

// Sets default values for this component's properties
UStatComponent::UStatComponent()
{
	// 틱 필요없어
	PrimaryComponentTick.bCanEverTick = false;

	// 네트워크 복제 필요함
	SetIsReplicatedByDefault(true);
}

// Called when the game starts
void UStatComponent::BeginPlay()
{
	Super::BeginPlay();
		
	OwnerUnit = Cast<AUnit>(GetOwner());
}

// Called every frame
void UStatComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	// ...
}

void UStatComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(UStatComponent, CurrentHealth);
}

void UStatComponent::InitializeStats(const UUnitStatDataAsset* StatData, int32 Level)
{
	InitializeStatsToGlobalBaseValue();
	InitializeStatsFromUnitStatData(StatData);
	InitializeStatsFromLevel(Level);
	InitializeResistancesFromUnitStatData(StatData);
	RefreshAllStats();
}


void UStatComponent::InitializeStatsFromUnitStatData(const UUnitStatDataAsset* StatData)
{
	if (StatData == nullptr)
	{
		return;
	}

	CurrentStatData = StatData;

	for (const auto& Pair : StatData->BaseStats)
	{
		StatMap.FindOrAdd(Pair.Key).UnitBaseValue = Pair.Value;
	}
}

void UStatComponent::InitializeStatsFromLevel(int32 Level)
{
	if (CurrentStatData == nullptr)
	{
		UE_LOG(LogTemp, Warning, TEXT("CurrentStatData is null."));
		return;
	}

	if (Level <= 1)
	{
		return;
	}

	for (const auto& Pair : CurrentStatData->StatIncrements)
	{
		if (FUnitStat* TargetStat = StatMap.Find(Pair.Key))
		{
			TargetStat->UnitBaseValue += Pair.Value * (Level - 1);
		}
	}
}

void UStatComponent::InitializeResistancesFromUnitStatData(const UUnitStatDataAsset* StatData)
{
	Resistances.Empty();

	if (StatData == nullptr)
	{
		UE_LOG(LogTemp, Warning, TEXT("StatData is null."));
		return;
	}
	if (StatData->ResistanceData == nullptr)
	{
		UE_LOG(LogTemp, Warning, TEXT("ResistanceData is null in the provided StatData."));
		return;
	}
	for (const auto& Pair : StatData->ResistanceData->ResistanceMap)
	{
		Resistances.Add(Pair.Key, Pair.Value);
	}
}

void UStatComponent::InitializeStatsToGlobalBaseValue()
{
	StatMap.Empty();

	if (const USynchroPostSettings* Settings = GetDefault<USynchroPostSettings>())
	{
		// SoftObjectPtr이므로 안전하게 로드해서 사용
		if (UUnitStatDataAsset* SharedData = Settings->BaseStatDefaultData.LoadSynchronous())
		{
			for (const auto& Pair : SharedData->BaseStats)
			{
				FUnitStat NewStat;
				NewStat.UnitBaseValue = Pair.Value;
				StatMap.Add(Pair.Key, NewStat);
			}
		}
		else
		{
			UE_LOG(LogTemp, Warning, TEXT("BaseStatDataAsset is null. please check Project Settings"));
		}
	}
}

void UStatComponent::InitializeGimmickStats(const UUnitDataAsset* UnitData)
{
	GimmickStatMap.Reset();
	if (UnitData == nullptr)
	{
		return;
	}

	for (const auto& Pair : UnitData->GimmickStats)
	{
		GimmickStatMap.Add(Pair.Key, FMath::Clamp(Pair.Value, GimmickStatMin, GimmickStatMax));
	}
}


float UStatComponent::GetDefenseMultiplier(const FGameplayTagContainer& Tags, const FPenetrationData& Penetration) const
{
	int32 Defense = 0;
	int32 Flat = 0;
	int32 Percent = 0;

	if (Tags.HasTag(SPTags::Action::Damage::Physical))
	{
		Defense = GetStat(SPTags::Stat::Combat::Primary::DefPhysical);
		Flat = Penetration.PhysicalFlat;
		Percent = Penetration.PhysicalPercent;
	}
	else if (Tags.HasTag(SPTags::Action::Damage::Magic))
	{
		Defense = GetStat(SPTags::Stat::Combat::Primary::DefMagic);
		Flat = Penetration.MagicalFlat;
		Percent = Penetration.MagicalPercent;
	}
	else
	{
		return 1.f; // 고정 피해 등은 방어 무시
	}

	return StatMath::DefenseToMultiplier(StatMath::EffectiveDefense(Defense, Flat, Percent));
}

float UStatComponent::GetResistanceMultiplier(const FGameplayTagContainer& Tags) const
{
	float Multiplier = 1.f;
	for (const FGameplayTag& Tag : Tags)
	{
		const int32 Resistance = GetResistance(Tag);
		if (Resistance != 0)
		{
			// 저항 100% 초과가 피해를 회복으로 뒤집지 않게 0에서 막는다. 음수(약점)는 1 초과 허용
			Multiplier *= StatMath::ResistanceToMultiplier(Resistance);
		}
	}
	return Multiplier;
}

void UStatComponent::UpdateCachedStatModifier()
{
	for (auto& Pair : StatMap)
	{
		Pair.Value.CachedModifier = FCachedStatModifier();
	}

	TArray<FStatModifierEntry> AllModifiers = SlotStatModifiers; 
	AllModifiers.Append(StatusEffectModifiers); 

	GimmickModifierByTag.Reset();
	ResistanceModifierByTag.Reset();

	for (const FStatModifierEntry& ModifierEntry : AllModifiers)
	{
		const FStatModifier& Modifier = ModifierEntry.StatModifier;
		switch (GetModifierTarget(Modifier.StatTag))
		{
		case EStatModifierTarget::Gimmick:
			GimmickModifierByTag.FindOrAdd(Modifier.StatTag) += Modifier.FlatValue;
			break;
		case EStatModifierTarget::Resistance:
			ResistanceModifierByTag.FindOrAdd(Modifier.StatTag) += Modifier.PercentValue;	// %p
			break;
		case EStatModifierTarget::Stat:
			if (FUnitStat* TargetStat = StatMap.Find(Modifier.StatTag))
			{
				TargetStat->CachedModifier.FlatValue += Modifier.FlatValue;
				TargetStat->CachedModifier.PercentValue += Modifier.PercentValue;
			}
			break;
		}
	}
}

EStatModifierTarget UStatComponent::GetModifierTarget(const FGameplayTag& StatTag)
{
	// 둘 다 네이티브 태그의 부모라 항상 있다 (SPGameplayTags.cpp)
	static const FGameplayTag GimmickRootTag = FGameplayTag::RequestGameplayTag(TEXT("Stat.Gimmick"));
	static const FGameplayTag TraitRootTag = FGameplayTag::RequestGameplayTag(TEXT("Trait"));

	if (StatTag.MatchesTag(GimmickRootTag))
	{
		return EStatModifierTarget::Gimmick;
	}
	if (StatTag.MatchesTag(TraitRootTag))
	{
		return EStatModifierTarget::Resistance;
	}
	return EStatModifierTarget::Stat;
}

void UStatComponent::OnRep_CurrentHealth()
{
	UE_LOG(LogTemp, Warning, TEXT("[NET] OnRep_Health: %d"), CurrentHealth);
	OnHealthChangedEvent.Broadcast(CurrentHealth, FSPHealthActionData());
}

void UStatComponent::RefreshAllStats()
{
	const int32 OldMaxHealth = GetStat(SPTags::Stat::Combat::Primary::MaxHealth);

	UpdateCachedStatModifier();

	for (auto& Pair : StatMap)
	{
		Pair.Value.UpdateFinalValue();
	}

	const int32 NewMaxHealth = GetStat(SPTags::Stat::Combat::Primary::MaxHealth);

	// 클라에서 최대 체력 차이를 더하면 재접속이나 장비 복제 때 이미 받은 현재 체력을 덮어쓴다.
	if (GetOwner() != nullptr && GetOwner()->HasAuthority())
	{
		const int32 HealthDelta = NewMaxHealth - OldMaxHealth;
		CurrentHealth = FMath::Clamp(CurrentHealth + HealthDelta, 0, NewMaxHealth);
	}

	if (NewMaxHealth != OldMaxHealth)
	{
		OnMaxHealthChangedEvent.Broadcast(NewMaxHealth);
	}
}


FSPHealthActionData UStatComponent::ApplyHealthChange(const FSPHealthActionData& ActionData)
{
	if (GetOwner()->HasAuthority() == false)
	{
		return FSPHealthActionData();
	}

	const bool bIsHeal = ActionData.ActionTypeTags.HasTag(SPTags::Action::Heal);
	return bIsHeal ? ApplyHeal(ActionData) : ApplyDamage(ActionData);
}

FSPHealthActionData UStatComponent::ApplyDamage(FSPHealthActionData ActionData)
{
	const int32 Total = DamageMath::ResolveDamage(ActionData,
		[this](const FGameplayTagContainer& PartTags, const FPenetrationData& Pen) { return GetDefenseMultiplier(PartTags, Pen); },
		[this](const FGameplayTagContainer& PartTags) { return GetResistanceMultiplier(PartTags); });

	// 만약에 추가 고정감소 있다면 여기서 할 수 있음.

	CurrentHealth = FMath::Clamp(CurrentHealth - Total, 0, GetStat(SPTags::Stat::Combat::Primary::MaxHealth));

	if (OnHealthChangedEvent.IsBound())
	{
		OnHealthChangedEvent.Broadcast(CurrentHealth, ActionData);   // 타격당 한 번
	}
	return ActionData;
}

FSPHealthActionData UStatComponent::ApplyHeal(FSPHealthActionData HealData)
{
	HealData.EnsureParts();
	HealData.SyncTotalsFromParts();

	CurrentHealth = FMath::Clamp(CurrentHealth + HealData.Amount, 0, GetStat(SPTags::Stat::Combat::Primary::MaxHealth));

	if (OnHealthChangedEvent.IsBound())
	{
		OnHealthChangedEvent.Broadcast(CurrentHealth, HealData);
	}

	return HealData;
}

void UStatComponent::SetSlotModifiers(const TArray<FStatModifierEntry>& NewModifiers)
{
	SlotStatModifiers = NewModifiers;
	RefreshAllStats();
}

void UStatComponent::AddStatusEffectModifiers(const TArray<FStatModifierEntry>& NewModifiers)
{
	StatusEffectModifiers.Append(NewModifiers);
	RefreshAllStats();
}

void UStatComponent::RemoveStatusEffectModifiers(UObject* Source)
{
	StatusEffectModifiers.RemoveAll([Source](const FStatModifierEntry& Entry)
	{
		return Entry.Source == Source;
	});
	RefreshAllStats();
}

void UStatComponent::ModifyGimmickStat(FGameplayTag StatTag, int32 Delta)
{
	// 최종값(GetGimmickStat)이 아니라 기본값에 더한다. 최종값에 더하면 장비 보정이 기본값으로 굳는다
	const int32* BaseGimmickStat = GimmickStatMap.Find(StatTag);
	const int32 Current = BaseGimmickStat ? *BaseGimmickStat : GimmickStatDefault;
	GimmickStatMap.Add(StatTag, FMath::Clamp(Current + Delta, GimmickStatMin, GimmickStatMax));
}

int32 UStatComponent::GetStat(FGameplayTag StatTag) const
{
	if (const FUnitStat* Stat = StatMap.Find(StatTag))
	{
		return Stat->FinalValue;
	}
	return 0;
}

int32 UStatComponent::GetResistance(FGameplayTag StatTag) const
{
	const int32* BaseResistance = Resistances.Find(StatTag);
	const int32* ResistanceModifier = ResistanceModifierByTag.Find(StatTag);
	return (BaseResistance ? *BaseResistance : 0) + (ResistanceModifier ? *ResistanceModifier : 0);
}

int32 UStatComponent::GetGimmickStat(FGameplayTag StatTag) const
{
	const int32* BaseGimmickStat = GimmickStatMap.Find(StatTag);
	const int32* GimmickModifier = GimmickModifierByTag.Find(StatTag);
	const int32 Total = (BaseGimmickStat ? *BaseGimmickStat : GimmickStatDefault) + (GimmickModifier ? *GimmickModifier : 0);
	return FMath::Clamp(Total, GimmickStatMin, GimmickStatMax);
}

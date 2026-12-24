#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Types/SynchroPostTypes.h"
#include "ItemDataAsset.generated.h"

class UItemBase;

UCLASS()
class SYNCHROPOST_API UItemDataAsset : public UPrimaryDataAsset
{
	GENERATED_BODY()

	// ======================================== PROPERTIES ========================================
public:
	// Item Display Properties
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item|Display")
	FText ItemName;

	// Item Description Properties
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item|Display", meta = (MultiLine = true))
	FText ItemDescription;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item|Display", meta = (AssetBundles = "Game"))
	TSoftObjectPtr<UTexture2D> ItemIcon;


	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item|Gameplay")
	TSubclassOf<UItemBase> ItemBaseClass;

	// 장착하면 슬롯 유닛에 더하는 보정. 태그 종류마다 읽는 칸이 다르다 (EStatModifierTarget, StatComponent.h)
	// 전투 스탯: Flat·Percent 둘 다 / 기믹 스탯(Stat.Gimmick): Flat만 / 내성(Trait): Percent만 (%p)
	// ex) 목검: AtkPhysical Flat 5 / 은반지: AtkPhysical Percent 100 (= 10%, 0.1% 단위) / 서리 부적: Trait.Element.Ice Percent 100
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item|Gameplay")
	TArray<FStatModifier> ItemStatModifiers;

	// 장착 부위. 칸 수는 UUnitSlotComponent::EquipmentSlotRules가 정한다
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item|Gameplay", meta = (Categories = "Item.Equipment"))
	FGameplayTag EquipmentTag;

	// 한 슬롯 안에서 같은 고유 태그를 가진 장비는 하나만 낄 수 있다. 다른 슬롯과는 상관없다
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item|Gameplay", meta = (Categories = "Item.Unique"))
	FGameplayTagContainer UniqueTags;

	// Item's Rarity. This can be used to determine the item's value, drop rate, and other gameplay mechanics.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item|Gameplay")
	EItemRarity ItemRarity;

	// Item's Base Value. This can be used to determine the item's value in the game's economy.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item|Economy")
	int32 BaseValue;

	// ========================================= FUNCTIONS ========================================
public:
#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif
};

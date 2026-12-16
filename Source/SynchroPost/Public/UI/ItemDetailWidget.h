#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "GameplayTagContainer.h"
#include "Types/SynchroPostTypes.h"
#include "ItemDetailWidget.generated.h"

class UTextBlock;
class UItemDataAsset;

/**
 * 아이템 정보 카드 (WBP_ItemDetail의 부모). 3-4.
 * 이름·등급·보정·설명, 그리고 장착하면 빠질 장비를 보인다. 보여 주기만 하고 아무것도 요청하지 않는다.
 * 지금은 아이템 메뉴(UItemActionMenuWidget) 안에 있다. 다른 자리(창 안의 고정 칸 등)로 옮겨도 SetItem만 부르면 된다.
 * 화면 문구는 전부 아래 FText 프로퍼티에 있다 (문자열 테이블로 옮길 때 에디터에서 값만 바꾼다).
 */
UCLASS()
class SYNCHROPOST_API UItemDetailWidget : public UUserWidget
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	UItemDetailWidget(const FObjectInitializer& ObjectInitializer);

	// ComparedItemData: 이 아이템을 끼면 빠질 장비. 없으면 nullptr (빈칸이 있거나, 이미 낀 아이템을 보는 중)
	void SetItem(const UItemDataAsset* ItemData, const UItemDataAsset* ComparedItemData);

protected:
	// 아이콘·등급 색 등 텍스트 말고 꾸밀 것. SetItem마다 불린다
	UFUNCTION(BlueprintImplementableEvent, Category = "Item")
	void BP_OnItemSet(UItemDataAsset* ItemData, UItemDataAsset* ComparedItemData);

private:
	// 보정 한 줄씩. Flat과 Percent가 둘 다 있으면 두 줄
	TArray<FText> BuildModifierLines(const UItemDataAsset* ItemData) const;
	FText GetStatLabel(const FGameplayTag& StatTag) const;

	// ======================================== PROPERTIES ========================================
protected:
	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> TextBlock_ItemName;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> TextBlock_Rarity;

	// 보정 목록 (여러 줄)
	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> TextBlock_Modifiers;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> TextBlock_Description;

	// 끼면 빠질 장비. 없으면 숨긴다
	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> TextBlock_Compared;

	// 보정 줄의 스탯 이름. 없으면 태그의 마지막 이름
	UPROPERTY(EditDefaultsOnly, Category = "Item|Text")
	TMap<FGameplayTag, FText> StatLabels;

	UPROPERTY(EditDefaultsOnly, Category = "Item|Text")
	TMap<EItemRarity, FText> RarityLabels;

	// {Label} {Value}. Value에는 +/- 부호가 붙어 있다
	UPROPERTY(EditDefaultsOnly, Category = "Item|Text")
	FText FlatModifierFormat;

	// {Label} {Value}. Value에는 +/- 부호가 붙어 있다
	UPROPERTY(EditDefaultsOnly, Category = "Item|Text")
	FText PercentModifierFormat;

	// {Name} {Modifiers}. Modifiers는 보정을 한 줄로 이은 것
	UPROPERTY(EditDefaultsOnly, Category = "Item|Text")
	FText ComparedFormat;
};

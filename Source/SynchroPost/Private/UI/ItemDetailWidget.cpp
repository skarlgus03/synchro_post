#include "UI/ItemDetailWidget.h"

#include "Components/TextBlock.h"
#include "Item/ItemDataAsset.h"
#include "Types/SPGameplayTags.h"

UItemDetailWidget::UItemDetailWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	// 기본 문구. WBP의 Class Defaults에서 바꾸거나 문자열 테이블 항목으로 연결한다
	FlatModifierFormat = NSLOCTEXT("ItemDetail", "FlatModifier", "{Label} {Value}");
	PercentModifierFormat = NSLOCTEXT("ItemDetail", "PercentModifier", "{Label} {Value}%");
	ComparedFormat = NSLOCTEXT("ItemDetail", "Compared", "지금: {Name}  {Modifiers}");

	RarityLabels.Add(EItemRarity::Common, NSLOCTEXT("ItemDetail", "RarityCommon", "일반"));
	RarityLabels.Add(EItemRarity::Uncommon, NSLOCTEXT("ItemDetail", "RarityUncommon", "고급"));
	RarityLabels.Add(EItemRarity::Rare, NSLOCTEXT("ItemDetail", "RarityRare", "희귀"));
	RarityLabels.Add(EItemRarity::Epic, NSLOCTEXT("ItemDetail", "RarityEpic", "영웅"));
	RarityLabels.Add(EItemRarity::Legendary, NSLOCTEXT("ItemDetail", "RarityLegendary", "전설"));

	StatLabels.Add(SPTags::Stat::Combat::Primary::MaxHealth, NSLOCTEXT("ItemDetail", "StatHealth", "체력"));
	StatLabels.Add(SPTags::Stat::Combat::Primary::AtkPhysical, NSLOCTEXT("ItemDetail", "StatAtkPhysical", "물리 공격"));
	StatLabels.Add(SPTags::Stat::Combat::Primary::AtkMagic, NSLOCTEXT("ItemDetail", "StatAtkMagic", "마법 공격"));
	StatLabels.Add(SPTags::Stat::Combat::Primary::DefPhysical, NSLOCTEXT("ItemDetail", "StatDefPhysical", "물리 방어"));
	StatLabels.Add(SPTags::Stat::Combat::Primary::DefMagic, NSLOCTEXT("ItemDetail", "StatDefMagic", "마법 방어"));
	StatLabels.Add(SPTags::Stat::Combat::Primary::Speed, NSLOCTEXT("ItemDetail", "StatSpeed", "속도"));
}

void UItemDetailWidget::SetItem(const UItemDataAsset* ItemData, const UItemDataAsset* ComparedItemData)
{
	if (TextBlock_ItemName)
	{
		TextBlock_ItemName->SetText(ItemData ? ItemData->ItemName : FText::GetEmpty());
	}
	if (TextBlock_Rarity)
	{
		const FText* RarityLabel = ItemData ? RarityLabels.Find(ItemData->ItemRarity) : nullptr;
		TextBlock_Rarity->SetText(RarityLabel ? *RarityLabel : FText::GetEmpty());
	}
	if (TextBlock_Modifiers)
	{
		TextBlock_Modifiers->SetText(FText::Join(FText::FromString(TEXT("\n")), BuildModifierLines(ItemData)));
	}
	if (TextBlock_Description)
	{
		TextBlock_Description->SetText(ItemData ? ItemData->ItemDescription : FText::GetEmpty());
	}
	if (TextBlock_Compared)
	{
		if (ComparedItemData)
		{
			FFormatNamedArguments Args;
			Args.Add(TEXT("Name"), ComparedItemData->ItemName);
			Args.Add(TEXT("Modifiers"), FText::Join(FText::FromString(TEXT(", ")), BuildModifierLines(ComparedItemData)));
			TextBlock_Compared->SetText(FText::Format(ComparedFormat, Args));
			TextBlock_Compared->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		}
		else
		{
			TextBlock_Compared->SetVisibility(ESlateVisibility::Collapsed);
		}
	}

	BP_OnItemSet(const_cast<UItemDataAsset*>(ItemData), const_cast<UItemDataAsset*>(ComparedItemData));
}

TArray<FText> UItemDetailWidget::BuildModifierLines(const UItemDataAsset* ItemData) const
{
	TArray<FText> Lines;
	if (ItemData == nullptr)
	{
		return Lines;
	}

	auto AddLine = [this, &Lines](const FText& Format, const FGameplayTag& StatTag, const FString& ValueText)
	{
		FFormatNamedArguments Args;
		Args.Add(TEXT("Label"), GetStatLabel(StatTag));
		Args.Add(TEXT("Value"), FText::FromString(ValueText));
		Lines.Add(FText::Format(Format, Args));
	};

	// 기믹 스탯은 Flat만, 내성은 Percent만 읽지만 (0031) DA에 적힌 값은 그대로 보인다. 읽지 않는 값은 DA 검사(IsDataValid)가 경고한다
	for (const FStatModifier& Modifier : ItemData->ItemStatModifiers)
	{
		if (Modifier.FlatValue != 0)
		{
			AddLine(FlatModifierFormat, Modifier.StatTag, FString::Printf(TEXT("%+d"), Modifier.FlatValue));
		}
		if (Modifier.PercentValue != 0)
		{
			AddLine(PercentModifierFormat, Modifier.StatTag, StatMath::PercentToString(Modifier.PercentValue, /*bWithSign*/ true));
		}
	}
	return Lines;
}

FText UItemDetailWidget::GetStatLabel(const FGameplayTag& StatTag) const
{
	if (const FText* Label = StatLabels.Find(StatTag))
	{
		return *Label;
	}
	// 표에 없는 스탯 (기믹·내성 등)은 태그의 마지막 이름으로
	FString TagName = StatTag.GetTagName().ToString();
	int32 LastDotIndex = INDEX_NONE;
	if (TagName.FindLastChar(TEXT('.'), LastDotIndex))
	{
		TagName.RightChopInline(LastDotIndex + 1);
	}
	return FText::FromString(TagName);
}

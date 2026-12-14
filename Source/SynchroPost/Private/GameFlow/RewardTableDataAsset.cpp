#include "GameFlow/RewardTableDataAsset.h"

#include "Item/ItemDataAsset.h"
#include "Misc/DataValidation.h"

TArray<UItemDataAsset*> URewardTableDataAsset::RollRewardItems() const
{
	TArray<UItemDataAsset*> ValidItems;
	for (UItemDataAsset* Item : ItemPool)
	{
		if (Item != nullptr)
		{
			ValidItems.Add(Item);
		}
	}

	TArray<UItemDataAsset*> Result;
	if (ValidItems.Num() == 0)
	{
		return Result;
	}

	const int32 MinCount = FMath::Max(MinRewardCount, 0);
	const int32 Count = FMath::RandRange(MinCount, FMath::Max(MaxRewardCount, MinCount));
	for (int32 Index = 0; Index < Count; ++Index)
	{
		Result.Add(ValidItems[FMath::RandRange(0, ValidItems.Num() - 1)]);
	}
	return Result;
}

#if WITH_EDITOR
EDataValidationResult URewardTableDataAsset::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = Super::IsDataValid(Context);

	if (MaxRewardCount < MinRewardCount)
	{
		Context.AddError(FText::FromString(TEXT("MaxRewardCount가 MinRewardCount보다 작다")));
		Result = EDataValidationResult::Invalid;
	}
	if (ItemPool.Contains(nullptr))
	{
		Context.AddWarning(FText::FromString(TEXT("ItemPool에 빈 칸이 있다 (뽑을 때 건너뛴다)")));
	}
	return Result;
}
#endif

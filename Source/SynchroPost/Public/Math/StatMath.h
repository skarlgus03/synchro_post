#pragma once

#include "CoreMinimal.h"

namespace StatMath
{
	// 퍼센트 값의 저장 단위 = 0.1%. 1000 = 100% (에셋·스탯·계수 전부)
	constexpr int32 PercentScale = 1000;

	// 방어 상수, 방어력 공식: 100 / (100 + 방어력)
	constexpr int32 DefenseScale = 100;

	FORCEINLINE float PercentToFloat(int32 Value)
	{
		return static_cast<float>(Value) / PercentScale;
	}

	FORCEINLINE float PercentToMultiplier(int32 Value)
	{
		return 1.0f + PercentToFloat(Value);
	}

	// 값의 몇 퍼센트. 계산식 중간에 쓰므로 반올림하지 않는다
	FORCEINLINE double ApplyPercent(double Value, int32 Percent)
	{
		return Value * Percent / PercentScale;
	}

	// 화면용. 단위 기호 없이, 0.1% 자리는 있을 때만: 100 → "10", 105 → "10.5"
	inline FString PercentToString(int32 Percent, bool bWithSign = false)
	{
		constexpr int32 UnitsPerPercent = PercentScale / 100;
		const int32 Magnitude = FMath::Abs(Percent);
		const TCHAR* Sign = Percent < 0 ? TEXT("-") : (bWithSign ? TEXT("+") : TEXT(""));
		const int32 Tenths = Magnitude % UnitsPerPercent;
		return Tenths == 0
			? FString::Printf(TEXT("%s%d"), Sign, Magnitude / UnitsPerPercent)
			: FString::Printf(TEXT("%s%d.%d"), Sign, Magnitude / UnitsPerPercent, Tenths);
	}

	// 관통 후 실제 방어력. 비율 관통 먼저, 고정 관통 나중. 0 밑으로 안 내려감
	FORCEINLINE int32 EffectiveDefense(int32 Defense, int32 PenPercent, int32 PenFlat)
	{
		const float AfterPercent = static_cast<float>(Defense) * (1.f - PercentToFloat(PenPercent));
		return FMath::Max(FMath::RoundToInt32(AfterPercent) - PenFlat, 0);
	}

	// 방어력 → 피해 배율 (방어 0 = 1배, DefenseScale = 0.5배)
	FORCEINLINE float DefenseToMultiplier(int32 Defense)
	{
		return DefenseScale / (DefenseScale + static_cast<float>(Defense));
	}

	// 저항 → 피해 배율. 100%(PercentScale) 이상이면 0(면역), 음수(약점)면 1 초과
	FORCEINLINE float ResistanceToMultiplier(int32 ResistancePercent)
	{
		return FMath::Max(0.f, 1.f - PercentToFloat(ResistancePercent));
	}
}
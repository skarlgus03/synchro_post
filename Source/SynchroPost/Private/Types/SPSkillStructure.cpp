#include "Types/SPSkillStructure.h"
#include "SynchroPost.h"

int32 FEffectNumber::Resolve(const TMap<FName, int32>& Params, const UObject* SourceAsset) const
{
	if (ParamName.IsNone())
	{
		return Value;
	}
	if (const int32* Param = Params.Find(ParamName))
	{
		return *Param;
	}
	UE_LOG(LogSP, Warning, TEXT("[Effect] 없는 파라미터 → 칸에 적힌 값 사용 | 출처=%s 이름=%s 값=%d"),
		*GetNameSafe(SourceAsset), *ParamName.ToString(), Value);
	return Value;
}

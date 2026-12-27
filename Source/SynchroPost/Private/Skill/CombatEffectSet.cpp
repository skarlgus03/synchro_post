#include "Skill/CombatEffectSet.h"
#include "Skill/CombatCondition.h"
#include "Skill/CombatEffect.h"
#include "Skill/PresentationStep.h"
#include "SynchroPost.h"

void FCombatEffectSet::S_Execute(FEffectExecution& Execution, const AActor* BaseTarget) const
{
	for (const FCombatCastCondition& CastCondition : CastConditions)
	{
		// Effect의 조건과 달리 비우면 거짓이다. 내용을 안 적은 이름이 항상 참이 되면 안 된다
		if (CastCondition.Name.IsNone() == false && CastCondition.Condition != nullptr && CastCondition.Condition->Check(Execution, BaseTarget))
		{
			Execution.MetCastConditions.AddUnique(CastCondition.Name);
		}
	}

	for (const UCombatEffect* Effect : Effects)
	{
		if (Effect == nullptr)
		{
			UE_LOG(LogSP, Warning, TEXT("[Effect] 비어 있는 Effect 칸 → 무시 | 출처=%s"), *GetNameSafe(Execution.SourceAsset));
			continue;
		}
		Effect->Execute(Execution);
	}
}

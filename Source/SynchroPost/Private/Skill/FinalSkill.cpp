#include "Skill/FinalSkill.h"
#include "Skill/CombatHitArea.h"
#include "Skill/SkillActivation.h"
#include "Skill/SkillDataAsset.h"

FFinalSkill FFinalSkill::FromAsset(const USkillDataAsset& SkillAsset)
{
	FFinalSkill Result;
	Result.SkillName = SkillAsset.SkillName;
	Result.SkillIcon = SkillAsset.SkillIcon;
	Result.Params = SkillAsset.Params;
	Result.Activations = SkillAsset.Activations;
	Result.HitArea = SkillAsset.HitArea;
	Result.EffectSet = SkillAsset.EffectSet;
	return Result;
}

const USkillActivation_Manual* FFinalSkill::GetManualActivation() const
{
	for (const USkillActivation* Activation : Activations)
	{
		if (const USkillActivation_Manual* Manual = Cast<USkillActivation_Manual>(Activation))
		{
			return Manual;
		}
	}
	return nullptr;
}

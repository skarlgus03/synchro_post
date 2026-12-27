#include "Skill/SkillActivation.h"
#include "Skill/SkillAimRule.h"
#include "Types/SPGameplayTags.h"

USkillActivation_Manual::USkillActivation_Manual()
{
	Label = TEXT("Manual");
	BlockingTags.AddTag(SPTags::StatusEffect::CC::Silence);
	BlockingTags.AddTag(SPTags::StatusEffect::CC::Stun);
}

USkillActivation_Auto::USkillActivation_Auto()
{
	Label = TEXT("Auto");
	BlockingTags.AddTag(SPTags::StatusEffect::CC::Stun);
}

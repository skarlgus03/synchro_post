#include "Skill/Step_Wait.h"
#include "TimerManager.h"
#include "Engine/World.h"

void UStep_Wait::Start()
{
	UWorld* World = GetWorld();
	if (World == nullptr || Seconds <= 0.f)
	{
		Finish();
		return;
	}

	World->GetTimerManager().SetTimer(
		TimerHandle,
		FTimerDelegate::CreateUObject(this, &UStep_Wait::Finish),
		Seconds, false);
}

void UStep_Wait::Abort()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(TimerHandle);
	}
}

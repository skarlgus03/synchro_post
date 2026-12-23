#pragma once

#include "CoreMinimal.h"
#include "Modules/ModuleManager.h"

FANCYDETAILSCORE_API DECLARE_LOG_CATEGORY_EXTERN(LogFancyDetails, Log, All);

class FANCYDETAILSCORE_API FFancyDetailsCoreModule : public IModuleInterface
{
	// ========================================= FUNCTIONS ========================================
public:
	virtual void StartupModule() override;
	virtual void ShutdownModule() override;
};

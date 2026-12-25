#pragma once

#include "CoreMinimal.h"
#include "Modules/ModuleInterface.h"

class FANCYDETAILSPREVIEW3D_API FFancyDetailsPreview3DModule : public IModuleInterface
{
	// ========================================= FUNCTIONS ========================================
public:
	virtual void StartupModule() override;
	virtual void ShutdownModule() override;

	static FFancyDetailsPreview3DModule& Get();
	static bool IsAvailable();
};

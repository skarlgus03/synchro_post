#include "FancyDetailsPreview3DModule.h"

#include "Core/FancyDetailsContext.h"
#include "Core/FancyPanelRegistry.h"
#include "Modules/ModuleManager.h"
#include "Panels/SFancyPreview3DPanel.h"

namespace FancyDetailsPreview3DModulePrivate
{
	const FName Preview3DPanelType(TEXT("Preview3D"));
}

void FFancyDetailsPreview3DModule::StartupModule()
{
	FFancyPanelRegistry::Get().RegisterPanelFactory(
		FancyDetailsPreview3DModulePrivate::Preview3DPanelType,
		FOnCreateFancyPanel::CreateLambda([](const FFancyPanelBuildArgs& Args) -> TSharedPtr<SWidget>
		{
			if (Args.Context.IsValid() == false)
			{
				return nullptr;
			}

			TSharedRef<SFancyPreview3DPanel> Panel = SNew(SFancyPreview3DPanel)
				.Context(Args.Context);
			if (Args.OutPreviewControl != nullptr)
			{
				*Args.OutPreviewControl = Panel;
			}
			return Panel;
		}));
}

void FFancyDetailsPreview3DModule::ShutdownModule()
{
	FFancyPanelRegistry::Get().UnregisterPanelFactory(FancyDetailsPreview3DModulePrivate::Preview3DPanelType);
}

FFancyDetailsPreview3DModule& FFancyDetailsPreview3DModule::Get()
{
	return FModuleManager::LoadModuleChecked<FFancyDetailsPreview3DModule>(TEXT("FancyDetailsPreview3D"));
}

bool FFancyDetailsPreview3DModule::IsAvailable()
{
	return FModuleManager::Get().IsModuleLoaded(TEXT("FancyDetailsPreview3D"));
}

IMPLEMENT_MODULE(FFancyDetailsPreview3DModule, FancyDetailsPreview3D)

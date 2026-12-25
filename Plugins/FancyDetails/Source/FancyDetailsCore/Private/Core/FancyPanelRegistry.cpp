#include "Core/FancyPanelRegistry.h"

FFancyPanelRegistry& FFancyPanelRegistry::Get()
{
	static FFancyPanelRegistry Instance;
	return Instance;
}

void FFancyPanelRegistry::RegisterPanelFactory(FName PanelType, FOnCreateFancyPanel Factory)
{
	if (PanelType.IsNone() || Factory.IsBound() == false)
	{
		return;
	}
	FactoriesByType.Add(PanelType, MoveTemp(Factory));
}

void FFancyPanelRegistry::UnregisterPanelFactory(FName PanelType)
{
	FactoriesByType.Remove(PanelType);
}

bool FFancyPanelRegistry::HasPanelFactory(FName PanelType) const
{
	return FactoriesByType.Contains(PanelType);
}

const FOnCreateFancyPanel* FFancyPanelRegistry::FindPanelFactory(FName PanelType) const
{
	return FactoriesByType.Find(PanelType);
}

TSharedPtr<SWidget> FFancyPanelRegistry::CreatePanel(const FFancyPanelBuildArgs& Args) const
{
	if (const FOnCreateFancyPanel* Factory = FactoriesByType.Find(Args.PanelType))
	{
		if (Factory->IsBound())
		{
			return Factory->Execute(Args);
		}
	}
	return nullptr;
}

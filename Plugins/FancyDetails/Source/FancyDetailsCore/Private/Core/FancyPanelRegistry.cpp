#include "Core/FancyPanelRegistry.h"

#include "UObject/Class.h"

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

void FFancyPanelRegistry::RegisterClassUIOverride(const UClass* TargetClass, const FFancyClassUIOverrideSpec& OverrideSpec)
{
	if (TargetClass == nullptr)
	{
		return;
	}
	UIOverridesByClassPath.Add(TargetClass->GetClassPathName(), OverrideSpec);
}

void FFancyPanelRegistry::UnregisterClassUIOverride(const UClass* TargetClass)
{
	if (TargetClass == nullptr)
	{
		return;
	}
	UIOverridesByClassPath.Remove(TargetClass->GetClassPathName());
}

bool FFancyPanelRegistry::FindExactClassUIOverride(const UClass* TargetClass, FFancyClassUIOverrideSpec& OutOverrideSpec) const
{
	if (TargetClass == nullptr)
	{
		return false;
	}

	if (const FFancyClassUIOverrideSpec* Found = UIOverridesByClassPath.Find(TargetClass->GetClassPathName()))
	{
		OutOverrideSpec = *Found;
		return true;
	}
	return false;
}

bool FFancyPanelRegistry::FindClassUIOverride(const UClass* TargetClass, FFancyClassUIOverrideSpec& OutOverrideSpec) const
{
	if (TargetClass == nullptr)
	{
		return false;
	}

	// 조상→자식 순으로 병합해 부모의 PreviewWidget과 자식의 ExtraTab 등이 자연스럽게 합쳐지게 한다.
	TArray<const UClass*> ClassHierarchy;
	for (const UClass* CurrentClass = TargetClass; CurrentClass != nullptr; CurrentClass = CurrentClass->GetSuperClass())
	{
		ClassHierarchy.Add(CurrentClass);
	}

	bool bFoundAny = false;
	OutOverrideSpec = FFancyClassUIOverrideSpec();

	for (int32 Idx = ClassHierarchy.Num() - 1; Idx >= 0; --Idx)
	{
		const FFancyClassUIOverrideSpec* Found = UIOverridesByClassPath.Find(ClassHierarchy[Idx]->GetClassPathName());
		if (Found == nullptr)
		{
			continue;
		}

		bFoundAny = true;
		if (Found->PreviewWidgetClassPath.IsEmpty() == false)
		{
			OutOverrideSpec.PreviewWidgetClassPath = Found->PreviewWidgetClassPath;
		}
		if (Found->FullOverrideWidgetClassPath.IsEmpty() == false)
		{
			OutOverrideSpec.FullOverrideWidgetClassPath = Found->FullOverrideWidgetClassPath;
		}
		for (const FFancyExtraTabSpec& ExtraTab : Found->ExtraTabs)
		{
			FFancyExtraTabSpec* Existing = OutOverrideSpec.ExtraTabs.FindByPredicate(
				[&ExtraTab](const FFancyExtraTabSpec& Candidate)
				{
					return Candidate.TabName == ExtraTab.TabName;
				});
			if (Existing != nullptr)
			{
				*Existing = ExtraTab;
			}
			else
			{
				OutOverrideSpec.ExtraTabs.Add(ExtraTab);
			}
		}
	}

	return bFoundAny;
}

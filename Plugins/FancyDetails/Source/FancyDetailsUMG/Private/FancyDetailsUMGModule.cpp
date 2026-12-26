#include "FancyDetailsUMGModule.h"

#include "Blueprint/UserWidget.h"
#include "Core/FancyDetailsContext.h"
#include "Core/FancyPanelRegistry.h"
#include "Modules/ModuleManager.h"
#include "Panels/SFancyUMGHostPanel.h"

namespace FancyDetailsUMGModulePrivate
{
	const FName UMGSlotPanelType(TEXT("UMGSlot"));
	const FName UMGExtraTabPanelType(TEXT("UMGExtraTab"));
	const FName UMGFullCustomPanelType(TEXT("UMGFullCustom"));
}

void FFancyDetailsUMGModule::StartupModule()
{
	FFancyPanelRegistry& Registry = FFancyPanelRegistry::Get();

	Registry.RegisterPanelFactory(
		FancyDetailsUMGModulePrivate::UMGSlotPanelType,
		FOnCreateFancyPanel::CreateLambda([](const FFancyPanelBuildArgs& Args) -> TSharedPtr<SWidget>
		{
			if (Args.Context.IsValid() == false)
			{
				return nullptr;
			}

			TSharedRef<SFancyUMGHostPanel> Panel = SNew(SFancyUMGHostPanel)
				.Context(Args.Context)
				.HostMode(EFancyUMGHostMode::PreviewSlot);
			if (Args.OutPreviewControl != nullptr)
			{
				*Args.OutPreviewControl = Panel;
			}
			return Panel;
		}));

	Registry.RegisterPanelFactory(
		FancyDetailsUMGModulePrivate::UMGExtraTabPanelType,
		FOnCreateFancyPanel::CreateLambda([](const FFancyPanelBuildArgs& Args) -> TSharedPtr<SWidget>
		{
			if (Args.Context.IsValid() == false)
			{
				return nullptr;
			}

			FString WidgetClassPath = Args.WidgetClassPath;
			if (WidgetClassPath.IsEmpty() && Args.Context->GetLayoutModel().ExtraTabs.IsValidIndex(Args.ItemIndex))
			{
				WidgetClassPath = Args.Context->GetLayoutModel().ExtraTabs[Args.ItemIndex].WidgetClassPath;
			}

			TSharedRef<SFancyUMGHostPanel> Panel = SNew(SFancyUMGHostPanel)
				.Context(Args.Context)
				.HostMode(EFancyUMGHostMode::ExtraTab)
				.FixedWidgetClassPath(WidgetClassPath);
			if (Args.OutPreviewControl != nullptr)
			{
				*Args.OutPreviewControl = Panel;
			}
			return Panel;
		}));

	Registry.RegisterPanelFactory(
		FancyDetailsUMGModulePrivate::UMGFullCustomPanelType,
		FOnCreateFancyPanel::CreateLambda([](const FFancyPanelBuildArgs& Args) -> TSharedPtr<SWidget>
		{
			if (Args.Context.IsValid() == false)
			{
				return nullptr;
			}

			FString WidgetClassPath = Args.WidgetClassPath;
			if (WidgetClassPath.IsEmpty())
			{
				WidgetClassPath = Args.Context->GetLayoutModel().FullOverrideWidgetClassPath;
			}

			TSharedRef<SFancyUMGHostPanel> Panel = SNew(SFancyUMGHostPanel)
				.Context(Args.Context)
				.HostMode(EFancyUMGHostMode::FullCustom)
				.FixedWidgetClassPath(WidgetClassPath);
			if (Args.OutPreviewControl != nullptr)
			{
				*Args.OutPreviewControl = Panel;
			}
			return Panel;
		}));
}

void FFancyDetailsUMGModule::ShutdownModule()
{
	FFancyPanelRegistry& Registry = FFancyPanelRegistry::Get();
	Registry.UnregisterPanelFactory(FancyDetailsUMGModulePrivate::UMGSlotPanelType);
	Registry.UnregisterPanelFactory(FancyDetailsUMGModulePrivate::UMGExtraTabPanelType);
	Registry.UnregisterPanelFactory(FancyDetailsUMGModulePrivate::UMGFullCustomPanelType);
}

FFancyDetailsUMGModule& FFancyDetailsUMGModule::Get()
{
	return FModuleManager::LoadModuleChecked<FFancyDetailsUMGModule>(TEXT("FancyDetailsUMG"));
}

bool FFancyDetailsUMGModule::IsAvailable()
{
	return FModuleManager::Get().IsModuleLoaded(TEXT("FancyDetailsUMG"));
}

void FFancyDetailsUMGModule::RegisterPreviewWidgetOverride(const UClass* TargetClass, TSubclassOf<UUserWidget> WidgetClass)
{
	if (TargetClass == nullptr || WidgetClass == nullptr)
	{
		return;
	}

	FFancyClassUIOverrideSpec Spec;
	FFancyPanelRegistry::Get().FindExactClassUIOverride(TargetClass, Spec);
	Spec.PreviewWidgetClassPath = WidgetClass->GetPathName();
	FFancyPanelRegistry::Get().RegisterClassUIOverride(TargetClass, Spec);
}

void FFancyDetailsUMGModule::RegisterExtraTabOverride(
	const UClass* TargetClass,
	FName TabName,
	const FText& DisplayName,
	TSubclassOf<UUserWidget> WidgetClass)
{
	if (TargetClass == nullptr || TabName.IsNone() || WidgetClass == nullptr)
	{
		return;
	}

	FFancyClassUIOverrideSpec Spec;
	FFancyPanelRegistry::Get().FindExactClassUIOverride(TargetClass, Spec);

	FFancyExtraTabSpec TabSpec;
	TabSpec.TabName = TabName;
	TabSpec.DisplayName = DisplayName.IsEmpty() ? FText::FromName(TabName) : DisplayName;
	TabSpec.WidgetClassPath = WidgetClass->GetPathName();

	FFancyExtraTabSpec* Existing = Spec.ExtraTabs.FindByPredicate(
		[TabName](const FFancyExtraTabSpec& Candidate)
		{
			return Candidate.TabName == TabName;
		});
	if (Existing != nullptr)
	{
		*Existing = MoveTemp(TabSpec);
	}
	else
	{
		Spec.ExtraTabs.Add(MoveTemp(TabSpec));
	}

	FFancyPanelRegistry::Get().RegisterClassUIOverride(TargetClass, Spec);
}

void FFancyDetailsUMGModule::RegisterFullOverrideWidget(const UClass* TargetClass, TSubclassOf<UUserWidget> WidgetClass)
{
	if (TargetClass == nullptr || WidgetClass == nullptr)
	{
		return;
	}

	FFancyClassUIOverrideSpec Spec;
	FFancyPanelRegistry::Get().FindExactClassUIOverride(TargetClass, Spec);
	Spec.FullOverrideWidgetClassPath = WidgetClass->GetPathName();
	FFancyPanelRegistry::Get().RegisterClassUIOverride(TargetClass, Spec);
}

void FFancyDetailsUMGModule::UnregisterClassUIOverride(const UClass* TargetClass)
{
	FFancyPanelRegistry::Get().UnregisterClassUIOverride(TargetClass);
}

IMPLEMENT_MODULE(FFancyDetailsUMGModule, FancyDetailsUMG)

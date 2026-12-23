#include "FancyDetailsEditorModule.h"

#include "ContentBrowserMenuContexts.h"
#include "Core/FancyDetailsContext.h"
#include "Core/FancyPanelRegistry.h"
#include "Engine/Blueprint.h"
#include "Engine/DataAsset.h"
#include "FancyDetailsCoreModule.h"
#include "Framework/Docking/TabManager.h"
#include "HAL/IConsoleManager.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Panels/SFancyCategoryDetailsPanel.h"
#include "Panels/SFancyDetailsWindow.h"
#include "Panels/SFancyMasterDetailPanel.h"
#include "Styling/AppStyle.h"
#include "ToolMenus.h"
#include "Toolkits/AssetEditorToolkitMenuContext.h"
#include "Widgets/Docking/SDockTab.h"

#define LOCTEXT_NAMESPACE "FFancyDetailsEditorModule"

namespace FancyDetailsEditorModulePrivate
{
	// FAssetEditorToolkit::DefaultAssetEditorToolBarName은 AssetEditorToolkit.h의 private 심볼이라 문자열로 직접 지정한다.
	const FName DefaultAssetEditorToolBarMenuName(TEXT("AssetEditor.DefaultToolBar"));
	const FName ContentBrowserDataAssetMenuName(TEXT("ContentBrowser.AssetContextMenu.DataAsset"));
	const FName ContentBrowserBlueprintMenuName(TEXT("ContentBrowser.AssetContextMenu.Blueprint"));
	const FName StandaloneToolkitPlaceholderId(TEXT("StandaloneToolkit"));

	bool IsDataAssetBlueprint(const UBlueprint* Blueprint)
	{
		if (Blueprint == nullptr)
		{
			return false;
		}
		if (Blueprint->ParentClass != nullptr && Blueprint->ParentClass->IsChildOf(UDataAsset::StaticClass()))
		{
			return true;
		}
		return FBlueprintEditorUtils::IsDataOnlyBlueprint(Blueprint);
	}

	/** 미로드 Blueprint 에셋을 강제 로드하지 않고 AssetRegistry 태그만으로 DataAsset 파생 여부를 확인한다. */
	bool IsCandidateDataBlueprintAssetData(const FAssetData& AssetData)
	{
		if (AssetData.IsInstanceOf(UBlueprint::StaticClass()) == false)
		{
			return false;
		}

		if (UBlueprint* LoadedBP = Cast<UBlueprint>(AssetData.FastGetAsset(false)))
		{
			return IsDataAssetBlueprint(LoadedBP);
		}

		FString NativeParentPath;
		if (AssetData.GetTagValue(FBlueprintTags::NativeParentClassPath, NativeParentPath) && NativeParentPath.IsEmpty() == false)
		{
			const FTopLevelAssetPath TopPath(FPackageName::ExportTextPathToObjectPath(NativeParentPath));
			if (const UClass* NativeParentClass = FindObject<UClass>(TopPath))
			{
				if (NativeParentClass->IsChildOf(UDataAsset::StaticClass()))
				{
					return true;
				}
			}
		}

		return false;
	}

	bool IsSupportedToolbarObject(const UObject* Obj)
	{
		if (Cast<UDataAsset>(Obj) != nullptr)
		{
			return true;
		}
		if (const UBlueprint* BP = Cast<UBlueprint>(Obj))
		{
			return IsDataAssetBlueprint(BP);
		}
		return false;
	}

	void RegisterBuiltinPanelFactories()
	{
		FFancyPanelRegistry& Registry = FFancyPanelRegistry::Get();

		Registry.RegisterPanelFactory(
			FName(TEXT("CategoryDetails")),
			FOnCreateFancyPanel::CreateLambda([](const FFancyPanelBuildArgs& Args) -> TSharedPtr<SWidget>
			{
				if (Args.Context.IsValid() == false)
				{
					return nullptr;
				}
				const FFancyLayoutModel& Model = Args.Context->GetLayoutModel();
				if (Model.CategoryTabs.IsValidIndex(Args.ItemIndex) == false)
				{
					return nullptr;
				}

				return SNew(SFancyCategoryDetailsPanel)
					.TargetObject(Args.Context->GetTargetObject())
					.TabSpec(Model.CategoryTabs[Args.ItemIndex])
					.Context(Args.Context);
			}));

		Registry.RegisterPanelFactory(
			FName(TEXT("MasterDetail")),
			FOnCreateFancyPanel::CreateLambda([](const FFancyPanelBuildArgs& Args) -> TSharedPtr<SWidget>
			{
				if (Args.Context.IsValid() == false)
				{
					return nullptr;
				}
				const FFancyLayoutModel& Model = Args.Context->GetLayoutModel();
				if (Model.Containers.IsValidIndex(Args.ItemIndex) == false)
				{
					return nullptr;
				}

				return SNew(SFancyMasterDetailPanel)
					.TargetObject(Args.Context->GetTargetObject())
					.ContainerSpec(Model.Containers[Args.ItemIndex])
					.Context(Args.Context);
			}));
	}

	void UnregisterBuiltinPanelFactories()
	{
		FFancyPanelRegistry& Registry = FFancyPanelRegistry::Get();
		Registry.UnregisterPanelFactory(FName(TEXT("CategoryDetails")));
		Registry.UnregisterPanelFactory(FName(TEXT("MasterDetail")));
	}
}

void FFancyDetailsEditorModule::StartupModule()
{
	FancyDetailsEditorModulePrivate::RegisterBuiltinPanelFactories();

	UToolMenus::RegisterStartupCallback(
		FSimpleMulticastDelegate::FDelegate::CreateRaw(this, &FFancyDetailsEditorModule::RegisterMenus));

	RegisterConsoleCommands();
}

void FFancyDetailsEditorModule::ShutdownModule()
{
	UnregisterConsoleCommands();
	UToolMenus::UnRegisterStartupCallback(this);
	UToolMenus::UnregisterOwner(this);
	FancyDetailsEditorModulePrivate::UnregisterBuiltinPanelFactories();
	OpenTabsByObject.Empty();
}

FFancyDetailsEditorModule& FFancyDetailsEditorModule::Get()
{
	return FModuleManager::LoadModuleChecked<FFancyDetailsEditorModule>(TEXT("FancyDetailsEditor"));
}

bool FFancyDetailsEditorModule::IsAvailable()
{
	return FModuleManager::Get().IsModuleLoaded(TEXT("FancyDetailsEditor"));
}

TSharedPtr<SDockTab> FFancyDetailsEditorModule::OpenDetails(UObject* TargetObject)
{
	if (IsValid(TargetObject) == false)
	{
		UE_LOG(LogFancyDetails, Warning, TEXT("[FancyDetails] 열기 실패: 유효하지 않은 대상 객체"));
		return nullptr;
	}

	CleanupClosedTabs();

	if (const TWeakPtr<SDockTab>* ExistingTabWeak = OpenTabsByObject.Find(TargetObject))
	{
		if (TSharedPtr<SDockTab> ExistingTab = ExistingTabWeak->Pin())
		{
			ExistingTab->ActivateInParent(ETabActivationCause::SetDirectly);
			return ExistingTab;
		}
	}

	const FText TabTitle = FText::Format(
		LOCTEXT("DetailsTabTitleFmt", "Fancy: {0}"),
		FText::FromString(TargetObject->GetName()));

	TWeakObjectPtr<UObject> TargetWeak = TargetObject;
	TSharedRef<SDockTab> NewTab = SNew(SDockTab)
		.TabRole(ETabRole::NomadTab)
		.Label(TabTitle)
		[
			SNew(SFancyDetailsWindow)
			.TargetObject(TargetObject)
		];

	NewTab->SetOnTabClosed(SDockTab::FOnTabClosedCallback::CreateLambda([this, TargetWeak](TSharedRef<SDockTab>)
	{
		OpenTabsByObject.Remove(TargetWeak);
	}));

	OpenTabsByObject.Add(TargetObject, NewTab);
	FGlobalTabmanager::Get()->InsertNewDocumentTab(
		FancyDetailsEditorModulePrivate::StandaloneToolkitPlaceholderId,
		FTabManager::ESearchPreference::PreferLiveTab,
		NewTab);

	UE_LOG(LogFancyDetails, Log, TEXT("[FancyDetails] 창 열림 | Object=%s Class=%s"),
		*TargetObject->GetName(),
		*TargetObject->GetClass()->GetName());

	return NewTab;
}

void FFancyDetailsEditorModule::RegisterMenus()
{
	FToolMenuOwnerScoped OwnerScoped(this);

	// 1) 콘텐츠 브라우저 DataAsset 우클릭 (C++ DA + BP 파생 DA 인스턴스)
	if (UToolMenu* CBMenu = UToolMenus::Get()->ExtendMenu(FancyDetailsEditorModulePrivate::ContentBrowserDataAssetMenuName))
	{
		FToolMenuSection& Section = CBMenu->FindOrAddSection(TEXT("GetAssetActions"));
		Section.AddDynamicEntry(TEXT("FancyDetailsOpenDataAsset"), FNewToolMenuSectionDelegate::CreateLambda(
			[this](FToolMenuSection& InSection)
			{
				const UContentBrowserAssetContextMenuContext* Context = InSection.FindContext<UContentBrowserAssetContextMenuContext>();
				if (Context == nullptr || Context->SelectedAssets.Num() == 0)
				{
					return;
				}

				TArray<FAssetData> DataAssets;
				for (const FAssetData& AssetData : Context->SelectedAssets)
				{
					if (AssetData.IsInstanceOf(UDataAsset::StaticClass()))
					{
						DataAssets.Add(AssetData);
					}
				}

				if (DataAssets.Num() == 0)
				{
					return;
				}

				InSection.AddMenuEntry(
					TEXT("OpenInFancyDetails"),
					LOCTEXT("OpenInFancyDetailsLabel", "Open in Fancy Details"),
					LOCTEXT("OpenInFancyDetailsToolTip", "Open the selected DataAsset in FancyDetails (non-intrusive tab)."),
					FSlateIcon(FAppStyle::GetAppStyleSetName(), TEXT("Icons.Details")),
					FUIAction(FExecuteAction::CreateLambda([this, DataAssets]()
					{
						for (const FAssetData& AssetData : DataAssets)
						{
							if (UObject* LoadedObj = AssetData.GetAsset())
							{
								OpenDetails(LoadedObj);
							}
						}
					})));
			}));
	}

	// 2) 콘텐츠 브라우저 Data-Only Blueprint 우클릭 (CDO 어댑터)
	if (UToolMenu* BPMenu = UToolMenus::Get()->ExtendMenu(FancyDetailsEditorModulePrivate::ContentBrowserBlueprintMenuName))
	{
		FToolMenuSection& Section = BPMenu->FindOrAddSection(TEXT("GetAssetActions"));
		Section.AddDynamicEntry(TEXT("FancyDetailsOpenDataBlueprint"), FNewToolMenuSectionDelegate::CreateLambda(
			[this](FToolMenuSection& InSection)
			{
				const UContentBrowserAssetContextMenuContext* Context = InSection.FindContext<UContentBrowserAssetContextMenuContext>();
				if (Context == nullptr || Context->SelectedAssets.Num() == 0)
				{
					return;
				}

				TArray<FAssetData> DataBlueprints;
				for (const FAssetData& AssetData : Context->SelectedAssets)
				{
					if (FancyDetailsEditorModulePrivate::IsCandidateDataBlueprintAssetData(AssetData))
					{
						DataBlueprints.Add(AssetData);
					}
				}

				if (DataBlueprints.Num() == 0)
				{
					return;
				}

				InSection.AddMenuEntry(
					TEXT("OpenBPInFancyDetails"),
					LOCTEXT("OpenBPInFancyDetailsLabel", "Open in Fancy Details (CDO)"),
					LOCTEXT("OpenBPInFancyDetailsToolTip", "Edit this Blueprint's Class Defaults (CDO) in FancyDetails."),
					FSlateIcon(FAppStyle::GetAppStyleSetName(), TEXT("Icons.Details")),
					FUIAction(FExecuteAction::CreateLambda([this, DataBlueprints]()
					{
						for (const FAssetData& AssetData : DataBlueprints)
						{
							if (UObject* LoadedObj = AssetData.GetAsset())
							{
								OpenDetails(LoadedObj);
							}
						}
					})));
			}));
	}

	// 3) 기존 DA / Data-Only BP 에디터 공통 툴바 확장
	if (UToolMenu* ToolbarMenu = UToolMenus::Get()->ExtendMenu(FancyDetailsEditorModulePrivate::DefaultAssetEditorToolBarMenuName))
	{
		FToolMenuSection& Section = ToolbarMenu->FindOrAddSection(TEXT("Asset"));
		Section.AddDynamicEntry(TEXT("FancyDetailsToolbarButton"), FNewToolMenuSectionDelegate::CreateLambda(
			[this](FToolMenuSection& InSection)
			{
				const UAssetEditorToolkitMenuContext* Context = InSection.FindContext<UAssetEditorToolkitMenuContext>();
				if (Context == nullptr)
				{
					return;
				}

				TArray<TWeakObjectPtr<UObject>> Targets;
				for (UObject* Obj : Context->GetEditingObjects())
				{
					if (FancyDetailsEditorModulePrivate::IsSupportedToolbarObject(Obj))
					{
						Targets.Add(Obj);
					}
				}

				if (Targets.Num() == 0)
				{
					return;
				}

				InSection.AddEntry(FToolMenuEntry::InitToolBarButton(
					TEXT("OpenInFancyDetailsFromToolbar"),
					FUIAction(FExecuteAction::CreateLambda([this, Targets]()
					{
						for (const TWeakObjectPtr<UObject>& WeakObj : Targets)
						{
							if (UObject* Obj = WeakObj.Get())
							{
								OpenDetails(Obj);
							}
						}
					})),
					LOCTEXT("ToolbarButtonLabel", "Fancy Details"),
					LOCTEXT("ToolbarButtonToolTip", "Open this asset in FancyDetails alongside the default editor."),
					FSlateIcon(FAppStyle::GetAppStyleSetName(), TEXT("Icons.Details"))));
			}));
	}
}

void FFancyDetailsEditorModule::RegisterConsoleCommands()
{
	IConsoleObject* OpenCmd = IConsoleManager::Get().RegisterConsoleCommand(
		TEXT("FancyDetails.Open"),
		TEXT("Open a UObject / DataAsset / Data-Only Blueprint in FancyDetails. Usage: FancyDetails.Open /Game/Path/Asset"),
		FConsoleCommandWithArgsDelegate::CreateRaw(this, &FFancyDetailsEditorModule::HandleOpenCommand),
		ECVF_Default);

	if (OpenCmd != nullptr)
	{
		RegisteredConsoleCommands.Add(OpenCmd);
	}
}

void FFancyDetailsEditorModule::UnregisterConsoleCommands()
{
	for (IConsoleObject* Cmd : RegisteredConsoleCommands)
	{
		if (Cmd != nullptr)
		{
			IConsoleManager::Get().UnregisterConsoleObject(Cmd);
		}
	}
	RegisteredConsoleCommands.Empty();
}

void FFancyDetailsEditorModule::HandleOpenCommand(const TArray<FString>& Args)
{
	if (Args.Num() == 0)
	{
		UE_LOG(LogFancyDetails, Warning, TEXT("[FancyDetails] 사용법: FancyDetails.Open <에셋경로>"));
		return;
	}

	UObject* LoadedObj = StaticLoadObject(UObject::StaticClass(), nullptr, *Args[0]);
	if (LoadedObj == nullptr)
	{
		UE_LOG(LogFancyDetails, Warning, TEXT("[FancyDetails] 객체를 찾지 못함 | Path=%s"), *Args[0]);
		return;
	}

	OpenDetails(LoadedObj);
}

void FFancyDetailsEditorModule::CleanupClosedTabs()
{
	for (auto It = OpenTabsByObject.CreateIterator(); It; ++It)
	{
		if (It.Key().IsValid() == false || It.Value().IsValid() == false)
		{
			It.RemoveCurrent();
		}
	}
}

#undef LOCTEXT_NAMESPACE

IMPLEMENT_MODULE(FFancyDetailsEditorModule, FancyDetailsEditor)

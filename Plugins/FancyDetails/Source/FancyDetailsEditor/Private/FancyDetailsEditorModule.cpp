#include "FancyDetailsEditorModule.h"

#include "ContentBrowserMenuContexts.h"
#include "Core/FancyDetailsContext.h"
#include "Core/FancyPanelRegistry.h"
#include "Engine/Blueprint.h"
#include "Engine/DataAsset.h"
#include "FancyDetailsCoreModule.h"
#include "FancyDetailsToolMenuContext.h"
#include "Framework/Docking/TabManager.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "HAL/IConsoleManager.h"
#include "HotReload/FancyStyleHotReloadWatcher.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Panels/SFancyAssetBrowserPanel.h"
#include "Panels/SFancyCategoryDetailsPanel.h"
#include "Panels/SFancyDetailsWindow.h"
#include "Panels/SFancyMasterDetailPanel.h"
#include "Panels/SFancyPreview2DPanel.h"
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

		Registry.RegisterPanelFactory(
			FName(TEXT("Preview2D")),
			FOnCreateFancyPanel::CreateLambda([](const FFancyPanelBuildArgs& Args) -> TSharedPtr<SWidget>
			{
				if (Args.Context.IsValid() == false)
				{
					return nullptr;
				}
				TSharedRef<SFancyPreview2DPanel> Panel = SNew(SFancyPreview2DPanel)
					.Context(Args.Context);
				if (Args.OutPreviewControl != nullptr)
				{
					*Args.OutPreviewControl = Panel;
				}
				return Panel;
			}));

		Registry.RegisterPanelFactory(
			FName(TEXT("AssetBrowser")),
			FOnCreateFancyPanel::CreateLambda([](const FFancyPanelBuildArgs& Args) -> TSharedPtr<SWidget>
			{
				if (Args.Context.IsValid() == false)
				{
					return nullptr;
				}
				return SNew(SFancyAssetBrowserPanel)
					.Context(Args.Context);
			}));
	}

	void UnregisterBuiltinPanelFactories()
	{
		FFancyPanelRegistry& Registry = FFancyPanelRegistry::Get();
		Registry.UnregisterPanelFactory(FName(TEXT("CategoryDetails")));
		Registry.UnregisterPanelFactory(FName(TEXT("MasterDetail")));
		Registry.UnregisterPanelFactory(FName(TEXT("Preview2D")));
		Registry.UnregisterPanelFactory(FName(TEXT("AssetBrowser")));
	}
}

const FName FFancyDetailsEditorModule::ToolbarMenuName(TEXT("FancyDetails.Toolbar"));

void FFancyDetailsEditorModule::StartupModule()
{
	FancyDetailsEditorModulePrivate::RegisterBuiltinPanelFactories();

	HotReloadWatcher = MakeShared<FFancyStyleHotReloadWatcher>();
	HotReloadWatcher->StartWatching();

	UToolMenus::RegisterStartupCallback(
		FSimpleMulticastDelegate::FDelegate::CreateRaw(this, &FFancyDetailsEditorModule::RegisterMenus));

	RegisterConsoleCommands();
}

void FFancyDetailsEditorModule::ShutdownModule()
{
	UnregisterConsoleCommands();
	if (HotReloadWatcher.IsValid())
	{
		HotReloadWatcher->StopWatching();
		HotReloadWatcher.Reset();
	}
	UToolMenus::UnRegisterStartupCallback(this);
	UToolMenus::UnregisterOwner(this);
	FancyDetailsEditorModulePrivate::UnregisterBuiltinPanelFactories();
	OpenTabs.Empty();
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

	for (const FOpenTabEntry& Entry : OpenTabs)
	{
		TSharedPtr<SDockTab> ExistingTab = Entry.Tab.Pin();
		TSharedPtr<FFancyDetailsContext> ExistingCtx = Entry.Context.Pin();
		if (ExistingTab.IsValid() == false || ExistingCtx.IsValid() == false)
		{
			continue;
		}
		if (ExistingCtx->GetDisplayObject() == TargetObject || ExistingCtx->GetTargetObject() == TargetObject)
		{
			ExistingTab->ActivateInParent(ETabActivationCause::SetDirectly);
			return ExistingTab;
		}
	}

	const FText TabTitle = FText::Format(
		LOCTEXT("DetailsTabTitleFmt", "Fancy: {0}"),
		FText::FromString(TargetObject->GetName()));

	TSharedRef<SFancyDetailsWindow> DetailsWindow = SNew(SFancyDetailsWindow)
		.TargetObject(TargetObject);

	TSharedRef<SDockTab> NewTab = SNew(SDockTab)
		.TabRole(ETabRole::NomadTab)
		.Label(TabTitle)
		[
			DetailsWindow
		];

	TSharedRef<FFancyDetailsContext> WindowContext = DetailsWindow->GetContext();
	TWeakPtr<SDockTab> TabWeak = NewTab;
	TWeakPtr<FFancyDetailsContext> ContextWeak = WindowContext;

	// 에셋 브라우저 전환·BP 리컴파일 교체 시 탭 제목을 현재 대표 대상과 동기화한다.
	const FDelegateHandle TargetChangedHandle = WindowContext->OnTargetChangedEvent.AddLambda(
		[this, TabWeak, ContextWeak](UObject*)
		{
			HandleTabTargetChanged(TabWeak, ContextWeak);
		});

	NewTab->SetOnTabClosed(SDockTab::FOnTabClosedCallback::CreateLambda(
		[this, TabWeak, ContextWeak, TargetChangedHandle](TSharedRef<SDockTab> ClosedTab)
		{
			if (TSharedPtr<FFancyDetailsContext> PinnedCtx = ContextWeak.Pin())
			{
				PinnedCtx->OnTargetChangedEvent.Remove(TargetChangedHandle);
			}

			OpenTabs.RemoveAll([&ClosedTab](const FOpenTabEntry& Entry)
			{
				TSharedPtr<SDockTab> PinnedTab = Entry.Tab.Pin();
				return PinnedTab.IsValid() == false || PinnedTab == ClosedTab;
			});
		}));

	FOpenTabEntry NewEntry;
	NewEntry.Tab = NewTab;
	NewEntry.Context = WindowContext;
	OpenTabs.Add(MoveTemp(NewEntry));

	FGlobalTabmanager::Get()->InsertNewDocumentTab(
		FancyDetailsEditorModulePrivate::StandaloneToolkitPlaceholderId,
		FTabManager::ESearchPreference::PreferLiveTab,
		NewTab);

	UE_LOG(LogFancyDetails, Log, TEXT("[FancyDetails] 창 열림 | Object=%s Class=%s"),
		*TargetObject->GetName(),
		*TargetObject->GetClass()->GetName());

	return NewTab;
}

void FFancyDetailsEditorModule::EnsureToolbarMenuRegistered()
{
	UToolMenus* ToolMenus = UToolMenus::TryGet();
	if (ToolMenus == nullptr || ToolMenus->IsMenuRegistered(ToolbarMenuName))
	{
		return;
	}
	RegisterToolbarMenu();
}

void FFancyDetailsEditorModule::HandleTabTargetChanged(TWeakPtr<SDockTab> TabWeak, TWeakPtr<FFancyDetailsContext> ContextWeak)
{
	TSharedPtr<SDockTab> Tab = TabWeak.Pin();
	TSharedPtr<FFancyDetailsContext> Context = ContextWeak.Pin();
	if (Tab.IsValid() == false || Context.IsValid() == false)
	{
		return;
	}

	UObject* DisplayObj = Context->GetDisplayObject();
	if (IsValid(DisplayObj) == false)
	{
		return;
	}

	Tab->SetLabel(FText::Format(
		LOCTEXT("DetailsTabTitleFmt", "Fancy: {0}"),
		FText::FromString(DisplayObj->GetName())));
}

void FFancyDetailsEditorModule::RegisterToolbarMenu()
{
	UToolMenus* ToolMenus = UToolMenus::TryGet();
	if (ToolMenus == nullptr || ToolMenus->IsMenuRegistered(ToolbarMenuName))
	{
		return;
	}

	FToolMenuOwnerScoped OwnerScoped(this);
	UToolMenu* ToolbarMenu = ToolMenus->RegisterMenu(ToolbarMenuName, NAME_None, EMultiBoxType::SlimHorizontalToolBar);
	if (ToolbarMenu == nullptr)
	{
		return;
	}

	FToolMenuSection& ViewSection = ToolbarMenu->AddSection(TEXT("View"));
	ViewSection.AddDynamicEntry(TEXT("FancyViewControls"), FNewToolMenuSectionDelegate::CreateLambda(
		[](FToolMenuSection& InSection)
		{
			const UFancyDetailsToolMenuContext* MenuCtx = InSection.FindContext<UFancyDetailsToolMenuContext>();
			if (MenuCtx == nullptr)
			{
				return;
			}

			TWeakPtr<FFancyDetailsContext> ContextWeak = MenuCtx->ContextWeak;
			TFunction<void()> ToggleBrowserFn = MenuCtx->OnToggleBrowser;
			TFunction<bool()> IsBrowserVisibleFn = MenuCtx->IsBrowserToggleVisible;
			TFunction<void()> TogglePreviewFn = MenuCtx->OnTogglePreview;
			TFunction<bool()> IsPreviewToggleVisibleFn = MenuCtx->IsPreviewToggleVisible;
			TFunction<bool()> IsPreviewVisibleFn = MenuCtx->IsPreviewVisible;
			TFunction<void()> ToggleFullOverrideFn = MenuCtx->OnToggleFullOverride;
			TFunction<bool()> IsFullOverrideAvailableFn = MenuCtx->IsFullOverrideAvailable;
			TFunction<bool()> IsFullOverrideActiveFn = MenuCtx->IsFullOverrideActive;

			if (IsFullOverrideAvailableFn && IsFullOverrideAvailableFn())
			{
				InSection.AddEntry(FToolMenuEntry::InitToolBarButton(
					TEXT("ToggleFullOverride"),
					FUIAction(FExecuteAction::CreateLambda([ToggleFullOverrideFn]()
					{
						if (ToggleFullOverrideFn)
						{
							ToggleFullOverrideFn();
						}
					})),
					TAttribute<FText>::CreateLambda([IsFullOverrideActiveFn]() -> FText
					{
						const bool bActive = IsFullOverrideActiveFn && IsFullOverrideActiveFn();
						return bActive
							? LOCTEXT("FullOverrideCustomLabel", "View: Custom")
							: LOCTEXT("FullOverrideAutoLabel", "View: Auto");
					}),
					LOCTEXT("FullOverrideToggleTip", "Switch between Full Custom UMG layout and Automatic FancyDetails layout.")));
			}

			if (IsBrowserVisibleFn && IsBrowserVisibleFn())
			{
				InSection.AddEntry(FToolMenuEntry::InitToolBarButton(
					TEXT("ToggleAssetBrowser"),
					FUIAction(FExecuteAction::CreateLambda([ToggleBrowserFn]()
					{
						if (ToggleBrowserFn)
						{
							ToggleBrowserFn();
						}
					})),
					LOCTEXT("BrowserToggleBtn", "Assets"),
					LOCTEXT("BrowserToggleTip", "Toggle same-class asset browser drawer.")));
			}

			if (IsPreviewToggleVisibleFn && IsPreviewToggleVisibleFn())
			{
				InSection.AddEntry(FToolMenuEntry::InitToolBarButton(
					TEXT("TogglePreviewPanel"),
					FUIAction(FExecuteAction::CreateLambda([TogglePreviewFn]()
					{
						if (TogglePreviewFn)
						{
							TogglePreviewFn();
						}
					})),
					TAttribute<FText>::CreateLambda([IsPreviewVisibleFn]() -> FText
					{
						const bool bShown = IsPreviewVisibleFn && IsPreviewVisibleFn();
						return bShown
							? LOCTEXT("PreviewToggleOn", "Preview: On")
							: LOCTEXT("PreviewToggleOff", "Preview: Off");
					}),
					LOCTEXT("PreviewToggleTip", "Toggle 2D/3D Auto-Preview panel (soft assets stay unloaded while hidden).")));
			}

			InSection.AddEntry(FToolMenuEntry::InitComboButton(
				TEXT("ThemeSelector"),
				FUIAction(),
				FOnGetContent::CreateLambda([ContextWeak]() -> TSharedRef<SWidget>
				{
					FMenuBuilder MenuBuilder(/*bInShouldCloseWindowAfterMenuSelection*/ true, nullptr);
					for (const FFancyThemeData& Theme : FFancyThemeData::GetAvailableThemes())
					{
						const FName ThemeName = Theme.ThemeName;
						MenuBuilder.AddMenuEntry(
							Theme.DisplayName,
							FText::Format(LOCTEXT("ThemeMenuItemTip", "Apply color theme '{0}'."), Theme.DisplayName),
							FSlateIcon(),
							FUIAction(FExecuteAction::CreateLambda([ContextWeak, ThemeName]()
							{
								if (TSharedPtr<FFancyDetailsContext> Ctx = ContextWeak.Pin())
								{
									Ctx->SetThemeByName(ThemeName);
								}
							})));
					}
					return MenuBuilder.MakeWidget();
				}),
				TAttribute<FText>::CreateLambda([ContextWeak]() -> FText
				{
					if (TSharedPtr<FFancyDetailsContext> Ctx = ContextWeak.Pin())
					{
						return FText::Format(LOCTEXT("ThemeBtnFmt", "Theme: {0}"), Ctx->GetTheme().DisplayName);
					}
					return LOCTEXT("ThemeBtnFallback", "Theme");
				}),
				LOCTEXT("ThemeBtnTip", "Select color theme preset.")));

			InSection.AddEntry(FToolMenuEntry::InitToolBarButton(
				TEXT("ToggleDensity"),
				FUIAction(FExecuteAction::CreateLambda([ContextWeak]()
				{
					if (TSharedPtr<FFancyDetailsContext> Ctx = ContextWeak.Pin())
					{
						Ctx->SetUseCardStyle(Ctx->GetUseCardStyle() == false);
					}
				})),
				TAttribute<FText>::CreateLambda([ContextWeak]() -> FText
				{
					if (TSharedPtr<FFancyDetailsContext> Ctx = ContextWeak.Pin())
					{
						return Ctx->GetUseCardStyle()
							? LOCTEXT("CardDensityLabel", "Style: Card")
							: LOCTEXT("ClassicDensityLabel", "Style: Classic");
					}
					return LOCTEXT("ClassicDensityLabel", "Style: Classic");
				}),
				LOCTEXT("DensityToggleTip", "Switch DetailsView density between Classic and Card.")));
		}));

	FToolMenuSection& ActionsSection = ToolbarMenu->AddSection(TEXT("Actions"));
	ActionsSection.AddDynamicEntry(TEXT("FancyActionFunctions"), FNewToolMenuSectionDelegate::CreateLambda(
		[](FToolMenuSection& InSection)
		{
			const UFancyDetailsToolMenuContext* MenuCtx = InSection.FindContext<UFancyDetailsToolMenuContext>();
			TSharedPtr<FFancyDetailsContext> Ctx = (MenuCtx != nullptr) ? MenuCtx->GetContext() : nullptr;
			if (Ctx.IsValid() == false)
			{
				return;
			}

			TWeakPtr<FFancyDetailsContext> ContextWeak = Ctx;
			for (const FFancyActionFunctionSpec& ActionSpec : Ctx->GetLayoutModel().ActionFunctions)
			{
				const FName FuncName = ActionSpec.FunctionName;
				InSection.AddEntry(FToolMenuEntry::InitToolBarButton(
					FName(*(TEXT("FancyAction_") + FuncName.ToString())),
					FUIAction(FExecuteAction::CreateLambda([ContextWeak, FuncName]()
					{
						if (TSharedPtr<FFancyDetailsContext> PinnedCtx = ContextWeak.Pin())
						{
							PinnedCtx->InvokeActionFunction(FuncName);
						}
					})),
					ActionSpec.DisplayName,
					ActionSpec.ToolTip));
			}
		}));

	FToolMenuSection& ToolsSection = ToolbarMenu->AddSection(TEXT("Tools"));
	ToolsSection.AddDynamicEntry(TEXT("FancyToolsControls"), FNewToolMenuSectionDelegate::CreateLambda(
		[](FToolMenuSection& InSection)
		{
			const UFancyDetailsToolMenuContext* MenuCtx = InSection.FindContext<UFancyDetailsToolMenuContext>();
			if (MenuCtx == nullptr)
			{
				return;
			}

			TFunction<void()> RevalidateFn = MenuCtx->OnRevalidateRequested;
			TFunction<void()> SaveStyleFn = MenuCtx->OnSaveStyleRequested;

			InSection.AddEntry(FToolMenuEntry::InitToolBarButton(
				TEXT("Revalidate"),
				FUIAction(FExecuteAction::CreateLambda([RevalidateFn]()
				{
					if (RevalidateFn)
					{
						RevalidateFn();
					}
				})),
				LOCTEXT("RevalidateBtn", "Revalidate"),
				LOCTEXT("RevalidateTip", "Run IsDataValid immediately.")));

			InSection.AddEntry(FToolMenuEntry::InitToolBarButton(
				TEXT("SaveStyle"),
				FUIAction(FExecuteAction::CreateLambda([SaveStyleFn]()
				{
					if (SaveStyleFn)
					{
						SaveStyleFn();
					}
				})),
				LOCTEXT("SaveStyleBtn", "Save Style"),
				LOCTEXT("SaveStyleTip", "Export current layout and theme to Saved/Config/FancyDetails/.")));
		}));
}

void FFancyDetailsEditorModule::RegisterMenus()
{
	RegisterToolbarMenu();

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
	OpenTabs.RemoveAll([](const FOpenTabEntry& Entry)
	{
		return Entry.Tab.IsValid() == false || Entry.Context.IsValid() == false;
	});
}

#undef LOCTEXT_NAMESPACE

IMPLEMENT_MODULE(FFancyDetailsEditorModule, FancyDetailsEditor)

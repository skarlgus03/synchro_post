#include "FancyDetailsDataBridgeModule.h"

#include "Core/FancyDetailsContext.h"
#include "DataBridgePipeline.h"
#include "DataBridgeRegistry.h"
#include "DataBridgeTypes.h"
#include "FancyDetailsEditorModule.h"
#include "FancyDetailsToolMenuContext.h"
#include "FancySidecarExporter.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/FileManager.h"
#include "Interfaces/DataBridgeFormat.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Styling/AppStyle.h"
#include "ToolMenus.h"
#include "Widgets/SFancyDataBridgeDiffWindow.h"
#include "Widgets/SWindow.h"

DEFINE_LOG_CATEGORY(LogFancyDetailsDataBridge);

#define LOCTEXT_NAMESPACE "FFancyDetailsDataBridgeModule"

namespace FancyDetailsDataBridgePrivate
{
	bool WriteDataBridgeJson(const TSharedRef<FDataBridgeObject>& Root, const FString& OutFilePath, FDataBridgeContext& Ctx)
	{
		const IDataBridgeFormat* JsonFormat = FDataBridgeRegistry::FindFormatByExtension(TEXT("json"));
		FString Text;
		if (JsonFormat == nullptr || JsonFormat->Write(Root, Text, Ctx) == false)
		{
			return false;
		}

		const FString Dir = FPaths::GetPath(OutFilePath);
		if (Dir.IsEmpty() == false)
		{
			IFileManager::Get().MakeDirectory(*Dir, true);
		}

		return FFileHelper::SaveStringToFile(Text, *OutFilePath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	}
}

void FFancyDetailsDataBridgeModule::StartupModule()
{
	UToolMenus::RegisterStartupCallback(
		FSimpleMulticastDelegate::FDelegate::CreateRaw(this, &FFancyDetailsDataBridgeModule::RegisterToolbarExtensions));
}

void FFancyDetailsDataBridgeModule::ShutdownModule()
{
	if (TSharedPtr<SWindow> OpenWindow = OpenDryRunWindowWeak.Pin())
	{
		OpenWindow->RequestDestroyWindow();
	}
	OpenDryRunWindowWeak.Reset();
	OpenDryRunWidgetWeak.Reset();

	UToolMenus::UnRegisterStartupCallback(this);
	UToolMenus::UnregisterOwner(this);
	bToolbarRegistered = false;
}

FFancyDetailsDataBridgeModule& FFancyDetailsDataBridgeModule::Get()
{
	return FModuleManager::LoadModuleChecked<FFancyDetailsDataBridgeModule>(TEXT("FancyDetailsDataBridge"));
}

bool FFancyDetailsDataBridgeModule::IsAvailable()
{
	return FModuleManager::Get().IsModuleLoaded(TEXT("FancyDetailsDataBridge"));
}

bool FFancyDetailsDataBridgeModule::CanExportContext(const FFancyDetailsContext* Context, FText* OutDisabledReason)
{
	if (Context == nullptr || IsValid(Context->GetTargetObject()) == false)
	{
		if (OutDisabledReason != nullptr)
		{
			*OutDisabledReason = LOCTEXT("ExportDisabledNoTarget", "No valid target object is open.");
		}
		return false;
	}

	// DataBridge는 UBlueprint CDO 어댑터 대상을 직접 Export하지 않는다(설계 문서 6.1장).
	if (Context->IsBlueprintCDOAdapterActive())
	{
		if (OutDisabledReason != nullptr)
		{
			*OutDisabledReason = LOCTEXT("ExportDisabledBPCDO", "DataBridge Export is disabled for Blueprint CDO adapter targets.");
		}
		return false;
	}

	if (Context->IsTargetAsset() == false)
	{
		if (OutDisabledReason != nullptr)
		{
			*OutDisabledReason = LOCTEXT("ExportDisabledNotAsset", "Target object is not a content asset.");
		}
		return false;
	}

	return true;
}

bool FFancyDetailsDataBridgeModule::CanDescribeContext(const FFancyDetailsContext* Context)
{
	return Context != nullptr && IsValid(Context->GetTargetObject());
}

bool FFancyDetailsDataBridgeModule::ExportContextAsset(
	const FFancyDetailsContext* Context,
	FString* OutExportJsonPath,
	FString* OutSidecarPath)
{
	if (CanExportContext(Context) == false)
	{
		return false;
	}

	UObject* TargetObj = Context->GetTargetObject();
	FDataBridgeContext Ctx;
	UObject* Targets[] = { TargetObj };
	TSharedPtr<FDataBridgeObject> Root = FDataBridgePipeline::Export(Targets, Ctx);
	if (Root.IsValid() == false || Ctx.HasErrors())
	{
		UE_LOG(LogFancyDetailsDataBridge, Error, TEXT("[FancyDetailsDataBridge] Export 실패 | Asset=%s\n%s"),
			*TargetObj->GetPathName(), *Ctx.BuildReport());
		return false;
	}

	const FString BaseDir = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("DataBridge"));
	const FString ExportPath = BaseDir / FString::Printf(TEXT("Export_%s.json"), *TargetObj->GetName());
	if (FancyDetailsDataBridgePrivate::WriteDataBridgeJson(Root.ToSharedRef(), ExportPath, Ctx) == false)
	{
		UE_LOG(LogFancyDetailsDataBridge, Error, TEXT("[FancyDetailsDataBridge] Export JSON 저장 실패 | Path=%s"), *ExportPath);
		return false;
	}

	if (IsAvailable())
	{
		Get().SetLastExportedFilePath(ExportPath);
	}

	const FString SidecarPath = BaseDir / FString::Printf(TEXT("Export_%s.ui.json"), *TargetObj->GetName());
	FFancySidecarExportOptions SidecarOpts;
	SidecarOpts.bExtractThumbnails = false;
	SidecarOpts.bIncludeLayoutSummary = true;
	const UObject* SidecarTargets[] = { TargetObj };
	const bool bSidecarSaved = FFancySidecarExporter::ExportAssetsToFile(SidecarTargets, SidecarPath, SidecarOpts);
	if (bSidecarSaved == false)
	{
		UE_LOG(LogFancyDetailsDataBridge, Warning, TEXT("[FancyDetailsDataBridge] 사이드카 저장 실패 | Path=%s"), *SidecarPath);
	}

	if (OutExportJsonPath != nullptr)
	{
		*OutExportJsonPath = ExportPath;
	}
	if (OutSidecarPath != nullptr && bSidecarSaved)
	{
		*OutSidecarPath = SidecarPath;
	}

	UE_LOG(LogFancyDetailsDataBridge, Log, TEXT("[FancyDetailsDataBridge] Export 완료 | Export=%s Sidecar=%s"),
		*ExportPath, bSidecarSaved ? *SidecarPath : TEXT("(failed)"));
	return bSidecarSaved;
}

bool FFancyDetailsDataBridgeModule::DescribeContextClass(const FFancyDetailsContext* Context, FString* OutDescribeJsonPath)
{
	if (CanDescribeContext(Context) == false)
	{
		return false;
	}

	const UClass* TargetClass = Context->GetTargetObject()->GetClass();
	FDataBridgeContext Ctx;
	TSharedPtr<FDataBridgeObject> Root = FDataBridgePipeline::Describe(TargetClass, Ctx);
	if (Root.IsValid() == false || Ctx.HasErrors())
	{
		UE_LOG(LogFancyDetailsDataBridge, Error, TEXT("[FancyDetailsDataBridge] Describe 실패 | Class=%s\n%s"),
			*TargetClass->GetPathName(), *Ctx.BuildReport());
		return false;
	}

	const FString BaseDir = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("DataBridge"));
	const FString DescribePath = BaseDir / FString::Printf(TEXT("Describe_%s.json"), *TargetClass->GetName());
	if (FancyDetailsDataBridgePrivate::WriteDataBridgeJson(Root.ToSharedRef(), DescribePath, Ctx) == false)
	{
		UE_LOG(LogFancyDetailsDataBridge, Error, TEXT("[FancyDetailsDataBridge] Describe JSON 저장 실패 | Path=%s"), *DescribePath);
		return false;
	}

	if (OutDescribeJsonPath != nullptr)
	{
		*OutDescribeJsonPath = DescribePath;
	}

	UE_LOG(LogFancyDetailsDataBridge, Log, TEXT("[FancyDetailsDataBridge] Describe 완료 | Class=%s Out=%s"),
		*TargetClass->GetName(), *DescribePath);
	return true;
}

TSharedPtr<SWindow> FFancyDetailsDataBridgeModule::OpenDryRunWindow(const FString& InitialFilePath)
{
	if (FSlateApplication::IsInitialized() == false)
	{
		return nullptr;
	}

	const FString EffectivePath = InitialFilePath.IsEmpty() ? LastExportedFilePath : InitialFilePath;

	if (TSharedPtr<SWindow> ExistingWindow = OpenDryRunWindowWeak.Pin())
	{
		if (EffectivePath.IsEmpty() == false)
		{
			if (TSharedPtr<SFancyDataBridgeDiffWindow> ExistingWidget = OpenDryRunWidgetWeak.Pin())
			{
				ExistingWidget->SetFilePath(EffectivePath, /*bDoRunDryRun*/ false);
			}
		}
		ExistingWindow->BringToFront();
		return ExistingWindow;
	}

	TSharedRef<SFancyDataBridgeDiffWindow> DiffWidget = SNew(SFancyDataBridgeDiffWindow)
		.InitialFilePath(EffectivePath);

	TSharedRef<SWindow> NewWindow = SNew(SWindow)
		.Title(LOCTEXT("DryRunWindowTitle", "FancyDetails — DataBridge Dry-Run Diff"))
		.ClientSize(FVector2D(820.0f, 560.0f))
		.SupportsMaximize(true)
		.SupportsMinimize(true)
		[
			DiffWidget
		];

	OpenDryRunWindowWeak = NewWindow;
	OpenDryRunWidgetWeak = DiffWidget;
	FSlateApplication::Get().AddWindow(NewWindow);
	return NewWindow;
}

void FFancyDetailsDataBridgeModule::RegisterToolbarExtensions()
{
	if (bToolbarRegistered)
	{
		return;
	}

	UToolMenus* ToolMenus = UToolMenus::TryGet();
	if (ToolMenus == nullptr)
	{
		return;
	}

	FToolMenuOwnerScoped OwnerScoped(this);
	// UToolMenus::ExtendMenu는 메뉴가 아직 RegisterMenu되기 전에도 확장을 미리 등록한다 (ToolMenus.cpp:3295-3315).
	UToolMenu* ToolbarMenu = ToolMenus->ExtendMenu(FFancyDetailsEditorModule::ToolbarMenuName);
	if (ToolbarMenu == nullptr)
	{
		return;
	}

	FToolMenuSection& ToolsSection = ToolbarMenu->FindOrAddSection(TEXT("Tools"));
	ToolsSection.AddDynamicEntry(TEXT("FancyDetailsDataBridgeActions"), FNewToolMenuSectionDelegate::CreateLambda(
		[](FToolMenuSection& InSection)
		{
			const UFancyDetailsToolMenuContext* MenuCtx = InSection.FindContext<UFancyDetailsToolMenuContext>();
			if (MenuCtx == nullptr)
			{
				return;
			}

			TWeakPtr<FFancyDetailsContext> ContextWeak = MenuCtx->ContextWeak;

			InSection.AddEntry(FToolMenuEntry::InitToolBarButton(
				TEXT("DataBridgeExport"),
				FUIAction(
					FExecuteAction::CreateLambda([ContextWeak]()
					{
						if (TSharedPtr<FFancyDetailsContext> Ctx = ContextWeak.Pin())
						{
							ExportContextAsset(Ctx.Get());
						}
					}),
					FCanExecuteAction::CreateLambda([ContextWeak]() -> bool
					{
						TSharedPtr<FFancyDetailsContext> Ctx = ContextWeak.Pin();
						return CanExportContext(Ctx.Get());
					})),
				LOCTEXT("ToolbarExportLabel", "DB: Export"),
				TAttribute<FText>::CreateLambda([ContextWeak]() -> FText
				{
					TSharedPtr<FFancyDetailsContext> Ctx = ContextWeak.Pin();
					FText DisabledReason;
					if (CanExportContext(Ctx.Get(), &DisabledReason) == false)
					{
						return DisabledReason;
					}
					return LOCTEXT("ToolbarExportTip", "Export current asset via DataBridge (databridge/1 + *.ui.json) to Saved/DataBridge/.");
				}),
				FSlateIcon(FAppStyle::GetAppStyleSetName(), TEXT("Icons.Export"))));

			InSection.AddEntry(FToolMenuEntry::InitToolBarButton(
				TEXT("DataBridgeDescribe"),
				FUIAction(
					FExecuteAction::CreateLambda([ContextWeak]()
					{
						if (TSharedPtr<FFancyDetailsContext> Ctx = ContextWeak.Pin())
						{
							DescribeContextClass(Ctx.Get());
						}
					}),
					FCanExecuteAction::CreateLambda([ContextWeak]() -> bool
					{
						TSharedPtr<FFancyDetailsContext> Ctx = ContextWeak.Pin();
						return CanDescribeContext(Ctx.Get());
					})),
				LOCTEXT("ToolbarDescribeLabel", "DB: Describe"),
				LOCTEXT("ToolbarDescribeTip", "Generate DataBridge schema description (databridge-describe/1) for this class."),
				FSlateIcon(FAppStyle::GetAppStyleSetName(), TEXT("Icons.Info"))));

			// 모듈 언로드 후 기존 열린 창의 버튼이 댕글링 포인터를 호출하지 않도록 IsAvailable() 경유로 조회한다.
			InSection.AddEntry(FToolMenuEntry::InitToolBarButton(
				TEXT("DataBridgeDryRun"),
				FUIAction(FExecuteAction::CreateLambda([]()
				{
					if (FFancyDetailsDataBridgeModule::IsAvailable())
					{
						FFancyDetailsDataBridgeModule::Get().OpenDryRunWindow();
					}
				})),
				LOCTEXT("ToolbarDryRunLabel", "DB: Dry-Run..."),
				LOCTEXT("ToolbarDryRunTip", "Open DataBridge Dry-Run Diff review window with stale-edit guard and undoable Commit."),
				FSlateIcon(FAppStyle::GetAppStyleSetName(), TEXT("Icons.Play"))));
		}));

	bToolbarRegistered = true;
}

#undef LOCTEXT_NAMESPACE

IMPLEMENT_MODULE(FFancyDetailsDataBridgeModule, FancyDetailsDataBridge)

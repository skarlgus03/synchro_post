#include "Panels/SFancyUMGHostPanel.h"

#include "Blueprint/UserWidget.h"
#include "Core/FancyDetailsContext.h"
#include "Core/FancyTheme.h"
#include "Engine/Blueprint.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/World.h"
#include "FancyDetailsCoreModule.h"
#include "Interfaces/FancyPreviewWidget.h"
#include "Styling/AppStyle.h"
#include "Subsystem/FancyUMGHostSubsystem.h"
#include "Widgets/FancyDetailsWidgetBase.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "SFancyUMGHostPanel"

SFancyUMGHostPanel::~SFancyUMGHostPanel()
{
	UnbindBlueprintCompileDelegate();
	ReleaseCurrentWidget(/*bDoKeepPendingRebuild*/ false);

	if (UFancyUMGHostSubsystem* Subsystem = UFancyUMGHostSubsystem::Get())
	{
		Subsystem->UnregisterHostPanel(this);
	}

	if (Context.IsValid())
	{
		if (TargetChangedHandle.IsValid())
		{
			Context->OnTargetChangedEvent.Remove(TargetChangedHandle);
			TargetChangedHandle.Reset();
		}
		if (SelectionChangedHandle.IsValid())
		{
			Context->OnSelectionChangedEvent.Remove(SelectionChangedHandle);
			SelectionChangedHandle.Reset();
		}
		if (LayoutChangedHandle.IsValid())
		{
			Context->OnLayoutChangedEvent.Remove(LayoutChangedHandle);
			LayoutChangedHandle.Reset();
		}
		if (DataEditedHandle.IsValid())
		{
			Context->OnDataEditedEvent.Remove(DataEditedHandle);
			DataEditedHandle.Reset();
		}
	}
}

void SFancyUMGHostPanel::Construct(const FArguments& InArgs)
{
	Context = InArgs._Context;
	HostMode = InArgs._HostMode;
	FixedWidgetClassPath = InArgs._FixedWidgetClassPath;

	// PreviewSlot은 SFancyDetailsWindow가 표시 모드를 확정한 뒤 SetPanelShown(true)로 지연 생성한다.
	bIsPanelShown = (HostMode != EFancyUMGHostMode::PreviewSlot);

	ChildSlot
	[
		SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
		.BorderBackgroundColor(this, &SFancyUMGHostPanel::GetPanelBackgroundColor)
		.Padding(2.0f)
		[
			SAssignNew(ContentHost, SBox)
		]
	];

	if (UFancyUMGHostSubsystem* Subsystem = UFancyUMGHostSubsystem::Get())
	{
		Subsystem->RegisterHostPanel(StaticCastSharedRef<SFancyUMGHostPanel>(AsShared()));
	}

	if (Context.IsValid())
	{
		TargetChangedHandle = Context->OnTargetChangedEvent.AddSP(this, &SFancyUMGHostPanel::HandleTargetChanged);
		SelectionChangedHandle = Context->OnSelectionChangedEvent.AddSP(this, &SFancyUMGHostPanel::HandleSelectionChanged);
		LayoutChangedHandle = Context->OnLayoutChangedEvent.AddSP(this, &SFancyUMGHostPanel::HandleLayoutChanged);
		DataEditedHandle = Context->OnDataEditedEvent.AddSP(this, &SFancyUMGHostPanel::HandleDataEdited);
	}

	bLastHasPreviewItem = HasPreviewItems();
	if (bIsPanelShown)
	{
		EnsureWidgetSynced();
	}
}

void SFancyUMGHostPanel::RefreshItems()
{
	const bool bHasNow = HasPreviewItems();
	const bool bChanged = (bHasNow != bLastHasPreviewItem);
	bLastHasPreviewItem = bHasNow;

	if (bHasNow == false)
	{
		ReleaseCurrentWidget(/*bDoKeepPendingRebuild*/ false);
		UnbindBlueprintCompileDelegate();
		ActiveWidgetClass.Reset();
		ActiveWidgetClassPath.Reset();
	}
	else if (bIsPanelShown)
	{
		EnsureWidgetSynced();
		PushDataToWidget(/*bIsDataEditedNotification*/ true);
	}

	if (bChanged)
	{
		PreviewItemsUpdatedEvent.Broadcast();
	}
}

void SFancyUMGHostPanel::SetPanelShown(bool bDoShow)
{
	if (bIsPanelShown == bDoShow)
	{
		return;
	}

	bIsPanelShown = bDoShow;
	if (bIsPanelShown)
	{
		EnsureWidgetSynced();
	}
}

int32 SFancyUMGHostPanel::GetPreviewItemCount() const
{
	return HasPreviewItems() ? 1 : 0;
}

bool SFancyUMGHostPanel::HasPreviewItems() const
{
	return ResolveActiveWidgetClassPath().IsEmpty() == false;
}

void SFancyUMGHostPanel::HandleWorldTearingDown(UWorld* World)
{
	UUserWidget* Widget = HostedWidget.Get();
	if (Widget == nullptr)
	{
		return;
	}

	if (World == nullptr || Widget->GetWorld() == World || Widget->GetOuter() == World)
	{
		ReleaseCurrentWidget(/*bDoKeepPendingRebuild*/ true);
	}
}

void SFancyUMGHostPanel::HandleWorldReady()
{
	if (bIsPanelShown == false)
	{
		return;
	}

	if (bNeedsRebuildAfterWorldChange == false && (HostedWidget.IsValid() || LastRejectReason.IsEmpty() == false))
	{
		return;
	}

	bNeedsRebuildAfterWorldChange = false;
	RebuildHostedWidget();
}

void SFancyUMGHostPanel::HandlePIEStateChanged(bool bIsStartingPIE)
{
	if (bIsStartingPIE == false && bIsPanelShown)
	{
		if (HostedWidget.IsValid() == false && HasPreviewItems())
		{
			RebuildHostedWidget();
		}
		else if (HostedWidget.IsValid())
		{
			PushDataToWidget(/*bIsDataEditedNotification*/ false);
		}
	}
}

void SFancyUMGHostPanel::HandleBlueprintGeneratedClassUnloaded(UBlueprintGeneratedClass* UnloadedBPGC)
{
	if (UnloadedBPGC == nullptr)
	{
		return;
	}

	if (ActiveWidgetClass.Get() == UnloadedBPGC)
	{
		ReleaseCurrentWidget(/*bDoKeepPendingRebuild*/ true);
		ActiveWidgetClass.Reset();
	}
}

void SFancyUMGHostPanel::HandleObjectsReplaced(const TMap<UObject*, UObject*>& ReplacementMap)
{
	UObject* OldWidgetObj = HostedWidget.GetEvenIfUnreachable();
	if (OldWidgetObj == nullptr)
	{
		return;
	}

	if (UObject* NewWidgetObj = ReplacementMap.FindRef(OldWidgetObj))
	{
		if (UUserWidget* NewWidget = Cast<UUserWidget>(NewWidgetObj))
		{
			HostedWidget = NewWidget;
		}
	}
}

FString SFancyUMGHostPanel::ResolveActiveWidgetClassPath() const
{
	if (HostMode == EFancyUMGHostMode::PreviewSlot)
	{
		if (Context.IsValid() == false)
		{
			return FString();
		}
		return Context->GetLayoutModel().PreviewWidgetClassPath;
	}

	return FixedWidgetClassPath;
}

FName SFancyUMGHostPanel::BuildCurrentSubContext() const
{
	if (Context.IsValid() == false)
	{
		return NAME_None;
	}

	const FName ContainerPath = Context->GetSelectedContainerPath();
	const int32 ElementIndex = Context->GetSelectedElementIndex();
	if (ContainerPath.IsNone() == false && ElementIndex != INDEX_NONE)
	{
		return FName(*FString::Printf(TEXT("%s[%d]"), *ContainerPath.ToString(), ElementIndex));
	}

	return NAME_None;
}

void SFancyUMGHostPanel::EnsureWidgetSynced()
{
	const FString DesiredPath = ResolveActiveWidgetClassPath();
	if (DesiredPath.IsEmpty())
	{
		ReleaseCurrentWidget(/*bDoKeepPendingRebuild*/ false);
		UnbindBlueprintCompileDelegate();
		ActiveWidgetClass.Reset();
		ActiveWidgetClassPath.Reset();
		LastRejectReason.Reset();
		return;
	}

	const bool bPathChanged = (DesiredPath != ActiveWidgetClassPath);
	if (bPathChanged || HostedWidget.IsValid() == false)
	{
		ActiveWidgetClassPath = DesiredPath;
		RebuildHostedWidget();
	}
	else
	{
		PushDataToWidget(/*bIsDataEditedNotification*/ false);
	}
}

void SFancyUMGHostPanel::RebuildHostedWidget()
{
	ReleaseCurrentWidget(/*bDoKeepPendingRebuild*/ false);
	UnbindBlueprintCompileDelegate();
	ActiveWidgetClass.Reset();
	LastRejectReason.Reset();

	const FString DesiredPath = ResolveActiveWidgetClassPath();
	ActiveWidgetClassPath = DesiredPath;
	if (DesiredPath.IsEmpty())
	{
		return;
	}

	FString RejectReason;
	UClass* ResolvedClass = UFancyUMGHostSubsystem::ResolvePreviewWidgetClassFromPath(DesiredPath, RejectReason);
	if (ResolvedClass == nullptr)
	{
		LastRejectReason = RejectReason;
		ShowWarningPlaceholder(RejectReason);
		return;
	}

	UFancyUMGHostSubsystem* Subsystem = UFancyUMGHostSubsystem::Get();
	if (Subsystem == nullptr)
	{
		LastRejectReason = TEXT("UFancyUMGHostSubsystem을 사용할 수 없음");
		ShowWarningPlaceholder(LastRejectReason);
		return;
	}

	UUserWidget* CreatedWidget = Subsystem->CreateHostedWidget(ResolvedClass, RejectReason);
	if (IsValid(CreatedWidget) == false)
	{
		LastRejectReason = RejectReason;
		ShowWarningPlaceholder(RejectReason);
		return;
	}

	HostedWidget = CreatedWidget;
	ActiveWidgetClass = ResolvedClass;
	++WidgetCreationCount;
	BindBlueprintCompileDelegate(ResolvedClass);

	if (UFancyDetailsWidgetBase* BaseWidget = Cast<UFancyDetailsWidgetBase>(CreatedWidget))
	{
		BaseWidget->BindFancyContext(Context);
	}

	if (ContentHost.IsValid())
	{
		ContentHost->SetContent(CreatedWidget->TakeWidget());
	}

	// TakeWidget() 내부 RebuildWidget()/NativeConstruct()에서 동적 생성된 일반 UWidget·UPanelSlot·중첩 UUserWidget까지
	// 빠짐없이 RF_Transient로 마킹해 레벨 Dirty를 차단한다.
	UFancyUMGHostSubsystem::MarkWidgetTreeTransientRecursive(CreatedWidget);

	PushDataToWidget(/*bIsDataEditedNotification*/ false);
}

void SFancyUMGHostPanel::ReleaseCurrentWidget(bool bDoKeepPendingRebuild)
{
	if (ContentHost.IsValid())
	{
		ContentHost->SetContent(SNullWidget::NullWidget);
	}

	if (UUserWidget* Widget = HostedWidget.GetEvenIfUnreachable())
	{
		if (UFancyUMGHostSubsystem* Subsystem = UFancyUMGHostSubsystem::Get())
		{
			Subsystem->ReleaseHostedWidget(Widget);
		}
		else if (IsValid(Widget))
		{
			Widget->ReleaseSlateResources(/*bReleaseChildren*/ true);
			Widget->Rename(
				nullptr,
				GetTransientPackage(),
				REN_DoNotDirty | REN_DontCreateRedirectors);
		}
	}

	HostedWidget.Reset();
	if (bDoKeepPendingRebuild)
	{
		bNeedsRebuildAfterWorldChange = true;
	}
}

void SFancyUMGHostPanel::PushDataToWidget(bool bIsDataEditedNotification)
{
	UUserWidget* Widget = HostedWidget.Get();
	if (IsValid(Widget) == false || Context.IsValid() == false)
	{
		return;
	}

	UObject* Target = Context->GetTargetObject();
	const FName SubContext = BuildCurrentSubContext();

	if (UFancyDetailsWidgetBase* BaseWidget = Cast<UFancyDetailsWidgetBase>(Widget))
	{
		BaseWidget->BindFancyContext(Context);
	}

	if (Widget->GetClass()->ImplementsInterface(UFancyPreviewWidget::StaticClass()))
	{
		// 에디터 환경에서 BP 이벤트가 실행될 수 있도록 스크립트 실행 가드로 감싼다.
		FEditorScriptExecutionGuard ScriptGuard;
		IFancyPreviewWidget::Execute_SetPreviewData(Widget, Target, SubContext);

		if (bIsDataEditedNotification)
		{
			if (UFancyDetailsWidgetBase* BaseWidget = Cast<UFancyDetailsWidgetBase>(Widget))
			{
				BaseWidget->NotifyTargetDataEdited(Target);
			}
		}

		// BP_OnTargetObjectChanged / BP_OnTargetDataEdited 내부에서 동적 생성·추가된 자식 UWidget·UPanelSlot도
		// 빠짐없이 RF_Transient로 마킹해 에디터 레벨 Dirty를 차단한다.
		UFancyUMGHostSubsystem::MarkWidgetTreeTransientRecursive(Widget);
	}
}

void SFancyUMGHostPanel::ShowWarningPlaceholder(const FString& ReasonText)
{
	if (ContentHost.IsValid() == false)
	{
		return;
	}

	const FFancyThemeData Theme = Context.IsValid() ? Context->GetTheme() : FFancyThemeData::MakeDefaultDark();
	ContentHost->SetContent(
		SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
		.BorderBackgroundColor(Theme.WarningBadgeColor)
		.Padding(FMargin(8.0f))
		[
			SNew(STextBlock)
			.AutoWrapText(true)
			.ColorAndOpacity(FLinearColor::White)
			.Text(FText::Format(
				LOCTEXT("UMGHostRejectedFmt", "[FancyDetailsUMG] {0}"),
				FText::FromString(ReasonText)))
		]);
}

void SFancyUMGHostPanel::BindBlueprintCompileDelegate(UClass* WidgetClass)
{
	UnbindBlueprintCompileDelegate();

	if (WidgetClass == nullptr)
	{
		return;
	}

	if (UBlueprint* SourceBP = Cast<UBlueprint>(WidgetClass->ClassGeneratedBy))
	{
		WatchedBlueprint = SourceBP;
		BlueprintCompiledHandle = SourceBP->OnCompiled().AddSP(
			this,
			&SFancyUMGHostPanel::HandleWidgetBlueprintCompiled);
	}
}

void SFancyUMGHostPanel::UnbindBlueprintCompileDelegate()
{
	if (BlueprintCompiledHandle.IsValid())
	{
		if (UBlueprint* SourceBP = WatchedBlueprint.Get())
		{
			SourceBP->OnCompiled().Remove(BlueprintCompiledHandle);
		}
		BlueprintCompiledHandle.Reset();
	}
	WatchedBlueprint.Reset();
}

void SFancyUMGHostPanel::HandleTargetChanged(UObject* NewTarget)
{
	const bool bHasNow = HasPreviewItems();
	const bool bChanged = (bHasNow != bLastHasPreviewItem);
	bLastHasPreviewItem = bHasNow;

	if (bHasNow == false)
	{
		ReleaseCurrentWidget(/*bDoKeepPendingRebuild*/ false);
		UnbindBlueprintCompileDelegate();
		ActiveWidgetClass.Reset();
		ActiveWidgetClassPath.Reset();
		LastRejectReason.Reset();
	}
	else if (bIsPanelShown)
	{
		EnsureWidgetSynced();
	}
	else
	{
		// 숨김 상태여도 대상이 전환되면 이전 대상·WBP에 묶인 위젯을 즉시 해제해 잔류 참조를 차단한다.
		ReleaseCurrentWidget(/*bDoKeepPendingRebuild*/ false);
		UnbindBlueprintCompileDelegate();
		ActiveWidgetClass.Reset();
		ActiveWidgetClassPath.Reset();
		LastRejectReason.Reset();
	}

	if (bChanged)
	{
		PreviewItemsUpdatedEvent.Broadcast();
	}
}

void SFancyUMGHostPanel::HandleSelectionChanged(FName ContainerPath, int32 ElementIndex)
{
	if (bIsPanelShown && HostedWidget.IsValid())
	{
		PushDataToWidget(/*bIsDataEditedNotification*/ false);
	}
}

void SFancyUMGHostPanel::HandleLayoutChanged()
{
	const bool bHasNow = HasPreviewItems();
	const bool bChanged = (bHasNow != bLastHasPreviewItem);
	bLastHasPreviewItem = bHasNow;

	if (bHasNow == false)
	{
		ReleaseCurrentWidget(/*bDoKeepPendingRebuild*/ false);
		UnbindBlueprintCompileDelegate();
		ActiveWidgetClass.Reset();
		ActiveWidgetClassPath.Reset();
		LastRejectReason.Reset();
	}
	else if (bIsPanelShown)
	{
		EnsureWidgetSynced();
	}
	else if (ResolveActiveWidgetClassPath() != ActiveWidgetClassPath)
	{
		// 숨김 상태에서 스타일 Hot Reload 등으로 위젯 클래스 경로가 바뀌면 옛 위젯과 WBP 구독을 즉시 정리한다.
		ReleaseCurrentWidget(/*bDoKeepPendingRebuild*/ false);
		UnbindBlueprintCompileDelegate();
		ActiveWidgetClass.Reset();
		ActiveWidgetClassPath.Reset();
		LastRejectReason.Reset();
	}

	if (bChanged)
	{
		PreviewItemsUpdatedEvent.Broadcast();
	}
}

void SFancyUMGHostPanel::HandleDataEdited()
{
	if (bIsPanelShown && HostedWidget.IsValid())
	{
		PushDataToWidget(/*bIsDataEditedNotification*/ true);
	}
}

void SFancyUMGHostPanel::HandleWidgetBlueprintCompiled(UBlueprint* RecompiledBP)
{
	if (RecompiledBP == nullptr)
	{
		return;
	}

	// 숨김 상태여도 Reinstanced된 옛 위젯과 Slate 불일치가 남지 않도록 먼저 파기한다.
	ReleaseCurrentWidget(/*bDoKeepPendingRebuild*/ false);
	ActiveWidgetClass.Reset();
	LastRejectReason.Reset();

	if (bIsPanelShown == false)
	{
		// 비표시 상태에서는 즉시 재생성하지 않고 다음 SetPanelShown(true) 때 최신 GeneratedClass로 지연 생성한다.
		return;
	}

	if (RecompiledBP->GeneratedClass == nullptr)
	{
		LastRejectReason = FString::Printf(TEXT("WBP 리컴파일 후 GeneratedClass가 없음 | BP=%s"), *RecompiledBP->GetName());
		ShowWarningPlaceholder(LastRejectReason);
		return;
	}

	UFancyUMGHostSubsystem* Subsystem = UFancyUMGHostSubsystem::Get();
	if (Subsystem == nullptr)
	{
		LastRejectReason = TEXT("UFancyUMGHostSubsystem을 사용할 수 없음");
		ShowWarningPlaceholder(LastRejectReason);
		return;
	}

	FString RejectReason;
	UUserWidget* RecreatedWidget = Subsystem->CreateHostedWidget(RecompiledBP->GeneratedClass.Get(), RejectReason);
	if (IsValid(RecreatedWidget) == false)
	{
		LastRejectReason = RejectReason;
		ShowWarningPlaceholder(RejectReason);
		return;
	}

	HostedWidget = RecreatedWidget;
	ActiveWidgetClass = RecompiledBP->GeneratedClass;
	++WidgetCreationCount;

	if (UFancyDetailsWidgetBase* BaseWidget = Cast<UFancyDetailsWidgetBase>(RecreatedWidget))
	{
		BaseWidget->BindFancyContext(Context);
	}

	if (ContentHost.IsValid())
	{
		ContentHost->SetContent(RecreatedWidget->TakeWidget());
	}

	UFancyUMGHostSubsystem::MarkWidgetTreeTransientRecursive(RecreatedWidget);

	PushDataToWidget(/*bIsDataEditedNotification*/ false);
}

FSlateColor SFancyUMGHostPanel::GetPanelBackgroundColor() const
{
	if (Context.IsValid())
	{
		return FSlateColor(Context->GetTheme().PanelBackgroundColor);
	}
	return FSlateColor(FFancyThemeData::MakeDefaultDark().PanelBackgroundColor);
}

#undef LOCTEXT_NAMESPACE

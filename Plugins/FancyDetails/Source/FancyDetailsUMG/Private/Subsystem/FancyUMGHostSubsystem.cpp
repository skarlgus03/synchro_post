#include "Subsystem/FancyUMGHostSubsystem.h"

#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/PanelSlot.h"
#include "Components/Widget.h"
#include "Editor.h"
#include "Engine/Blueprint.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/World.h"
#include "FancyDetailsCoreModule.h"
#include "Interfaces/FancyPreviewWidget.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "LevelEditor.h"
#include "Modules/ModuleManager.h"
#include "Panels/SFancyUMGHostPanel.h"
#include "UObject/Package.h"
#include "UObject/SoftObjectPath.h"

namespace FancyUMGHostSubsystemPrivate
{
	void MarkWidgetTreeTransientInternal(UUserWidget* RootWidget, TSet<const UObject*>& InOutVisited)
	{
		if (IsValid(RootWidget) == false || InOutVisited.Contains(RootWidget))
		{
			return;
		}
		InOutVisited.Add(RootWidget);

		RootWidget->SetFlags(RF_Transient);
		if (UPanelSlot* RootSlot = RootWidget->Slot)
		{
			RootSlot->SetFlags(RF_Transient);
		}

		// 엔진 UEditorUtilityWidgetBlueprint::MarkTransientRecursive(EditorUtilityWidgetBlueprint.cpp:198-216)는
		// UEditorUtilityWidget 자식만 재귀 마킹하고 일반 UWidget·UPanelSlot은 누락하므로 여기서 트리 전체를 마킹한다.
		if (UWidgetTree* Tree = RootWidget->WidgetTree)
		{
			Tree->SetFlags(RF_Transient);

			TArray<UWidget*> AllWidgets;
			Tree->GetAllWidgets(AllWidgets);

			for (UWidget* ChildWidget : AllWidgets)
			{
				if (IsValid(ChildWidget) == false)
				{
					continue;
				}

				ChildWidget->SetFlags(RF_Transient);
				if (UPanelSlot* ChildSlot = ChildWidget->Slot)
				{
					ChildSlot->SetFlags(RF_Transient);
				}

				if (UUserWidget* NestedUserWidget = Cast<UUserWidget>(ChildWidget))
				{
					MarkWidgetTreeTransientInternal(NestedUserWidget, InOutVisited);
				}
			}
		}
	}

	bool ValidatePreviewWidgetClass(const UClass* WidgetClass, FString& OutRejectReason)
	{
		if (WidgetClass == nullptr)
		{
			OutRejectReason = TEXT("위젯 클래스를 찾지 못했음");
			return false;
		}
		if (WidgetClass->HasAnyClassFlags(CLASS_Abstract))
		{
			OutRejectReason = FString::Printf(TEXT("추상 클래스 '%s'는 인스턴스화할 수 없음"), *WidgetClass->GetName());
			return false;
		}
		if (WidgetClass->HasAnyClassFlags(CLASS_Deprecated | CLASS_NewerVersionExists))
		{
			OutRejectReason = FString::Printf(TEXT("구버전/폐기 클래스 '%s'는 호스팅할 수 없음"), *WidgetClass->GetName());
			return false;
		}
		if (WidgetClass->IsChildOf(UUserWidget::StaticClass()) == false)
		{
			OutRejectReason = FString::Printf(TEXT("'%s'는 UUserWidget 파생 클래스가 아님"), *WidgetClass->GetName());
			return false;
		}
		if (WidgetClass->ImplementsInterface(UFancyPreviewWidget::StaticClass()) == false)
		{
			OutRejectReason = FString::Printf(
				TEXT("에디터 호스팅 계약 위반: '%s'는 IFancyPreviewWidget을 구현하지 않음(런타임 게임 WBP 직접 호스팅 차단)"),
				*WidgetClass->GetName());
			return false;
		}
		return true;
	}
}

void UFancyUMGHostSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	TryBindLevelEditorMapChanged();

	ModulesChangedHandle = FModuleManager::Get().OnModulesChanged().AddUObject(
		this,
		&UFancyUMGHostSubsystem::HandleModulesChanged);
	WorldCleanupHandle = FWorldDelegates::OnWorldCleanup.AddUObject(
		this,
		&UFancyUMGHostSubsystem::HandleWorldCleanup);
	EditorMapChangeHandle = FEditorDelegates::MapChange.AddUObject(
		this,
		&UFancyUMGHostSubsystem::HandleEditorMapChange);
	PreBeginPIEHandle = FEditorDelegates::PreBeginPIE.AddUObject(
		this,
		&UFancyUMGHostSubsystem::HandlePreBeginPIE);
	EndPIEHandle = FEditorDelegates::EndPIE.AddUObject(
		this,
		&UFancyUMGHostSubsystem::HandleEndPIE);
	BPGCUnloadedHandle = FKismetEditorUtilities::OnBlueprintGeneratedClassUnloaded.AddUObject(
		this,
		&UFancyUMGHostSubsystem::HandleBlueprintGeneratedClassUnloaded);
	ObjectsReplacedHandle = FCoreUObjectDelegates::OnObjectsReplaced.AddUObject(
		this,
		&UFancyUMGHostSubsystem::HandleObjectsReplaced);
}

void UFancyUMGHostSubsystem::Deinitialize()
{
	NotifyHostsWorldTearingDown(nullptr);

	TArray<TObjectPtr<UUserWidget>> RemainingWidgets = MoveTemp(HostedWidgets);
	HostedWidgets.Reset();
	for (UUserWidget* Widget : RemainingWidgets)
	{
		if (IsValid(Widget))
		{
			Widget->ReleaseSlateResources(/*bReleaseChildren*/ true);
			Widget->Rename(
				nullptr,
				GetTransientPackage(),
				REN_DoNotDirty | REN_DontCreateRedirectors);
		}
	}
	ActiveHostPanels.Reset();

	UnbindLevelEditorMapChanged();

	if (ModulesChangedHandle.IsValid())
	{
		FModuleManager::Get().OnModulesChanged().Remove(ModulesChangedHandle);
		ModulesChangedHandle.Reset();
	}
	if (WorldCleanupHandle.IsValid())
	{
		FWorldDelegates::OnWorldCleanup.Remove(WorldCleanupHandle);
		WorldCleanupHandle.Reset();
	}
	if (EditorMapChangeHandle.IsValid())
	{
		FEditorDelegates::MapChange.Remove(EditorMapChangeHandle);
		EditorMapChangeHandle.Reset();
	}
	if (PreBeginPIEHandle.IsValid())
	{
		FEditorDelegates::PreBeginPIE.Remove(PreBeginPIEHandle);
		PreBeginPIEHandle.Reset();
	}
	if (EndPIEHandle.IsValid())
	{
		FEditorDelegates::EndPIE.Remove(EndPIEHandle);
		EndPIEHandle.Reset();
	}
	if (BPGCUnloadedHandle.IsValid())
	{
		FKismetEditorUtilities::OnBlueprintGeneratedClassUnloaded.Remove(BPGCUnloadedHandle);
		BPGCUnloadedHandle.Reset();
	}
	if (ObjectsReplacedHandle.IsValid())
	{
		FCoreUObjectDelegates::OnObjectsReplaced.Remove(ObjectsReplacedHandle);
		ObjectsReplacedHandle.Reset();
	}

	Super::Deinitialize();
}

UFancyUMGHostSubsystem* UFancyUMGHostSubsystem::Get()
{
	if (GEditor == nullptr)
	{
		return nullptr;
	}
	return GEditor->GetEditorSubsystem<UFancyUMGHostSubsystem>();
}

UUserWidget* UFancyUMGHostSubsystem::CreateHostedWidget(TSubclassOf<UUserWidget> WidgetClass, FString& OutRejectReason)
{
	OutRejectReason.Reset();

	if (FancyUMGHostSubsystemPrivate::ValidatePreviewWidgetClass(WidgetClass.Get(), OutRejectReason) == false)
	{
		UE_LOG(LogFancyDetails, Warning, TEXT("[FancyDetailsUMG] 위젯 생성 거부 | Reason=%s"), *OutRejectReason);
		return nullptr;
	}

	UWorld* EditorWorld = GetSafeEditorWorld();
	if (EditorWorld == nullptr)
	{
		OutRejectReason = TEXT("유효한 에디터 월드가 없어 UMG 위젯을 생성할 수 없음");
		return nullptr;
	}

	// CreateWidget(UWorld*, ...)는 에디터 월드에서 Outer = EditorWorld로 생성한다(UserWidget.cpp:2797-2804).
	// 따라서 생성 직후 트리 전체에 RF_Transient를 마킹하고, 맵 TearDown 시 TransientPackage로 Rename해야 한다.
	UUserWidget* CreatedWidget = CreateWidget<UUserWidget>(EditorWorld, WidgetClass);
	if (IsValid(CreatedWidget) == false)
	{
		OutRejectReason = FString::Printf(TEXT("CreateWidget 실패 | Class=%s"), *WidgetClass->GetName());
		return nullptr;
	}

	MarkWidgetTreeTransientRecursive(CreatedWidget);
	HostedWidgets.AddUnique(CreatedWidget);
	return CreatedWidget;
}

void UFancyUMGHostSubsystem::ReleaseHostedWidget(UUserWidget* Widget)
{
	if (Widget == nullptr)
	{
		return;
	}

	HostedWidgets.Remove(Widget);

	if (IsValid(Widget))
	{
		Widget->ReleaseSlateResources(/*bReleaseChildren*/ true);
		Widget->Rename(
			nullptr,
			GetTransientPackage(),
			REN_DoNotDirty | REN_DontCreateRedirectors);
	}
}

void UFancyUMGHostSubsystem::MarkWidgetTreeTransientRecursive(UUserWidget* RootWidget)
{
	TSet<const UObject*> Visited;
	FancyUMGHostSubsystemPrivate::MarkWidgetTreeTransientInternal(RootWidget, Visited);
}

UClass* UFancyUMGHostSubsystem::ResolvePreviewWidgetClassFromPath(const FString& ClassOrAssetPath, FString& OutRejectReason)
{
	OutRejectReason.Reset();

	const FString TrimmedPath = ClassOrAssetPath.TrimStartAndEnd();
	if (TrimmedPath.IsEmpty())
	{
		OutRejectReason = TEXT("위젯 클래스 경로가 비어 있음");
		return nullptr;
	}

	UClass* ResolvedClass = nullptr;

	// 1) 이미 메모리에 올라온 UClass / UBlueprint 먼저 조회(불필요한 로드 경고 방지)
	FSoftObjectPath SoftObjPath(TrimmedPath);
	if (SoftObjPath.IsValid())
	{
		if (UObject* ExistingObj = SoftObjPath.ResolveObject())
		{
			if (UClass* DirectClass = Cast<UClass>(ExistingObj))
			{
				ResolvedClass = DirectClass;
			}
			else if (UBlueprint* ExistingBP = Cast<UBlueprint>(ExistingObj))
			{
				ResolvedClass = ExistingBP->GeneratedClass;
			}
		}
	}

	// 2) 미로드 상태면 _C 또는 /Script/ 클래스 경로는 TryLoadClass, 그 외 에셋 경로는 TryLoad 후 GeneratedClass 추출
	if (ResolvedClass == nullptr)
	{
		const bool bLooksLikeClassPath = TrimmedPath.EndsWith(TEXT("_C")) || TrimmedPath.StartsWith(TEXT("/Script/"));
		if (bLooksLikeClassPath)
		{
			FSoftClassPath SoftClassPath(TrimmedPath);
			if (SoftClassPath.IsValid())
			{
				ResolvedClass = SoftClassPath.TryLoadClass<UUserWidget>();
			}
		}

		if (ResolvedClass == nullptr && SoftObjPath.IsValid())
		{
			if (UObject* LoadedObj = SoftObjPath.TryLoad())
			{
				if (UClass* DirectClass = Cast<UClass>(LoadedObj))
				{
					ResolvedClass = DirectClass;
				}
				else if (UBlueprint* LoadedBP = Cast<UBlueprint>(LoadedObj))
				{
					ResolvedClass = LoadedBP->GeneratedClass;
				}
			}
		}
	}

	if (FancyUMGHostSubsystemPrivate::ValidatePreviewWidgetClass(ResolvedClass, OutRejectReason) == false)
	{
		return nullptr;
	}

	return ResolvedClass;
}

UWorld* UFancyUMGHostSubsystem::GetSafeEditorWorld()
{
	if (GEditor == nullptr)
	{
		return nullptr;
	}

	UWorld* EditorWorld = GEditor->GetEditorWorldContext().World();
	if (IsValid(EditorWorld) == false || EditorWorld->bIsTearingDown)
	{
		return nullptr;
	}

	return EditorWorld;
}

void UFancyUMGHostSubsystem::RegisterHostPanel(TSharedRef<SFancyUMGHostPanel> HostPanel)
{
	CompactHostPanels();
	ActiveHostPanels.AddUnique(HostPanel);
}

void UFancyUMGHostSubsystem::UnregisterHostPanel(const SFancyUMGHostPanel* HostPanel)
{
	if (HostPanel == nullptr)
	{
		return;
	}

	ActiveHostPanels.RemoveAll([HostPanel](const TWeakPtr<SFancyUMGHostPanel>& WeakPanel)
	{
		TSharedPtr<SFancyUMGHostPanel> Pinned = WeakPanel.Pin();
		return Pinned.IsValid() == false || Pinned.Get() == HostPanel;
	});
}

void UFancyUMGHostSubsystem::TryBindLevelEditorMapChanged()
{
	if (LevelEditorMapChangedHandle.IsValid())
	{
		return;
	}

	if (FLevelEditorModule* LevelEditor = FModuleManager::GetModulePtr<FLevelEditorModule>(TEXT("LevelEditor")))
	{
		LevelEditorMapChangedHandle = LevelEditor->OnMapChanged().AddUObject(
			this,
			&UFancyUMGHostSubsystem::HandleLevelEditorMapChanged);
	}
}

void UFancyUMGHostSubsystem::UnbindLevelEditorMapChanged()
{
	if (LevelEditorMapChangedHandle.IsValid() == false)
	{
		return;
	}

	if (FLevelEditorModule* LevelEditor = FModuleManager::GetModulePtr<FLevelEditorModule>(TEXT("LevelEditor")))
	{
		LevelEditor->OnMapChanged().Remove(LevelEditorMapChangedHandle);
	}
	LevelEditorMapChangedHandle.Reset();
}

void UFancyUMGHostSubsystem::CompactHostPanels()
{
	ActiveHostPanels.RemoveAll([](const TWeakPtr<SFancyUMGHostPanel>& WeakPanel)
	{
		return WeakPanel.IsValid() == false;
	});
}

void UFancyUMGHostSubsystem::HandleLevelEditorMapChanged(UWorld* World, EMapChangeType MapChangeType)
{
	if (MapChangeType == EMapChangeType::TearDownWorld)
	{
		NotifyHostsWorldTearingDown(World);
	}
	else if (MapChangeType != EMapChangeType::SaveMap)
	{
		NotifyHostsWorldReady();
	}
}

void UFancyUMGHostSubsystem::HandleWorldCleanup(UWorld* World, bool bSessionEnded, bool bCleanupResources)
{
	if (World == nullptr)
	{
		return;
	}

	// 에디터 월드가 정리될 때(헤드리스·LevelEditor 미로드 포함) World GC Leak을 원천 차단한다.
	if (World->WorldType == EWorldType::Editor)
	{
		NotifyHostsWorldTearingDown(World);
		return;
	}

	// 혹시 어떤 호스팅 위젯이 해당 월드를 직접 참조 중이라면 함께 정리한다.
	bool bAnyMatchesWorld = false;
	for (const TObjectPtr<UUserWidget>& Widget : HostedWidgets)
	{
		if (IsValid(Widget) && (Widget->GetWorld() == World || Widget->GetOuter() == World))
		{
			bAnyMatchesWorld = true;
			break;
		}
	}
	if (bAnyMatchesWorld)
	{
		NotifyHostsWorldTearingDown(World);
	}
}

void UFancyUMGHostSubsystem::HandleEditorMapChange(uint32 MapChangeFlags)
{
	if ((MapChangeFlags & MapChangeEventFlags::WorldTornDown) != 0)
	{
		NotifyHostsWorldTearingDown(nullptr);
	}
	else if ((MapChangeFlags & MapChangeEventFlags::NewMap) != 0)
	{
		NotifyHostsWorldReady();
	}
}

void UFancyUMGHostSubsystem::NotifyPIEStateChanged(bool bIsStartingPIE)
{
	bIsInPIE = bIsStartingPIE;
	CompactHostPanels();
	TArray<TWeakPtr<SFancyUMGHostPanel>> Snapshot = ActiveHostPanels;
	for (const TWeakPtr<SFancyUMGHostPanel>& WeakPanel : Snapshot)
	{
		if (TSharedPtr<SFancyUMGHostPanel> Panel = WeakPanel.Pin())
		{
			Panel->HandlePIEStateChanged(bIsStartingPIE);
		}
	}
}

void UFancyUMGHostSubsystem::HandlePreBeginPIE(bool bIsSimulating)
{
	NotifyPIEStateChanged(/*bIsStartingPIE*/ true);
}

void UFancyUMGHostSubsystem::HandleEndPIE(bool bIsSimulating)
{
	NotifyPIEStateChanged(/*bIsStartingPIE*/ false);
}

void UFancyUMGHostSubsystem::HandleBlueprintGeneratedClassUnloaded(UBlueprintGeneratedClass* UnloadedBPGC)
{
	if (UnloadedBPGC == nullptr)
	{
		return;
	}

	CompactHostPanels();
	TArray<TWeakPtr<SFancyUMGHostPanel>> Snapshot = ActiveHostPanels;
	for (const TWeakPtr<SFancyUMGHostPanel>& WeakPanel : Snapshot)
	{
		if (TSharedPtr<SFancyUMGHostPanel> Panel = WeakPanel.Pin())
		{
			Panel->HandleBlueprintGeneratedClassUnloaded(UnloadedBPGC);
		}
	}
}

void UFancyUMGHostSubsystem::HandleObjectsReplaced(const TMap<UObject*, UObject*>& ReplacementMap)
{
	if (ReplacementMap.Num() == 0)
	{
		return;
	}

	// WBP 리컴파일 시 FBlueprintCompileReinstancer가 UPROPERTY HostedWidgets 포인터를 새 인스턴스로 치환한다.
	// 비-UPROPERTY TWeakObjectPtr를 들고 있는 SFancyUMGHostPanel에도 교체 사실을 알려
	// 직후 OnCompiled()에서 Reinstanced 고아 위젯이 HostedWidgets에 남지 않고 정확히 정리되게 한다.
	CompactHostPanels();
	TArray<TWeakPtr<SFancyUMGHostPanel>> Snapshot = ActiveHostPanels;
	for (const TWeakPtr<SFancyUMGHostPanel>& WeakPanel : Snapshot)
	{
		if (TSharedPtr<SFancyUMGHostPanel> Panel = WeakPanel.Pin())
		{
			Panel->HandleObjectsReplaced(ReplacementMap);
		}
	}

	HostedWidgets.RemoveAll([](const TObjectPtr<UUserWidget>& Entry)
	{
		return IsValid(Entry.Get()) == false;
	});
}

void UFancyUMGHostSubsystem::HandleModulesChanged(FName ModuleName, EModuleChangeReason Reason)
{
	static const FName LevelEditorModuleName(TEXT("LevelEditor"));
	if (ModuleName != LevelEditorModuleName)
	{
		return;
	}

	if (Reason == EModuleChangeReason::ModuleLoaded)
	{
		TryBindLevelEditorMapChanged();
	}
	else if (Reason == EModuleChangeReason::ModuleUnloaded)
	{
		LevelEditorMapChangedHandle.Reset();
	}
}

void UFancyUMGHostSubsystem::NotifyHostsWorldTearingDown(UWorld* World)
{
	CompactHostPanels();
	TArray<TWeakPtr<SFancyUMGHostPanel>> Snapshot = ActiveHostPanels;
	for (const TWeakPtr<SFancyUMGHostPanel>& WeakPanel : Snapshot)
	{
		if (TSharedPtr<SFancyUMGHostPanel> Panel = WeakPanel.Pin())
		{
			Panel->HandleWorldTearingDown(World);
		}
	}

	// 혹시 호스트와 연결이 끊긴 잔여 위젯이 해당 World에 남아 있어도 강제로 분리해 Leak을 0으로 보장한다.
	for (int32 Idx = HostedWidgets.Num() - 1; Idx >= 0; --Idx)
	{
		UUserWidget* Widget = HostedWidgets[Idx];
		if (IsValid(Widget) == false)
		{
			HostedWidgets.RemoveAt(Idx);
			continue;
		}
		if (World == nullptr || Widget->GetWorld() == World || Widget->GetOuter() == World)
		{
			ReleaseHostedWidget(Widget);
		}
	}
}

void UFancyUMGHostSubsystem::NotifyHostsWorldReady()
{
	CompactHostPanels();
	TArray<TWeakPtr<SFancyUMGHostPanel>> Snapshot = ActiveHostPanels;
	for (const TWeakPtr<SFancyUMGHostPanel>& WeakPanel : Snapshot)
	{
		if (TSharedPtr<SFancyUMGHostPanel> Panel = WeakPanel.Pin())
		{
			Panel->HandleWorldReady();
		}
	}
}

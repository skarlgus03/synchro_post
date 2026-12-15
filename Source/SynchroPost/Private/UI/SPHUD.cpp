#include "UI/SPHUD.h"
#include "UI/HUDLayoutWidget.h"
#include "UI/CombatActionWidget.h"
#include "UI/DeployWidget.h"
#include "UI/ResultWidget.h"
#include "UI/NodeSelectionWidget.h"
#include "UI/RunEndWidget.h"
#include "UI/EquipmentWindowWidget.h"
#include "Components/Button.h"
#include "Framework/SPGameState.h"
#include "Framework/SPPlayerController.h"
#include "Framework/SPPlayerState.h"
#include "Framework/RunProgressComponent.h"
#include "Framework/TurnStateComponent.h"
#include "Framework/CombatEventComponent.h"
#include "Slot/UnitSlotComponent.h"
#include "TimerManager.h"
#include "SynchroPost.h"

namespace SPHUDPrivate
{
	// 표시 상태를 맞추고, "방금 열렸으면" true를 돌려준다 (열릴 때 한 번 새로 고치기 위해)
	bool SetWindowShown(UWidget* Window, bool bShow)
	{
		if (Window == nullptr)
		{
			return false;
		}
		const bool bWasShown = Window->GetVisibility() != ESlateVisibility::Collapsed;
		if (bWasShown == bShow)
		{
			return false;
		}
		Window->SetVisibility(bShow ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
		return bShow;
	}
}

void ASPHUD::BeginPlay()
{
	Super::BeginPlay();
	TryInitialize();
}

void ASPHUD::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearAllTimersForObject(this);
	if (LayoutWidget)
	{
		LayoutWidget->RemoveFromParent();
		LayoutWidget = nullptr;
	}
	Super::EndPlay(EndPlayReason);
}

void ASPHUD::TryInitialize()
{
	ASPGameState* SPGameState = GetWorld()->GetGameState<ASPGameState>();
	URunProgressComponent* RunProgress = SPGameState ? SPGameState->GetRunProgressComponent() : nullptr;
	if (RunProgress == nullptr)
	{
		GetWorldTimerManager().SetTimerForNextTick(this, &ASPHUD::TryInitialize);
		return;
	}

	APlayerController* PC = GetOwningPlayerController();
	if (PC == nullptr || LayoutWidgetClass == nullptr)
	{
		UE_LOG(LogSP, Warning, TEXT("[HUD] LayoutWidgetClass 미설정 또는 PC 없음"));
		return;
	}

	// 소유자를 PC로: 창들의 GetOwningPlayer()가 지금처럼 PC를 돌려준다
	LayoutWidget = CreateWidget<UHUDLayoutWidget>(PC, LayoutWidgetClass);
	if (LayoutWidget == nullptr)
	{
		return;
	}
	LayoutWidget->AddToViewport();	// 이 순간 자식 창들의 NativeConstruct가 돌며 RunProgress를 구독한다

	// 디자이너에서 뭘로 두었든 닫힌 상태에서 시작 → 첫 RefreshLayout이 "열림"을 정확히 감지
	SPHUDPrivate::SetWindowShown(LayoutWidget->Deploy_Window, false);
	SPHUDPrivate::SetWindowShown(LayoutWidget->Result_Window, false);
	SPHUDPrivate::SetWindowShown(LayoutWidget->NodeSelection_Window, false);
	SPHUDPrivate::SetWindowShown(LayoutWidget->RunEnd_Window, false);
	SPHUDPrivate::SetWindowShown(LayoutWidget->Equipment_Window, false);

	if (LayoutWidget->Button_Equipment)
	{
		LayoutWidget->Button_Equipment->OnClicked.AddUniqueDynamic(this, &ASPHUD::HandleEquipmentButtonClicked);
	}

	RunProgress->OnRunPhaseChangedEvent.AddDynamic(this, &ASPHUD::HandleRunPhaseChanged);
	RunProgress->OnPlayerProgressChangedEvent.AddDynamic(this, &ASPHUD::HandlePlayerProgressChanged);

	if (UTurnStateComponent* TurnState = SPGameState->GetTurnStateComponent())
	{
		TurnState->OnUnitTurnStartEvent.AddDynamic(this, &ASPHUD::HandleUnitTurnChanged);
		TurnState->OnUnitTurnEndEvent.AddDynamic(this, &ASPHUD::HandleUnitTurnChanged);
	}
	if (UCombatEventComponent* CombatEvent = SPGameState->GetCombatEventComponent())
	{
		CombatEvent->OnPresentingChangedEvent.AddDynamic(this, &ASPHUD::HandlePresentingChanged);
	}
	if (UUnitSlotComponent* UnitSlot = SPGameState->GetUnitSlotComponent())
	{
		UnitSlot->OnSlotOwnerChangedEvent.AddDynamic(this, &ASPHUD::HandleSlotOwnerChanged);
	}

	// 늦게 들어왔을 수 있다: "바뀌었을 때"가 아니라 "지금 상태"로 시작
	RefreshLayout();
}

void ASPHUD::RefreshLayout()
{
	ASPPlayerController* PC = Cast<ASPPlayerController>(GetOwningPlayerController());
	const URunProgressComponent* RunProgress = URunProgressComponent::Get(this);
	if (LayoutWidget == nullptr || PC == nullptr || RunProgress == nullptr)
	{
		return;
	}

	// ── 행동 패널: 항상 보이고 상태만 바뀐다 ──
	if (LayoutWidget->CombatAction_Bar)
	{
		LayoutWidget->CombatAction_Bar->SetPanelState(PC->GetPanelUnit(), PC->GetPanelBlockReason());
	}

	// ── 단계별 창 ──
	const ERunPhase Phase = RunProgress->GetDisplayPhase();
	const bool bPostCombat = Phase == ERunPhase::NodeSelect;
	// 보상은 서버 대기열 하나라 모두에게 같이 끝난다 (결정 0030). 재접속해도 그대로다
	const bool bShowNodeSelection = bPostCombat && RunProgress->IsRewardFinished();

	if (SPHUDPrivate::SetWindowShown(LayoutWidget->Deploy_Window, Phase == ERunPhase::Deploy))
	{
		LayoutWidget->Deploy_Window->RefreshAll();
	}
	if (SPHUDPrivate::SetWindowShown(LayoutWidget->Result_Window, bPostCombat && bShowNodeSelection == false))
	{
		LayoutWidget->Result_Window->RefreshAll();
	}
	if (SPHUDPrivate::SetWindowShown(LayoutWidget->NodeSelection_Window, bShowNodeSelection))
	{
		LayoutWidget->NodeSelection_Window->RefreshNodeButtons();
		UE_LOG(LogSP, Log, TEXT("[NodeSelect] 창 표시 (버튼 %d개)"), RunProgress->GetReachableNodes().Num());
	}
	// GetDisplayPhase라서 패배·보스 처치 연출이 끝난 뒤에 열린다
	if (SPHUDPrivate::SetWindowShown(LayoutWidget->RunEnd_Window, Phase == ERunPhase::RunEnd))
	{
		LayoutWidget->RunEnd_Window->RefreshAll();
	}
	// 전투 중에도 보기는 된다 (바꾸기는 창이 준비 단계에서만 연다). 런 끝에서는 닫는다
	const bool bIsInRun = Phase == ERunPhase::Deploy || Phase == ERunPhase::Combat || Phase == ERunPhase::NodeSelect;
	if (SPHUDPrivate::SetWindowShown(LayoutWidget->Equipment_Window, bEquipmentWindowOpen && bIsInRun))
	{
		LayoutWidget->Equipment_Window->RefreshAll();
	}
}

void ASPHUD::ToggleEquipmentWindow()
{
	SetEquipmentWindowOpen(bEquipmentWindowOpen == false);
}

void ASPHUD::SetEquipmentWindowOpen(bool bOpen)
{
	bEquipmentWindowOpen = bOpen;
	RefreshLayout();
}

void ASPHUD::HandleEquipmentButtonClicked()
{
	ToggleEquipmentWindow();
}

void ASPHUD::HandleRunPhaseChanged(ERunPhase NewPhase) { RefreshLayout(); }
void ASPHUD::HandlePlayerProgressChanged() { RefreshLayout(); }
void ASPHUD::HandlePresentingChanged(bool bPresenting) { RefreshLayout(); }
void ASPHUD::HandleSlotOwnerChanged(UUnitSlot* Slot) { RefreshLayout(); }
void ASPHUD::HandleUnitTurnChanged(AUnit* Unit) { RefreshLayout(); }
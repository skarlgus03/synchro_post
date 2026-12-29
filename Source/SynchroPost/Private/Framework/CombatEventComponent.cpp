#include "Framework/CombatEventComponent.h"
#include "Unit/Unit.h"
#include "Skill/CombatIncident.h"
#include "Skill/CombatPresentation.h"
#include "StatusEffect/StatusEffectDataAsset.h"
#include "Skill/FinalSkill.h"
#include "Skill/SkillDataAsset.h"
#include "Skill/SkillUpgradeDataAsset.h"
#include "Skill/SkillUpgradeMerge.h"
#include "SynchroPost.h"
#include "Framework/RunProgressComponent.h"
#include "Framework/SPGameState.h"
#include "Framework/SPPlayerController.h"
#include "Framework/SynchroPostSettings.h"
#include "Framework/TurnManager.h"
#include "GameFramework/PlayerState.h"
#include "HAL/IConsoleManager.h"
#include "Interfaces/StateSyncable.h"

static TAutoConsoleVariable<float> CVarPresentationTimeoutOverride(
	TEXT("sp.CombatEvent.TimeoutOverride"),
	0.f,
	TEXT("0보다 크면 모든 연출 타임아웃을 이 초로 고정하고 연장(ExtendTimeout)을 무시한다. 타임아웃·Finalize 테스트용"),
	ECVF_Cheat);

static TAutoConsoleVariable<int32> CVarStateSync(
	TEXT("sp.CombatEvent.StateSync"),
	1,
	TEXT("서버: 행동이 끝날 때마다 상태 동기화 이벤트(상태 보정)을 보낸다. 0이면 끔"),
	ECVF_Cheat);

namespace CombatEventPrivate
{
	float GetTimeoutSeconds(float Default)
	{
		const float Override = CVarPresentationTimeoutOverride.GetValueOnGameThread();
		return Override > 0.f ? Override : Default;
	}

	// 연출 Step을 가진 DA 종류가 늘면 여기에 추가한다 (TODO(Effect 6): 설치물)
	TArray<TObjectPtr<UPresentationStep>> CollectPresentationSteps(const FEffectEventPayload& Payload)
	{
		if (const USkillDataAsset* SkillAsset = Cast<USkillDataAsset>(Payload.SourceAsset))
		{
			return SkillUpgradeMerge::Merge(*SkillAsset, Payload.SkillUpgrades).EffectSet.PresentationSteps;
		}
		// 지속 시간이 끝나 풀린 것은 본체가 없어 번호가 INDEX_NONE이다
		const UStatusEffectDataAsset* StateData = Cast<UStatusEffectDataAsset>(Payload.SourceAsset);
		return StateData != nullptr && StateData->Triggers.IsValidIndex(Payload.BodyIndex)
			? StateData->Triggers[Payload.BodyIndex].EffectSet.PresentationSteps : TArray<TObjectPtr<UPresentationStep>>();
	}
}

UCombatEventComponent* UCombatEventComponent::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	const ASPGameState* GS = World ? World->GetGameState<ASPGameState>() : nullptr;
	return GS ? GS->GetCombatEventComponent() : nullptr;
}

UCombatEventComponent::UCombatEventComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void UCombatEventComponent::BeginPlay()
{
	Super::BeginPlay();

	ASPGameState* GS = CastChecked<ASPGameState>(GetOwner());
	if (GS->HasAuthority())
	{
		GS->OnPlayerListChangedEvent.AddUniqueDynamic(this, &UCombatEventComponent::HandlePlayerListChanged);
	}
}

void UCombatEventComponent::S_WaitForPresentations(FTimerDelegate OnReady)
{
	ASPGameState* GS = CastChecked<ASPGameState>(GetOwner());
	if (GS->HasAuthority() == false)
	{
		return;
	}

	// 턴이 외부에서 바뀌었다면 이전 대기를 새 턴으로 교체한다.
	GetWorld()->GetTimerManager().ClearTimer(WaitTimerHandle);
	WaitingPlayers.Reset();
	OnPresentationsReady = MoveTemp(OnReady);
	++ActiveWaitId;
	WaitStageSerial = GS->GetRunProgressComponent()->GetStageLoadSerial();
	WaitEventSerial = LastPushedSerial;
	for (APlayerState* Player : GS->PlayerArray)
	{
		if (IsValid(Player) && Player->IsABot() == false)
		{
			WaitingPlayers.Add(Player);
		}
	}

	if (WaitingPlayers.IsEmpty())
	{
		S_FinishWait();
		return;
	}

	const float Timeout = FMath::Max(0.1f, GetDefault<USynchroPostSettings>()->AITurnWaitTimeoutSeconds);
	GetWorld()->GetTimerManager().SetTimer(WaitTimerHandle, this, &UCombatEventComponent::S_HandleWaitTimeout, Timeout, false);
	UE_LOG(LogSP, Log, TEXT("[AI] (Server) 대기 #%d: 이벤트 #%d, %d명"), ActiveWaitId, WaitEventSerial, WaitingPlayers.Num());
	NetMulticast_RequestPresentationComplete(WaitStageSerial, ActiveWaitId, WaitEventSerial);
}

void UCombatEventComponent::NetMulticast_RequestPresentationComplete_Implementation(int32 StageSerial, int32 InWaitId, int32 EventSerial)
{
	// 늦게 참가한 기기는 이전 이벤트를 받지 않았으므로 실제로 받은 큐까지만 기다린다.
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		ASPPlayerController* PC = Cast<ASPPlayerController>(It->Get());
		if (PC != nullptr && PC->IsLocalController())
		{
			PendingPresentationReport.BindUObject(PC, &ASPPlayerController::Server_ReportPresentationComplete, StageSerial, InWaitId, EventSerial);
			L_TryReportPresentationComplete();
			return;
		}
	}
}

void UCombatEventComponent::L_TryReportPresentationComplete()
{
	if (IsPresenting() == false && PendingPresentationReport.IsBound())
	{
		FSimpleDelegate Report = MoveTemp(PendingPresentationReport);
		Report.ExecuteIfBound();
	}
}

void UCombatEventComponent::S_ReportPresentationComplete(APlayerState* Sender, int32 StageSerial, int32 InWaitId, int32 EventSerial)
{
	const ASPGameState* GS = CastChecked<ASPGameState>(GetOwner());
	if (GS->HasAuthority() == false || IsValid(Sender) == false || InWaitId != ActiveWaitId || EventSerial != WaitEventSerial
		|| StageSerial != WaitStageSerial || StageSerial != GS->GetRunProgressComponent()->GetStageLoadSerial())
	{
		return;
	}

	if (WaitingPlayers.RemoveSingleSwap(Sender) > 0 && WaitingPlayers.IsEmpty())
	{
		S_FinishWait();
	}
}

void UCombatEventComponent::HandlePlayerListChanged()
{
	const ASPGameState* GS = CastChecked<ASPGameState>(GetOwner());
	const int32 Removed = WaitingPlayers.RemoveAllSwap([GS](const TWeakObjectPtr<APlayerState>& Player)
	{
		return Player.IsValid() == false || GS->PlayerArray.Contains(Player.Get()) == false;
	});
	if (Removed > 0 && WaitingPlayers.IsEmpty())
	{
		S_FinishWait();
	}
}

void UCombatEventComponent::S_HandleWaitTimeout()
{
	UE_LOG(LogSP, Warning, TEXT("[AI] (Server) 대기 #%d 시간 초과: 이벤트 #%d, 미응답 %d명"), ActiveWaitId, WaitEventSerial, WaitingPlayers.Num());
	S_FinishWait();
}

void UCombatEventComponent::S_FinishWait()
{
	GetWorld()->GetTimerManager().ClearTimer(WaitTimerHandle);
	WaitingPlayers.Reset();
	FTimerDelegate Ready = MoveTemp(OnPresentationsReady);
	// 호스트의 즉시 응답이나 참가자 목록 변경 도중에 다음 턴으로 재진입하지 않는다.
	if (Ready.IsBound())
	{
		WaitTimerHandle = GetWorld()->GetTimerManager().SetTimerForNextTick(Ready);
	}
}

void UCombatEventComponent::PushEvent(const FCombatEvent& NewEvent)
{
	if (GetOwner() == nullptr || GetOwner()->HasAuthority() == false)
	{
		return;
	}

	FCombatEvent Stamped = NewEvent;
	Stamped.Serial = ++LastPushedSerial;
	MulticastPresentCombatEvent(Stamped);
}

void UCombatEventComponent::MulticastPresentCombatEvent_Implementation(const FCombatEvent& Event)
{
	// 늦은 참가자는 중간 번호부터 받으므로 첫 수신 이전 구간은 누락으로 보지 않는다.
	if (HasReceivedCombatEvent() && Event.Serial - LastReceivedSerial > 1)
	{
		UE_LOG(LogSP, Warning, TEXT("[Q] #%d~#%d 누락"), LastReceivedSerial + 1, Event.Serial - 1);
	}
	LastReceivedSerial = FMath::Max(LastReceivedSerial, Event.Serial);

	LocalPresentationQueue.Add(Event);

	if (bIsProcessing == false)
	{
		ProcessNextQueuedEvent();
	}
}

void UCombatEventComponent::ProcessNextQueuedEvent()
{
	if (LocalPresentationQueue.Num() == 0)
	{
		PresentingSerial = 0;
		PresentingEvent = FCombatEvent();
		SetProcessing(false);
		L_TryReportPresentationComplete();
		return;
	}

	SetProcessing(true);
	PendingFinishCount = 0;

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(
			PresentationTimeoutHandle, this,
			&UCombatEventComponent::ForceFinishPresentation,
			CombatEventPrivate::GetTimeoutSeconds(PresentationTimeoutSeconds), false);
	}

	FCombatEvent Event = LocalPresentationQueue[0];
	LocalPresentationQueue.RemoveAt(0);
	PresentingSerial = Event.Serial;
	PresentingEvent = Event;

	// 연출 분기
	UE_LOG(LogTemp, Verbose, TEXT("[Q] 처리 #%d: %s | Source=%s | 남은 %d개"),
		Event.Serial,
		*GetNameSafe(Event.Payload.GetScriptStruct()),
		*GetNameSafe(Event.Source.Get()),
		LocalPresentationQueue.Num());

	// 이벤트 종류를 고르기만 한다. 보여주는 방법은 각 Present 함수가 맡는다
	// 새 이벤트 종류를 추가하면 여기와 FinalizeEvent 둘 다 분기를 넣는다 (끝난 모습이 없으면 Finalize는 생략 가능)
	if (bDebugSkipPresentation && (Event.Payload.GetPtr<FEffectEventPayload>() || Event.Payload.GetPtr<FUnitsDiedPayload>()
		|| Event.Payload.GetPtr<FUnitRevivedPayload>() || Event.Payload.GetPtr<FMoveEventPayload>()))
	{
		UE_LOG(LogSP, Log, TEXT("[Q] 디버그: #%d 연출 건너뜀"), Event.Serial);
		NotifyPresentationFinished(Event.Serial);
	}
	else if (const FEffectEventPayload* EffectPayload = Event.Payload.GetPtr<FEffectEventPayload>())
	{
		PresentEffect(Event, *EffectPayload);
	}
	else if (const FUnitsDiedPayload* DeathsPayload = Event.Payload.GetPtr<FUnitsDiedPayload>())
	{
		PresentDeaths(Event, *DeathsPayload);
	}
	else if (Event.Payload.GetPtr<FUnitRevivedPayload>())
	{
		PresentRevive(Event);
	}
	else if (const FMoveEventPayload* MovePayload = Event.Payload.GetPtr<FMoveEventPayload>())
	{
		PresentMove(Event, *MovePayload);
	}
	else if (const FCombatEndPayload* CombatEndPayload = Event.Payload.GetPtr<FCombatEndPayload>())
	{
		PresentCombatEnd(Event, *CombatEndPayload);
	}
	else if (const FStateSyncPayload* StateSyncPayload = Event.Payload.GetPtr<FStateSyncPayload>())
	{
		PresentStateSync(Event, *StateSyncPayload);
	}
	else
	{
		// 알 수 없는 이벤트 타입 → 건너뛴다
		NotifyPresentationFinished(Event.Serial);
	}
}

void UCombatEventComponent::ForceFinishPresentation()
{
	UE_LOG(LogTemp, Warning, TEXT("[CombatEvent] 연출 타임아웃 #%d - 마무리하고 진행 (남은 동시 연출 %d)"), PresentingSerial, PendingFinishCount);

	// 번호를 먼저 비운다: Finalize 도중 누가 완료를 알려도(스킬 Abort 등) 무시되어 두 칸 넘어가지 않는다.
	// 잘린 연출의 완료가 나중에 와도 마찬가지로 무시된다
	const FCombatEvent Event = PresentingEvent;
	PresentingSerial = 0;
	FinalizeEvent(Event);

	// 타임아웃은 카운터를 무시하고 넘긴다
	FinishCurrentPresentation();
}

// ProcessNextQueuedEvent의 분기와 짝. 새 이벤트 종류를 추가하면 여기도 확인할 것
void UCombatEventComponent::FinalizeEvent(const FCombatEvent& Event)
{
	if (Event.Payload.GetPtr<FEffectEventPayload>())
	{
		if (ActivePresentation != nullptr)
		{
			ActivePresentation->Abort();
			ActivePresentation = nullptr;
		}
	}
	else if (const FUnitsDiedPayload* DeathsPayload = Event.Payload.GetPtr<FUnitsDiedPayload>())
	{
		for (const FUnitDeathEntry& Entry : DeathsPayload->Deaths)
		{
			if (AUnit* Unit = Entry.Unit.Get())
			{
				Unit->FinalizeDeath();
			}
		}
	}
	else if (Event.Payload.GetPtr<FUnitRevivedPayload>())
	{
		if (AUnit* Unit = Event.Source.Get())
		{
			Unit->FinalizeRevive();
		}
	}
	else if (const FMoveEventPayload* MovePayload = Event.Payload.GetPtr<FMoveEventPayload>())
	{
		if (AUnit* Unit = Event.Source.Get())
		{
			Unit->FinalizeMoveSegment(MovePayload->Waypoints);
		}
	}
	else if (const FCombatEndPayload* CombatEndPayload = Event.Payload.GetPtr<FCombatEndPayload>())
	{
		if (URunProgressComponent* RunProgress = URunProgressComponent::Get(this))
		{
			RunProgress->MarkCombatEndPresented(CombatEndPayload->StageSerial);
		}
	}
	else if (const FStateSyncPayload* StateSyncPayload = Event.Payload.GetPtr<FStateSyncPayload>())
	{
		// 재생이 곧 적용이라 잘릴 일은 없지만, 짝을 맞춰 둔다
		for (const FStateSyncEntry& Entry : StateSyncPayload->Entries)
		{
			AActor* Actor = Entry.Actor.Get();
			if (Actor && Actor->Implements<UStateSyncable>())
			{
				IStateSyncable::Execute_ApplySyncState(Actor, Entry.State);
			}
		}
	}
}

void UCombatEventComponent::S_RegisterStateSyncTarget(AActor* Target)
{
	if (GetOwner() == nullptr || GetOwner()->HasAuthority() == false || Target == nullptr)
	{
		return;
	}
	if (Target->Implements<UStateSyncable>() == false)
	{
		UE_LOG(LogSP, Warning, TEXT("[Sync] %s 는 IStateSyncable이 아니라 등록하지 않음"), *GetNameSafe(Target));
		return;
	}
	StateSyncTargets.AddUnique(Target);
}

void UCombatEventComponent::PushStateSync()
{
	if (GetOwner() == nullptr || GetOwner()->HasAuthority() == false || CVarStateSync.GetValueOnGameThread() == 0)
	{
		return;
	}

	StateSyncTargets.RemoveAll([](const TWeakObjectPtr<AActor>& Target) { return Target.IsValid() == false; });
	if (StateSyncTargets.Num() == 0)
	{
		return;
	}

	FStateSyncPayload Payload;
	Payload.Entries.Reserve(StateSyncTargets.Num());
	for (const TWeakObjectPtr<AActor>& Target : StateSyncTargets)
	{
		FStateSyncEntry Entry;
		Entry.Actor = Target;
		Entry.State = IStateSyncable::Execute_CaptureSyncState(Target.Get());
		if (Entry.State.IsValid())
		{
			Payload.Entries.Add(MoveTemp(Entry));
		}
	}

	FCombatEvent Event;
	Event.Payload = FInstancedStruct::Make(Payload);
	PushEvent(Event);
}

void UCombatEventComponent::NotifyPresentationFinished(int32 Serial)
{
	if (bIsProcessing == false)
	{
		return;
	}

	// 지난 연출의 완료 (타임아웃 뒤 늦게 왔거나, 다음 연출이 시작되며 중단된 몽타주 콜백)
	if (Serial != PresentingSerial)
	{
		UE_LOG(LogSP, Log, TEXT("[Q] 지난 연출 #%d 의 완료 → 무시 (재생 중 #%d)"), Serial, PresentingSerial);
		return;
	}

	// 동시 연출 중이면 마지막 하나가 끝날 때까지 대기
	if (PendingFinishCount > 1)
	{
		--PendingFinishCount;
		return;
	}
	FinishCurrentPresentation();
}

void UCombatEventComponent::FinishCurrentPresentation()
{
	PendingFinishCount = 0;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(PresentationTimeoutHandle);
	}
	ProcessNextQueuedEvent();
}

void UCombatEventComponent::ExtendTimeout(int32 Serial, float Seconds)
{
	UWorld* World = GetWorld();
	if (World == nullptr || bIsProcessing == false || Serial != PresentingSerial)
	{
		return;
	}
	if (CVarPresentationTimeoutOverride.GetValueOnGameThread() > 0.f)
	{
		return;	// 테스트용 고정 타임아웃이면 늘리지 않는다
	}
	World->GetTimerManager().SetTimer(
		PresentationTimeoutHandle, this,
		&UCombatEventComponent::ForceFinishPresentation,
		FMath::Max(Seconds, PresentationTimeoutSeconds), false);
}

void UCombatEventComponent::S_PushEffectEvent(const FEffectEventPayload& Payload)
{
	if (GetOwner() == nullptr || GetOwner()->HasAuthority() == false)
	{
		return;
	}

	FCombatEvent Event;
	Event.Source = Payload.Subject;
	Event.Payload = FInstancedStruct::Make(Payload);
	PushEvent(Event);

	for (FCombatIncident& Incident : FCombatIncident::CollectFromRecords(Payload.Records, Payload.Instigator.Get()))
	{
		Incident.SourceAsset = Payload.SourceAsset;
		S_ReportIncident(Incident);
	}
}

void UCombatEventComponent::S_ReportIncident(const FCombatIncident& Incident)
{
	// 행동 밖이면 줄을 비워 줄 사람이 없다
	const UTurnManager* Turns = GetWorld() != nullptr ? GetWorld()->GetSubsystem<UTurnManager>() : nullptr;
	if (ActionDepth <= 0 || Turns == nullptr)
	{
		return;
	}
	TriggerQueue.S_Enqueue(Incident, Turns->GetParticipants());
}

void UCombatEventComponent::BeginAction()
{
	if (GetOwner() == nullptr || GetOwner()->HasAuthority() == false)
	{
		return;
	}
	++ActionDepth;
}

void UCombatEventComponent::EndAction()
{
	if (GetOwner() == nullptr || GetOwner()->HasAuthority() == false)
	{
		return;
	}

	if (ActionDepth <= 0)
	{
		UE_LOG(LogTemp, Warning, TEXT("[Q] EndAction이 BeginActino 없이 호출됨."));
		return;
	}

	// 깊이를 줄이기 전에 정리한다: 정리하는 중에 생긴 사망도 보류함을 거쳐 일으킨 이벤트 뒤에 나가고, 승패 판정은 정리가 끝난 뒤에 한다
	S_Settle();

	--ActionDepth;
	if (ActionDepth > 0)
	{
		return;
	}
	TriggerQueue.EndAction();

	// 행동의 마지막 이벤트: 이 시점의 상태로 화면을 맞추는 상태 동기화 이벤트. 전투 종료(아래 OnActionFinished에서 나감)보다 앞선다
	PushStateSync();

	// 이 행동의 이벤트가 전부 나갔다. 결과를 보고 판단할 쪽(승리 판정 등)에 알린다
	OnActionFinishedEvent.Broadcast();
}


void UCombatEventComponent::PushReactionEvent(const FCombatEvent& NewEvent)
{
	if (GetOwner() == nullptr || GetOwner()->HasAuthority() == false)
	{
		return;
	}

	if (ActionDepth > 0)
	{
		// 주 행동이 끝날 때까지 보류
		PendingReactions.Add(NewEvent);
		return;
	}

	PushEvent(NewEvent);
}

void UCombatEventComponent::PushDeathReaction(const FUnitDeathEntry& Entry)
{
	if (GetOwner() == nullptr || GetOwner()->HasAuthority() == false)
	{
		return;
	}

	// 1) 보류 중이고 보류함 마지막이 사망 묶음이면 거기에 합친다.
	if (ActionDepth > 0 && PendingReactions.Num() > 0)
	{
		if (FUnitsDiedPayload* Batch = PendingReactions.Last().Payload.GetMutablePtr<FUnitsDiedPayload>())
		{
			Batch->Deaths.Add(Entry);
			return;
		}
	}

	// 2) 아니면 새 묶음을 만든다.
	FUnitsDiedPayload NewBatch;
	NewBatch.Deaths.Add(Entry);

	FCombatEvent BatchEvent;
	BatchEvent.Source = Entry.Unit; // 로그용. 연출은 Deaths 배열을 쓴다
	BatchEvent.Payload = FInstancedStruct::Make(NewBatch);

	// 3) 보류할지 바로 보낼지는 기존 경로가 판단한다.
	PushReactionEvent(BatchEvent);
}

void UCombatEventComponent::FlushPendingReactions()
{
	// 흘려보내는 도중, 새 여파가 생길 수 있으므로, 루프를 돌면서 계속 흘려보낸다.
	int32 Guard = 0;

	while (PendingReactions.Num() > 0)
	{
		if (++Guard > MaxReactionChain)
		{
			UE_LOG(LogTemp, Error,
				TEXT("[Q] 여파 이벤트 체인이 너무 깊게 쌓임. %d개 이상은 허용되지 않음. 나머지 %d개는 무시됨."), 
				MaxReactionChain, PendingReactions.Num());
			PendingReactions.Reset();
			break;
		}

		// Batch 로 옮겨서, PushEvent 중에 새 여파가 생겨도 PendingReactions에 쌓이도록 한다.
		TArray<FCombatEvent> Batch = MoveTemp(PendingReactions);
		PendingReactions.Reset();

		for (const FCombatEvent& Event : Batch)
		{
			PushEvent(Event);
		}
	}
}

void UCombatEventComponent::S_Settle()
{
	if (SettleLockCount > 0)
	{
		return;
	}

	// 실행한 스킬이 다시 정리를 부르지 않게 한다. 새로 난 사건은 줄 뒤에 선다
	const FCombatSettleLock SettleLock(this);
	do
	{
		FlushPendingReactions();
	}
	while (TriggerQueue.S_RunNext());
	TriggerQueue.EndChain();
}

void UCombatEventComponent::SetProcessing(bool bNewProcessing)
{
	if (bIsProcessing != bNewProcessing)
	{
		bIsProcessing = bNewProcessing;
		OnPresentingChangedEvent.Broadcast(bIsProcessing);
	}
}

void UCombatEventComponent::PresentEffect(const FCombatEvent& Event, const FEffectEventPayload& Payload)
{
	AUnit* Subject = Payload.Subject.Get();
	// 자기 칸을 조준한 스킬(자기 중심 광역기)은 돌지 않는다
	if (Subject != nullptr && Payload.bHasAim && Payload.AimCoordinate != Payload.OriginCoordinate)
	{
		Subject->PresentFace(Payload.OriginCoordinate, Payload.AimCoordinate);
	}

	// Step이 없으면 결과만 바로 보여준다
	ActivePresentation = NewObject<UCombatPresentation>(this);
	ActivePresentation->CopyStepsFrom(CombatEventPrivate::CollectPresentationSteps(Payload));
	ActivePresentation->OnFinishedEvent.BindUObject(this, &UCombatEventComponent::HandleEffectPresented, Event.Serial);
	ActivePresentation->OnWaitStartedEvent.BindUObject(this, &UCombatEventComponent::HandlePresentationWaitStarted, Event.Serial);

	// 바로 끝나면 이 안에서 다음 이벤트까지 시작된다. 뒤에 아무것도 하지 말 것
	ActivePresentation->Play(Payload);
}

void UCombatEventComponent::HandleEffectPresented(int32 Serial)
{
	ActivePresentation = nullptr;
	NotifyPresentationFinished(Serial);
}

void UCombatEventComponent::HandlePresentationWaitStarted(float ExpectedSeconds, int32 Serial)
{
	ExtendTimeout(Serial, ExpectedSeconds + StepTimeoutMarginSeconds);
}

void UCombatEventComponent::PresentDeaths(const FCombatEvent& Event, const FUnitsDiedPayload& Payload)
{
	TArray<AUnit*> DyingUnits;
	for (const FUnitDeathEntry& Entry : Payload.Deaths)
	{
		if (AUnit* Unit = Entry.Unit.Get())
		{
			DyingUnits.Add(Unit);
		}
	}

	if (DyingUnits.Num() == 0)
	{
		NotifyPresentationFinished(Event.Serial);
		return;
	}

	// 카운터를 먼저 세팅해야 몽타주 없는 유닛이 즉시 Notify해도 안전하다.
	PendingFinishCount = DyingUnits.Num();
	for (AUnit* Unit : DyingUnits)
	{
		Unit->SetPresentationSerial(Event.Serial);
		Unit->PresentDeath();
	}
}

void UCombatEventComponent::PresentRevive(const FCombatEvent& Event)
{
	if (AUnit* RevivedUnit = Event.Source.Get())
	{
		RevivedUnit->SetPresentationSerial(Event.Serial);
		RevivedUnit->PresentRevive();
	}
	else
	{
		NotifyPresentationFinished(Event.Serial);
	}
}

void UCombatEventComponent::PresentMove(const FCombatEvent& Event, const FMoveEventPayload& Payload)
{
	if (AUnit* Target = Event.Source.Get())
	{
		Target->SetPresentationSerial(Event.Serial);
		Target->PresentMoveSegment(Payload.Waypoints);
	}
	else
	{
		NotifyPresentationFinished(Event.Serial);
	}
}

void UCombatEventComponent::PresentStateSync(const FCombatEvent& Event, const FStateSyncPayload& Payload)
{
	// 즉시 적용하고 넘어간다. 정상 흐름이면 모두 false (고친 게 없음)
	int32 FixedCount = 0;
	for (const FStateSyncEntry& Entry : Payload.Entries)
	{
		AActor* Actor = Entry.Actor.Get();
		if (Actor && Actor->Implements<UStateSyncable>() && IStateSyncable::Execute_ApplySyncState(Actor, Entry.State))
		{
			++FixedCount;
		}
	}
	if (FixedCount > 0)
	{
		UE_LOG(LogSP, Warning, TEXT("[Sync] 상태 동기화 이벤트 #%d: %d개 보정 (화면이 서버와 어긋나 있었음)"), Event.Serial, FixedCount);
	}
	NotifyPresentationFinished(Event.Serial);
}

void UCombatEventComponent::PresentCombatEnd(const FCombatEvent& Event, const FCombatEndPayload& Payload)
{
	// 지금은 기록만 하고 바로 끝. 나중에 "VICTORY" 배너를 넣으면
	// 배너가 끝날 때 기록 + NotifyPresentationFinished로 옮긴다
	if (URunProgressComponent* RunProgress = URunProgressComponent::Get(this))
	{
		RunProgress->MarkCombatEndPresented(Payload.StageSerial);
	}
	NotifyPresentationFinished(Event.Serial);
}

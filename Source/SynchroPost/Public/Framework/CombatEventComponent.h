#pragma once

#include "CoreMinimal.h"
#include "TimerManager.h"
#include "Components/ActorComponent.h"
#include "Framework/CombatTriggerQueue.h"
#include "Types/SPCombatEventStructure.h"
#include "CombatEventComponent.generated.h"


class APlayerState;
class UCombatPresentation;
struct FCombatIncident;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnPresentingChanged, bool, bPresenting);
DECLARE_MULTICAST_DELEGATE(FOnCombatActionFinished);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FOnStatePresented, AUnit*, Unit, FGameplayTag, StateTag, int32, StacksBefore, int32, StacksAfter);

UCLASS( ClassGroup=(Custom), meta=(BlueprintSpawnableComponent) )
class SYNCHROPOST_API UCombatEventComponent : public UActorComponent
{
	GENERATED_BODY()

	// ========================================== EVENTS ==========================================
public:
	// 재생 중, 유휴 상태가 서로 바뀔 때만 호출되는 델리게이트.
	UPROPERTY(BlueprintAssignable, Category = "Combat Event")
	FOnPresentingChanged OnPresentingChangedEvent;

	// 연출 전용: 상태가 걸리거나 풀린 결과를 보여줄 차례. 상태 목록은 서버에서 이미 갱신했다. 지속 시간만 갱신했으면 전후가 같다
	UPROPERTY(BlueprintAssignable, Category = "Combat Event")
	FOnStatePresented OnStatePresentedEvent;

	// 서버: 가장 바깥 행동이 끝나고 보류된 여파까지 전부 보낸 직후
	FOnCombatActionFinished OnActionFinishedEvent;

	// ========================================= FUNCTIONS ========================================
public:
	UCombatEventComponent();

	void S_WaitForPresentations(FTimerDelegate OnReady);
	void S_ReportPresentationComplete(APlayerState* Sender, int32 StageSerial, int32 WaitId, int32 EventSerial);

	static UCombatEventComponent* Get(const UObject* WorldContext);

	// 서버에서 호출 - 새 이벤트를 모두에게 방송
	UFUNCTION(BlueprintCallable, Category = "Combat Event")
	void PushEvent(const FCombatEvent& NewEvent);

	// 하나의 연출이 끝났을 때 호출 (연출 담당 쪽에서 콜백으로 불러줌).
	// Serial = 연출을 시작할 때 받은 이벤트 번호. 지금 재생 중인 번호와 다르면 무시한다 (타임아웃 뒤 늦은 완료, 중단된 몽타주 콜백)
	UFUNCTION(BlueprintCallable, Category = "Combat Event")
	void NotifyPresentationFinished(int32 Serial);

	// 연출 쪽이 예상 시간을 알 때 타임아웃을 늘린다 (지금부터 Seconds 뒤). 기본 타임아웃보다 짧아지지는 않는다
	void ExtendTimeout(int32 Serial, float Seconds);

	// 지금 재생 중인 이벤트 번호. 재생 중이 아니면 0
	int32 GetPresentingSerial() const { return PresentingSerial; }

	// 다음 스테이지의 새 유닛을 이전 그리드에 맞추지 않도록 스테이지 전환에도 수신 이력을 유지한다.
	bool HasReceivedCombatEvent() const { return LastReceivedSerial > 0; }

	// 본체(Effect 묶음) 하나가 한 일을 방송하고, 결과에서 사건을 뽑아 줄 세운다. 그 본체로 생긴 사망·부활은 이 이벤트 뒤에 나간다
	void S_PushEffectEvent(const FEffectEventPayload& Payload);

	// 이 일을 기다리던 자동 발동을 줄 세운다. 실행은 하던 일이 끝난 뒤. 전투 밖이나 행동 밖의 일은 무시한다
	void S_ReportIncident(const FCombatIncident& Incident);

	/*
	* 주 행동을 감싸고, 이 사이에 발생한 여파는 보류되었다가 
	* 주 행동이 만든 이벤트가 전부 큐에 들어간 뒤에 흘려보내진다.
	* 안쪽 구간이 닫힐 때도 그때까지 보류된 여파를 보낸다 (본체를 실행하는 도중은 제외).
	*/
	void BeginAction();
	void EndAction();

	// 직접 부르지 않고 FCombatSettleLock을 쓴다
	void S_AddSettleLock() { ++SettleLockCount; }
	void S_RemoveSettleLock() { --SettleLockCount; }

	/* 
	* 여파 이벤트(부활, 반격, 등).현재 액션중이면 보류, 아니면 즉시 Push한다.
	* 현재 액션이 아니라, 다른 추가적인 여파는 모두 이쪽으로 들어오게 된다.
	*/
	void PushReactionEvent(const FCombatEvent& NewEvent);

	/*
	* 사망 여파 전용 입구. 액션 중이면 보류함 마지막의 사망 묶음에 합치고
	* 아니면 새 묶음을 만든다. 액션 밖이면 1명짜리 묶음으로 즉시 Push함
	*/
	void PushDeathReaction(const FUnitDeathEntry& Entry);

	// 서버 전용. 상태 동기화 이벤트(FStateSyncPayload)에 담을 객체를 등록한다 (IStateSyncable 구현체).
	// 사라진 객체(사망·파괴)도 남겨 둔다 — "사라져 있어야 함"도 정답이다. 파괴된 액터는 자동으로 빠진다
	void S_RegisterStateSyncTarget(AActor* Target);

	// 테스트용: 이 기기(월드)에서 이동·스킬·사망·부활 연출을 재생하지 않고 바로 넘긴다.
	// 콘솔 변수가 아닌 이유: PIE는 기본으로 호스트·클라를 한 프로세스에서 돌려 콘솔 변수가 같이 켜진다
	void SetDebugSkipPresentation(bool bSkip) { bDebugSkipPresentation = bSkip; }

	// 로컬 연출 큐가 재생 중인가 (머신마다 다르게 판단)
	UFUNCTION(BlueprintPure, Category = "Combat Event")
	bool IsPresenting() const { return bIsProcessing; }

	// 서버: 행동 구간 안인가 (여파 이벤트가 보류되는 중)
	bool IsInAction() const { return ActionDepth > 0; }

protected:
	virtual void BeginPlay() override;

	// 서버 → 모든 클라(서버 자신 포함) 방송용, 저장 안 됨
	UFUNCTION(NetMulticast, Reliable)
	void MulticastPresentCombatEvent(const FCombatEvent& Event);

	// 전투 이벤트와 같은 채널에서 이전 이벤트 뒤에 도착하는 확인 요청.
	UFUNCTION(NetMulticast, Reliable)
	void NetMulticast_RequestPresentationComplete(int32 StageSerial, int32 WaitId, int32 EventSerial);

	UFUNCTION()
	void HandlePlayerListChanged();

	void S_HandleWaitTimeout();
	void S_FinishWait();
	void L_TryReportPresentationComplete();

	void ProcessNextQueuedEvent();
	
	void FlushPendingReactions();

	// 하던 일 하나가 끝났다: 사망·부활을 보내고, 줄 선 자동 발동을 하나씩 실행한다. 줄이 빌 때까지 반복한다
	void S_Settle();

	void ForceFinishPresentation();

	// 번호 검사 뒤 공통 완료 처리
	void FinishCurrentPresentation();

	// 잘린 연출을 "끝났어야 할 모습"으로 즉시 맞춘다 (페이로드 기준). 완료 통보는 하지 않는다
	void FinalizeEvent(const FCombatEvent& Event);

	void SetProcessing(bool bNewProcessing);

	// ── 이벤트 종류별 연출 ──────────────────────────────
	// 규칙: 연출을 시작했으면 끝날 때 NotifyPresentationFinished가 불려야 하고,
	//       시작할 수 없으면(대상 없음 등) 그 자리에서 바로 부른다. 안 그러면 큐가 타임아웃까지 멈춘다.
	void PresentEffect(const FCombatEvent& Event, const FEffectEventPayload& Payload);
	void HandleEffectPresented(int32 Serial);
	void HandlePresentationWaitStarted(float ExpectedSeconds, int32 Serial);
	void PresentDeaths(const FCombatEvent& Event, const FUnitsDiedPayload& Payload);
	void PresentRevive(const FCombatEvent& Event);
	void PresentMove(const FCombatEvent& Event, const FMoveEventPayload& Payload);
	void PresentCombatEnd(const FCombatEvent& Event, const FCombatEndPayload& Payload);
	void PresentStateSync(const FCombatEvent& Event, const FStateSyncPayload& Payload);

	// 서버: 등록된 객체의 지금 상태로 상태 동기화 이벤트를 만들어 보낸다 (가장 바깥 행동이 끝날 때)
	void PushStateSync();

	// ======================================== PROPERTIES ========================================
protected:
	// 로컬 재생 대기열 - 리플리케이트 아님, 각자 자기 컴퓨터에서만 관리
	UPROPERTY()
	TArray<FCombatEvent> LocalPresentationQueue;

	bool bIsProcessing = false;

	FTimerHandle PresentationTimeoutHandle;

	// 서버: 대기 시작 시점의 참가자만 포함. 이벤트가 없는 연속 턴도 WaitId로 구분한다.
	TArray<TWeakObjectPtr<APlayerState>> WaitingPlayers;
	int32 ActiveWaitId = 0;
	int32 WaitStageSerial = 0;
	int32 WaitEventSerial = 0;
	FTimerHandle WaitTimerHandle;
	FTimerDelegate OnPresentationsReady;

	// 로컬: 이전 대기가 만료됐으면 최신 요청만 보고한다.
	FSimpleDelegate PendingPresentationReport;

	// 연출이 끝나지 않고 너무 오래 걸리면 강제로 끝내기 위한 타이머
	static constexpr float PresentationTimeoutSeconds = 8.f;

	// 대본의 시간 제한은 Step마다 다시 센다 = 예상 시간 + 이만큼 (기본보다 짧아지지 않는다)
	static constexpr float StepTimeoutMarginSeconds = 2.f;

	int32 ActionDepth = 0;

	// 서버 전용. 0보다 크면 하던 일이 끝나지 않아 여파를 정리하지 않는다
	int32 SettleLockCount = 0;

	// 서버에서만 사용되는 펜딩 리액션 배열
	UPROPERTY()
	TArray<FCombatEvent> PendingReactions;

	FCombatTriggerQueue TriggerQueue;

	// 무한으로 쌓이는 것을 방지하기 위해 걸어놓는 제한.
	static constexpr int32 MaxReactionChain = 16;

	// 여러 유닛이 동시에 연출할 때, 이번 이벤트에서 아직 끝나지 않은 연출 수 .
	int32 PendingFinishCount = 0;

	// 서버 전용. 마지막으로 매긴 이벤트 번호
	int32 LastPushedSerial = 0;

	// 큐가 비어도 첫 수신 이후에는 복제값으로 초기 보정을 하지 않는다.
	int32 LastReceivedSerial = 0;

	// 이 기기에서 지금 재생 중인 이벤트 번호 (복제 안 함). 재생 중이 아니면 0
	int32 PresentingSerial = 0;

	bool bDebugSkipPresentation = false;

	// 서버 전용. 상태 동기화 이벤트에 담을 객체들
	TArray<TWeakObjectPtr<AActor>> StateSyncTargets;

	// 지금 재생 중인 이벤트. 타임아웃 때 Finalize에 쓴다
	UPROPERTY()
	FCombatEvent PresentingEvent;

	// 지금 재생 중인 대본 (DA의 대본을 복제한 것)
	UPROPERTY(Transient)
	TObjectPtr<UCombatPresentation> ActivePresentation;
};

/*
* 중간에 return이 일어나도 EndAction이 호출되도록 보장하는 스코프 가드
* BeginAction/EndAction은 반드시 쌍으로 호출되어야 한다.
*/
struct SYNCHROPOST_API FCombatActionScope
{
	explicit FCombatActionScope(UCombatEventComponent* InComp)
		: Comp(InComp)
	{
		if (Comp)
		{
			Comp->BeginAction();
		}
	}

	~FCombatActionScope()
	{
		if (Comp)
		{
			Comp->EndAction();
		}
	}

	FCombatActionScope(const FCombatActionScope&) = delete;
	FCombatActionScope& operator=(const FCombatActionScope&) = delete;

private:
	UCombatEventComponent* Comp = nullptr;
};

/*
* 하던 일 하나(본체, 턴 시작·끝 효과)가 끝날 때까지 여파를 정리하지 않게 막는다.
* 본체 도중에도 발판 같은 그리드 트리거가 다른 스킬을 쓸 수 있다. 그 구간이 닫힐 때 정리하면 맞는 연출보다 사망이 먼저 나간다.
*/
struct SYNCHROPOST_API FCombatSettleLock
{
	explicit FCombatSettleLock(UCombatEventComponent* InComp)
		: Comp(InComp)
	{
		if (Comp != nullptr)
		{
			Comp->S_AddSettleLock();
		}
	}

	~FCombatSettleLock()
	{
		if (Comp != nullptr)
		{
			Comp->S_RemoveSettleLock();
		}
	}

	FCombatSettleLock(const FCombatSettleLock&) = delete;
	FCombatSettleLock& operator=(const FCombatSettleLock&) = delete;

private:
	UCombatEventComponent* Comp = nullptr;
};

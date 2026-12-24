#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "Types/SPSkillStructure.h"
#include "Types/SPGameFlowStructure.h"
#include "Types/SPItemStructure.h"
#include "SPPlayerController.generated.h"

class AGridVisualizer;
class UTileMapDataAsset;
class AUnit;
class UGridActionMode;
class UItemBase;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnSelectionChanged, AActor*, NewSelected);
DECLARE_MULTICAST_DELEGATE_OneParam(FOnCommandRejected, ECommandBlockReason /*Reason*/);
DECLARE_MULTICAST_DELEGATE_ThreeParams(FOnRewardClaimRejected, ERewardClaimRejectReason /*Reason*/, int32 /*StageSerial*/, int32 /*RevealIndex*/);
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnEquipItemRejected, EEquipItemResult /*Reason*/, int32 /*UnitSlotIndex*/);

UCLASS()
class SYNCHROPOST_API ASPPlayerController : public APlayerController
{
	GENERATED_BODY()

#if WITH_DEV_AUTOMATION_TESTS
	friend class FFreeDeployTest;
#endif

	// ========================================== EVENTS ==========================================
public:
	// 선택이 바뀔 때 알린다.
	UPROPERTY(BlueprintAssignable, Category = "Selection")
	FOnSelectionChanged OnSelectionChangedEvent;

	// 서버가 이 기기의 명령(이동·스킬·턴 끝)을 거부했을 때 이 기기에서 알린다. 화면 표시는 아직 없다
	FOnCommandRejected OnCommandRejectedEvent;

	// 서버가 이 기기의 보상 받기를 거부했을 때 이 기기에서 알린다
	FOnRewardClaimRejected OnRewardClaimRejectedEvent;

	// 서버가 이 기기의 장착·해제 요청을 거부했을 때 이 기기에서 알린다
	FOnEquipItemRejected OnEquipItemRejectedEvent;

	// ========================================= FUNCTIONS ========================================
public:
	ASPPlayerController();
	virtual void BeginPlay() override;

	/*
	* 좌클릭 단일 진입점. 액션 모드면 행동 확정, 혹은 정보 조회용 선택/해제 
	* BP 입력에서 ConfirmAction 대신 이것을 호출합니다.
	*/
	UFUNCTION(BlueprintCallable, Category = "Input")
	void HandlePrimaryClick();

	UFUNCTION(BlueprintCallable, Category = "Selection")
	void SelectTarget(AActor* NewSelected);

	UFUNCTION(BlueprintCallable, Category = "Selection")
	AActor* GetSelectedTarget() const { return SelectedTarget.Get(); }

	UFUNCTION(BlueprintCallable, Category = "Selection")
	AActor* GetHoveredTarget() const { return HoveredTarget.Get(); }

	// 대상이 유닛일 때만 돌려준다 (행동 패널 등 유닛 정보가 필요한 곳용)
	UFUNCTION(BlueprintCallable, Category = "Selection")
	AUnit* GetSelectedUnit() const;

	UFUNCTION(BlueprintCallable, Category = "Selection")
	AUnit* GetHoveredUnit() const;

	UFUNCTION(BlueprintCallable, Category = "Action Mode")
	void EnterMoveMode();

	UFUNCTION(BlueprintCallable, Category = "Action Mode")
	void EnterSkillMode(FGameplayTag SkillSlotTag);

	UFUNCTION(BlueprintCallable, Category = "Action Mode")
	void ExitActionMode();

	UFUNCTION(BlueprintCallable, Category = "Action Mode")
	void ConfirmAction();

	UFUNCTION()
	void HandleTileGridUpdated();

	// 지금 행동할 유닛을 반환. 없으면 nullptr 반환. 서버에서만 유효
	UFUNCTION(BlueprintCallable, Category = "Turn")
	AUnit* GetActingUnit() const;

	/** 행동 패널이 보여줄 유닛. 지금은 행동 중인 유닛 (UI 패스 때 선택 유닛으로) */
	UFUNCTION(BlueprintPure, Category = "Command")
	AUnit* GetPanelUnit() const;

	/** 게임 규칙상 이 유닛에게 명령할 수 없는 이유. 서버·클라 공통 */
	UFUNCTION(BlueprintPure, Category = "Command")
	ECommandBlockReason GetCommandBlockReason(const AUnit* Unit) const;

	/** 패널 유닛 기준 규칙 + 로컬 연출 여부. UI 전용 */
	UFUNCTION(BlueprintPure, Category = "Command")
	ECommandBlockReason GetPanelBlockReason() const;

	UFUNCTION(Server, Reliable)
	void Server_ExecuteSkill(AUnit* Unit, const FGameplayTag& SkillSlotTag, const FSkillTargetData& Target);

	UFUNCTION(Server, Reliable)
	void Server_RequestMove(AUnit* Unit, const FIntPoint& Destination);

	UFUNCTION(Server, Reliable)
	void Server_RequestEndTurn();

	UFUNCTION(Server, Reliable)
	void Server_NotifyClientReady();

	UFUNCTION(Server, Reliable)
	void Server_ReportPresentationComplete(int32 StageSerial, int32 WaitId, int32 EventSerial);

	UFUNCTION(Server, Reliable)
	void Server_SetReady(int32 StageSerial, bool bReady);

	UFUNCTION(Server, Reliable)
	void Server_PlaceUnit(int32 StageSerial, AUnit* Unit, const FIntPoint& Coord);

	// 공개 순번 RevealIndex의 보상을 UnitSlotIndex번 슬롯으로 받겠다 (결정 0030)
	UFUNCTION(Server, Reliable)
	void Server_ClaimReward(int32 StageSerial, int32 RevealIndex, int32 UnitSlotIndex);

	UFUNCTION(Server, Reliable)
	void Server_VoteNode(int32 StageSerial, int32 NodeIndex);

	// 인벤토리의 Item을 그 부위 EquipSlotIndex번 칸에 낀다 (INDEX_NONE = 첫 빈칸). 칸에 있던 장비는 인벤토리로.
	// 아이템은 순서가 아니라 포인터로 보낸다: FastArray 순서는 기기마다 다를 수 있다 (결정 0027).
	// StageSerial은 싣지 않는다: 진행 RPC가 아니고, 서버가 지금 상태로 다시 검사한다
	UFUNCTION(Server, Reliable)
	void Server_EquipItem(int32 UnitSlotIndex, UItemBase* Item, int32 EquipSlotIndex);

	// 끼워진 Item을 해제한다. 칸이 아니라 아이템으로 보낸다: 화면이 늦어도 그 칸에 새로 들어온 다른 장비를 빼지 않는다
	UFUNCTION(Server, Reliable)
	void Server_UnequipItem(int32 UnitSlotIndex, UItemBase* Item);

	// 내 슬롯의 Item(인벤토리 또는 장착 중)을 ToUnitSlotIndex번 슬롯 인벤토리로 넘긴다 (3-4). 받는 사람 수락은 없다.
	// 장착 요청과 같은 이유로 StageSerial은 싣지 않는다: 누구의 준비도 풀지 않고, 서버가 지금 상태로 다시 검사한다.
	// 거부되면 Client_EquipItemRejected(이유, FromUnitSlotIndex)
	UFUNCTION(Server, Reliable)
	void Server_TransferItem(int32 FromUnitSlotIndex, UItemBase* Item, int32 ToUnitSlotIndex);

	// 클라는 명령 RPC를 보낸 직후 액션 모드를 닫는다. 레이스로 거부되면 클릭이 씹힌 것처럼 보여서 이유를 알려준다
	UFUNCTION(Client, Reliable)
	void Client_CommandRejected(ECommandBlockReason Reason);

	// 보상 받기가 거부됐을 때 (늦게 눌렀거나 내 슬롯이 아님). StageSerial·RevealIndex는 거부된 요청에 실렸던 값.
	// 결과 창은 지금 기다리는 요청의 거부일 때만 대기를 푼다
	UFUNCTION(Client, Reliable)
	void Client_RewardClaimRejected(ERewardClaimRejectReason Reason, int32 StageSerial, int32 RevealIndex);

	// 장착·해제·넘기기가 거부됐을 때. 성공은 따로 알리지 않는다 (슬롯 복제가 도착하면 창이 다시 그린다)
	UFUNCTION(Client, Reliable)
	void Client_EquipItemRejected(EEquipItemResult Reason, int32 UnitSlotIndex);

	// 테스트용 콘솔 명령

	// 공개 중인 보상을 그 슬롯으로 요청한다. RevealIndex를 주면 그 순번으로 보낸다 (늦은 요청 거부 확인용)
	UFUNCTION(Exec)
	void SPClaimReward(int32 UnitSlotIndex, int32 RevealIndex = -1);

	// 요청 경로(Server_EquipItem)로 보낸다 → 거부 확인용. 칸을 빼면 첫 빈칸
	UFUNCTION(Exec)
	void SPEquip(int32 UnitSlotIndex, int32 InventoryIndex, int32 EquipSlotIndex = -1);

	// 부위: Weapon|Head|Chest|Hands|Feet|Accessory|Artifact (또는 태그 전체 이름)
	UFUNCTION(Exec)
	void SPUnequip(int32 UnitSlotIndex, const FString& EquipmentName, int32 EquipSlotIndex = 0);

	// 요청 경로(Server_TransferItem)로 보낸다 → 거부 확인용. 인벤토리 InventoryIndex번 아이템을 ToUnitSlotIndex번 슬롯으로
	UFUNCTION(Exec)
	void SPGive(int32 FromUnitSlotIndex, int32 InventoryIndex, int32 ToUnitSlotIndex);

	// 장착 중인 아이템을 넘긴다. 부위 이름은 SPUnequip과 같다
	UFUNCTION(Exec)
	void SPGiveEquipped(int32 FromUnitSlotIndex, const FString& EquipmentName, int32 EquipSlotIndex, int32 ToUnitSlotIndex);

	UFUNCTION(Exec)
	void SPReady(int32 bReady = 1);

	// 다른 담당자·지난 스테이지 요청도 같은 RPC로 검증한다.
	UFUNCTION(Exec)
	void SPPlace(int32 UnitSlotIndex, int32 X, int32 Y, int32 StageSerial = -1);

	UFUNCTION(Exec)
	void SPVote(int32 ChoiceOrder = 0);

	// 이 창(기기)에서만 연출을 건너뛴다 → 상태 동기화 이벤트 보정 확인용. 1 켬 / 0 끔
	UFUNCTION(Exec)
	void SPSkipPresentation(int32 bSkip = 1);

	bool IsReadyForStageData() const { return bIsReadyForStageData; }

	// 디버그

	// Getter

	FORCEINLINE AGridVisualizer* GetGridVisualizer() const { return GridVisualizer; }

protected:
	virtual void Tick(float DeltaSeconds) override;

	virtual void OnRep_PlayerState() override;

	// 커서 아래의 좌표와 유닛을 추적한다. 액션 모드와 무관함
	// 마우스와 카메라가 그대로면 건너뛴다. bForce면 무조건 다시 잰다 (클릭 직전)
	void UpdateCursorTarget(bool bForce = false);
	void ClearCursorTarget();

	// 액션 모드가 미리보기를 채우고 GridVisualizer가 그린다. 모드가 있을 때만 의미 있음
	void RefreshActionModePreview();

	// 호버 대상이 바뀌었을 때 이전/새 대상에 알린다
	void SetHoveredTarget(AActor* NewHovered);

	void EnterActionMode(UGridActionMode* NewMode);

	UFUNCTION()
	void HandleUnitTurnEnd(AUnit* Unit);

	// 이 플레이어가 지금 이 유닛에게 명령할 수 있는지 검증한다. 거부하면 로그를 남기고 요청자에게 Client_CommandRejected를 보낸다
	bool S_ValidateCommand(const AUnit* Unit);

private:
	UFUNCTION()
	void HandleLocalDeployReadyChanged(bool bCanReady);

	// ======================================== PROPERTIES ========================================
protected:
	UPROPERTY(EditDefaultsOnly, Category = "Grid Visualizer")
	TSubclassOf<AGridVisualizer> GridVisualizerClass;

	UPROPERTY()
	TObjectPtr<AGridVisualizer> GridVisualizer;

	FVector2D LastMouseScreenPosition = FVector2D(-1.0f, -1.0f);

	// 마우스가 가만히 있어도 카메라가 움직이면 커서 아래 칸이 바뀐다
	FVector LastCameraLocation = FVector::ZeroVector;
	FRotator LastCameraRotation = FRotator::ZeroRotator;

	UPROPERTY()
	TObjectPtr<UGridActionMode> ActiveActionMode;

	FIntPoint LastHoveredCoord = FIntPoint(MIN_int32, MIN_int32);

	TWeakObjectPtr<AActor> SelectedTarget;

	TWeakObjectPtr<AActor> HoveredTarget;

	bool bIsReadyForStageData = false;
};

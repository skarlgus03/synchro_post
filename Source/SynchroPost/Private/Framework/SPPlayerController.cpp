#include "Framework/SPPlayerController.h"
#include "GridVisual/GridVisualizer.h"
#include "Grid/TileMapDataAsset.h"
#include "Unit/Unit.h"
#include "Unit/GridMoveComponent.h"
#include "Framework/TurnManager.h"
#include "Framework/GridManager.h"
#include "Framework/RunProgressComponent.h"
#include "Grid/GridActionMode.h"
#include "Framework/StageGameMode.h"
#include "Grid/GridStateComponent.h"
#include "Framework/SPGameState.h"
#include "Framework/TurnStateComponent.h"
#include "Slot/UnitSlotComponent.h"
#include "Slot/UnitSlot.h"
#include "Item/ItemBase.h"
#include "GameFramework/PlayerState.h"
#include "SynchroPost.h"
#include "Unit/SkillComponent.h"
#include "Framework/CombatEventComponent.h"
#include "Interfaces/Selectable.h"
#include "Math/GridOutline.h"
#include "HAL/IConsoleManager.h"
#include "Framework/SPPlayerState.h"
#include "UI/SPHUD.h"
#include "Camera/PlayerCameraManager.h"

static TAutoConsoleVariable<int32> CVarDeployAutoReady(
	TEXT("sp.Deploy.AutoReady"),
	0,
	TEXT("1이면 배치 단계에서 준비 가능해지는 순간 자동으로 준비 (개발용)"),
	ECVF_Cheat);

namespace SPPlayerControllerPrivate
{
	// 개발용 명령의 부위 이름 → 태그. "Weapon", "Head" 같은 짧은 이름이나 태그 전체 이름
	FGameplayTag FindEquipmentTagByName(const FString& EquipmentName)
	{
		for (const FString& Candidate : { EquipmentName, TEXT("Item.Equipment.") + EquipmentName, TEXT("Item.Equipment.Armor.") + EquipmentName })
		{
			const FGameplayTag EquipmentTag = FGameplayTag::RequestGameplayTag(FName(*Candidate), false);
			if (EquipmentTag.IsValid())
			{
				return EquipmentTag;
			}
		}
		UE_LOG(LogSP, Warning, TEXT("[Item] 부위를 찾지 못했다 - %s"), *EquipmentName);
		return FGameplayTag();
	}
}



ASPPlayerController::ASPPlayerController()
{
	PrimaryActorTick.bCanEverTick = true;
}

void ASPPlayerController::BeginPlay()
{
	Super::BeginPlay();

	if (IsLocalController())
	{
		if (GridVisualizerClass)
		{
			GridVisualizer = GetWorld()->SpawnActor<AGridVisualizer>(GridVisualizerClass);
			if (GridVisualizer)
			{
				// 이미 데이터가 와 있는 경우
				GridVisualizer->PopulateFromGrid();
			}
		}
		// BeginPlay 때 GameState는 항상 있다 (AUnit::BeginPlay 주석과 같은 엔진 근거). 재구독은 필요 없다
		if (ASPGameState* SPGameState = GetWorld()->GetGameState<ASPGameState>())
		{
			if (UTurnStateComponent* TurnState = SPGameState->GetTurnStateComponent())
			{
				TurnState->OnUnitTurnEndEvent.AddDynamic(this, &ASPPlayerController::HandleUnitTurnEnd);
			}
			if (UGridStateComponent* GridState = SPGameState->GetGridStateComponent())
			{
				GridState->OnTileGridUpdatedEvent.AddUniqueDynamic(this, &ASPPlayerController::HandleTileGridUpdated);
			}
			if (URunProgressComponent* RunProgress = SPGameState->GetRunProgressComponent())
			{
				RunProgress->OnLocalDeployReadyChangedEvent.AddDynamic(this, &ASPPlayerController::HandleLocalDeployReadyChanged);
			}
		}
		// 클라이언트가 스테이지 데이터를 받을 준비가 되었음을 서버에 알림
		Server_NotifyClientReady();
	}


	bShowMouseCursor = true;

}

void ASPPlayerController::HandlePrimaryClick()
{
	// 이번 틱에 카메라가 움직였을 수 있다. 클릭은 지금 커서 아래 칸 기준
	UpdateCursorTarget(true);

	// 배치 중에는 빈 칸 클릭만 확정이다. 유닛을 누르면 선택을 바꾼다.
	AUnit* Unit = GetHoveredUnit();
	if (Unit && (ActiveActionMode == nullptr || ActiveActionMode->IsA<UDeployActionMode>()))
	{
		const URunProgressComponent* Run = URunProgressComponent::Get(this);
		if (Run && Run->GetDisplayPhase() == ERunPhase::Deploy)
		{
			SelectTarget(Unit);
			if (Run->CanLocalPlayerReady() && Run->CanDeployUnit(this, Run->GetStageLoadSerial(), Unit))
			{
				UDeployActionMode* Mode = NewObject<UDeployActionMode>(this);
				Mode->InitializeDeployment(Unit, this, Run->GetStageLoadSerial());
				EnterActionMode(Mode);
			}
			else
			{
				ExitActionMode();
			}
			return;
		}
	}

	// 좌클릭의 의미는 모드가 정함
	if (ActiveActionMode)
	{
		ConfirmAction();
		return;
	}

	// 액션 모드가 아니면 정보 조회용 선택임. 빈 곳을 클릭하면 nullptr->해제
	SelectTarget(HoveredTarget.Get());
}

void ASPPlayerController::SelectTarget(AActor* NewSelected)
{
	if (NewSelected && NewSelected->Implements<USelectable>() == false)
	{
		NewSelected = nullptr;
	}

	AActor* Previous = SelectedTarget.Get();
	if (Previous == NewSelected)
	{
		return;
	}

	if (ISelectable* PreviousSelectable = Cast<ISelectable>(Previous))
	{
		PreviousSelectable->SetSelected(false);
	}

	SelectedTarget = NewSelected;

	if (ISelectable* NewSelectable = Cast<ISelectable>(NewSelected))
	{
		NewSelectable->SetSelected(true);
	}

	OnSelectionChangedEvent.Broadcast(NewSelected);
}

AUnit* ASPPlayerController::GetSelectedUnit() const
{
	return Cast<AUnit>(SelectedTarget.Get());
}

AUnit* ASPPlayerController::GetHoveredUnit() const
{
	return Cast<AUnit>(HoveredTarget.Get());
}

void ASPPlayerController::EnterMoveMode()
{
	AUnit* CurrentUnit = GetPanelUnit();
	if (GetPanelBlockReason() != ECommandBlockReason::None)
	{
		return;
	}

	UMoveActionMode* MoveMode = NewObject<UMoveActionMode>(this);
	MoveMode->Initialize(CurrentUnit, this);
	EnterActionMode(MoveMode);
}

void ASPPlayerController::EnterSkillMode(FGameplayTag SkillSlotTag)
{
	AUnit* CurrentUnit = GetPanelUnit();
	if (GetPanelBlockReason() != ECommandBlockReason::None)
	{
		return;
	}

	USkillActionMode* SkillMode = NewObject<USkillActionMode>(this);
	SkillMode->Initialize(CurrentUnit, this);
	SkillMode->SetSkillSlotTag(SkillSlotTag);
	EnterActionMode(SkillMode);
}

void ASPPlayerController::ExitActionMode()
{
	if (GridVisualizer)
	{
		GridVisualizer->ClearPreview();
		GridVisualizer->SetGridRevealed(false);
	}
	ActiveActionMode = nullptr;
}

void ASPPlayerController::ConfirmAction()
{
	UE_LOG(LogTemp, Warning, TEXT("ConfirmAction 호출됨 Coord = %s"), *LastHoveredCoord.ToString());

	if (ActiveActionMode == nullptr)
	{
		return;
	}
	if (ActiveActionMode->IsValidTarget(LastHoveredCoord) == false)
	{
		return;
	}
	const bool bSelectionComplete = ActiveActionMode->RegisterSelection(LastHoveredCoord);
	if (bSelectionComplete == false)
	{
		return;
	}

	ActiveActionMode->ConfirmAction(LastHoveredCoord);
	ExitActionMode();
}

void ASPPlayerController::HandleTileGridUpdated()
{
	if (GridVisualizer)
	{
		GridVisualizer->PopulateFromGrid();
	}

	const URunProgressComponent* Run = URunProgressComponent::Get(this);
	if (Run == nullptr || Run->GetDisplayPhase() != ERunPhase::Deploy)
	{
		return;
	}

	// 유닛의 화면 위치와 점유 복제는 따로 도착한다. 배치 모드 밖에서도
	// 커서가 멈춘 칸의 점유자를 다시 읽어 이전 유닛의 체력바 강조를 해제한다.
	const UGridManager* Grid = GetWorld()->GetSubsystem<UGridManager>();
	if (Grid && (GetHoveredTarget() == nullptr || GetHoveredUnit()))
	{
		SetHoveredTarget(Grid->GetUnitAt(LastHoveredCoord));
	}
	if (Cast<UDeployActionMode>(ActiveActionMode))
	{
		RefreshActionModePreview();
	}
}

AUnit* ASPPlayerController::GetActingUnit() const
{
	const UTurnStateComponent* TurnState = UTurnStateComponent::Get(this);
	return TurnState ? TurnState->GetCurrentUnit() : nullptr;
}

AUnit* ASPPlayerController::GetPanelUnit() const
{
	return GetActingUnit();
}

ECommandBlockReason ASPPlayerController::GetCommandBlockReason(const AUnit* Unit) const
{
	const URunProgressComponent* RunProgress = URunProgressComponent::Get(this);
	if (RunProgress == nullptr || RunProgress->GetRunPhase() != ERunPhase::Combat)
	{
		return ECommandBlockReason::NotInCombat;
	}

	if (Unit == nullptr)
	{
		return ECommandBlockReason::NoUnit;
	}
	if (Unit->IsControlledBy(PlayerState) == false)
	{
		return ECommandBlockReason::NotMyUnit;
	}
	if (GetActingUnit() != Unit)
	{
		return ECommandBlockReason::NotThisUnitsTurn;
	}
	return ECommandBlockReason::None;
}

ECommandBlockReason ASPPlayerController::GetPanelBlockReason() const
{
	const ECommandBlockReason Reason = GetCommandBlockReason(GetPanelUnit());

	if (Reason != ECommandBlockReason::None)
	{
		return Reason;
	}

	const UCombatEventComponent* CombatEventComp = UCombatEventComponent::Get(this);
	if (CombatEventComp && CombatEventComp->IsPresenting())
	{
		return ECommandBlockReason::Presenting;
	}
	return ECommandBlockReason::None;
}

void ASPPlayerController::Server_RequestMove_Implementation(AUnit* Unit, const FIntPoint& Destination)
{
	if (S_ValidateCommand(Unit) == false)
	{
		return;
	}
	UGridMoveComponent* MoveComp = Unit->GetGridMoveComponent();
	if (MoveComp == nullptr || MoveComp->RequestMove(Destination) == false)
	{
		// 클라는 요청을 보내며 액션 모드를 이미 닫았다. 실행 실패도 알려야 화면이 멈춘 것처럼 보이지 않는다
		UE_LOG(LogSP, Log, TEXT("[Cmd] 이동 실패 | 유닛=%s 목적지=%s"), *GetNameSafe(Unit), *Destination.ToString());
		Client_CommandRejected(ECommandBlockReason::MoveRejected);
	}
}

void ASPPlayerController::Server_ExecuteSkill_Implementation(AUnit* Unit, const FGameplayTag& SkillSlotTag, const FSkillTargetData& Target)
{
	if (S_ValidateCommand(Unit) == false)
	{
		return;
	}
	USkillComponent* SkillComp = Unit->GetSkillComponent();
	if (SkillComp == nullptr || SkillComp->ExecuteSkill(SkillSlotTag, Target) == false)
	{
		UE_LOG(LogSP, Log, TEXT("[Cmd] 스킬 실패 | 유닛=%s 스킬=%s"), *GetNameSafe(Unit), *SkillSlotTag.ToString());
		Client_CommandRejected(ECommandBlockReason::SkillRejected);
	}
}

void ASPPlayerController::Server_RequestEndTurn_Implementation()
{
	if (S_ValidateCommand(GetActingUnit()) == false) 
	{
		return;
	}
	if (UTurnManager* TurnManager = GetWorld()->GetSubsystem<UTurnManager>())
	{
		TurnManager->EndCurrentUnitTurn();
	}
}

void ASPPlayerController::Server_ReportPresentationComplete_Implementation(int32 StageSerial, int32 WaitId, int32 EventSerial)
{
	if (UCombatEventComponent* Events = UCombatEventComponent::Get(this))
	{
		Events->S_ReportPresentationComplete(GetPlayerState<APlayerState>(), StageSerial, WaitId, EventSerial);
	}
}

void ASPPlayerController::Server_NotifyClientReady_Implementation()
{
	UE_LOG(LogTemp, Warning, TEXT("Server_NotifyClientReady_Implementation 호출됨: %s"), *GetName());
	if (bIsReadyForStageData)
	{
		return;
	}
	bIsReadyForStageData = true;
	// 슬롯 분배는 접속 처리(ASPGameMode::PostLogin / Logout)에서 한다. 여기서 다시 나누면 재접속 복원이 덮인다
}

void ASPPlayerController::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (IsLocalController())
	{
		// 재접속으로 담당 슬롯이 바뀌면 마우스 이동 없이도 선택 중인 배치를 종료한다.
		const UDeployActionMode* Deploy = Cast<UDeployActionMode>(ActiveActionMode);
		if (Deploy && Deploy->CanContinue() == false)
		{
			ExitActionMode();
		}
		UpdateCursorTarget();
	}
}

void ASPPlayerController::UpdateCursorTarget(bool bForce)
{
	float MouseX, MouseY;
	if (GetMousePosition(MouseX, MouseY) == false)
	{
		ClearCursorTarget();
		return;
	}
	const FVector2D CurrentMousePos(MouseX, MouseY);
	const FVector CameraLocation = PlayerCameraManager ? PlayerCameraManager->GetCameraLocation() : FVector::ZeroVector;
	const FRotator CameraRotation = PlayerCameraManager ? PlayerCameraManager->GetCameraRotation() : FRotator::ZeroRotator;

	const bool bUnchanged = CurrentMousePos.Equals(LastMouseScreenPosition, 0.5f)
		&& CameraLocation.Equals(LastCameraLocation, 0.1f)
		&& CameraRotation.Equals(LastCameraRotation, 0.01f);
	if (bUnchanged && bForce == false)
	{
		return;
	}
	LastMouseScreenPosition = CurrentMousePos;
	LastCameraLocation = CameraLocation;
	LastCameraRotation = CameraRotation;

	FHitResult Hit;
	if (GetHitResultUnderCursor(ECC_Visibility, false, Hit) == false)
	{
		ClearCursorTarget();
		return;
	}

	// (1) 커서에 직접 맞은 선택 가능 대상 — 그리드 유무와 무관 (나중에 상인 NPC·출구 등)
	AActor* HitActor = Hit.GetActor();
	AActor* NewHovered = (HitActor && HitActor->Implements<USelectable>()) ? HitActor : nullptr;

	UGridManager* GridManager = GetWorld()->GetSubsystem<UGridManager>();
	if (GridManager == nullptr)
	{
		SetHoveredTarget(NewHovered);
		return;
	}

	// (2) 칸 계산. 대상을 직접 맞혔으면 그 대상이 선 칸, 아니면 바닥을 가리킨 칸의 점유자
	const FVector ProbeLocation = NewHovered ? NewHovered->GetActorLocation() : Hit.Location;
	const FIntPoint NewCoord = GridManager->WorldLocationToCoord(ProbeLocation);

	// 점유가 먼저 갱신되면 이전 위치에 남은 메시가 클릭을 가로챌 수 있다.
	const URunProgressComponent* Run = URunProgressComponent::Get(this);
	if (NewHovered == nullptr || (Cast<AUnit>(NewHovered) && Run && Run->GetDisplayPhase() == ERunPhase::Deploy))
	{
		AActor* Occupant = GridManager->GetOccupantAt(NewCoord);
		NewHovered = Occupant && Occupant->Implements<USelectable>() ? Occupant : nullptr;
	}

	SetHoveredTarget(NewHovered);

	// (3) 좌표가 바뀌었으면 액션 모드 프리뷰 갱신
	if (NewCoord == LastHoveredCoord)
	{
		return;
	}
	LastHoveredCoord = NewCoord;

	if (ActiveActionMode)
	{
		RefreshActionModePreview();
	}
}

void ASPPlayerController::ClearCursorTarget()
{
	SetHoveredTarget(nullptr);
	if (LastHoveredCoord != FIntPoint::NoneValue)
	{
		// 그리드 밖 클릭이 직전에 가리킨 칸으로 확정되지 않게 한다.
		LastHoveredCoord = FIntPoint::NoneValue;
		RefreshActionModePreview();
	}
}

void ASPPlayerController::RefreshActionModePreview()
{
	if (ActiveActionMode == nullptr || GridVisualizer == nullptr)
	{
		return;
	}

	// 모드가 보여줄 것을 채우고, Visualizer가 이전 것을 지우고 새로 그리게 함.
	FGridPreview Preview;
	ActiveActionMode->BuildPreview(LastHoveredCoord, Preview);
	GridVisualizer->ApplyPreview(Preview);
}



void ASPPlayerController::SetHoveredTarget(AActor* NewHovered)
{
	AActor* Previous = HoveredTarget.Get();
	if (Previous == NewHovered)
	{
		return;
	}
	if(ISelectable* PreviousSelectable = Cast<ISelectable>(Previous))
	{
		PreviousSelectable->SetHovered(false);
	}

	HoveredTarget = NewHovered;

	if (ISelectable* NewSelectable = Cast<ISelectable>(NewHovered))
	{
		NewSelectable->SetHovered(true);
	}
}

void ASPPlayerController::EnterActionMode(UGridActionMode* NewMode)
{
	ExitActionMode();

	UE_LOG(LogSP, Warning, TEXT("[Mode] EnterActionMode | Mode=%s GridVisualizer=%d"),
		*GetNameSafe(NewMode), GridVisualizer ? 1 : 0);


	if (NewMode == nullptr || GridVisualizer == nullptr)
	{
		return;
	}

	GridVisualizer->SetGridRevealed(true);
	ActiveActionMode = NewMode;
	RefreshActionModePreview();

	if (GridOutline::IsDebugEnabled())
	{
		FGridPreview Preview;
		ActiveActionMode->BuildPreview(LastHoveredCoord, Preview);
		GridOutline::DrawDebugLoops(GetWorld(), GridOutline::BuildLoops(Preview.RangeTiles), 5.f);
	}
}


void ASPPlayerController::HandleUnitTurnEnd(AUnit* Unit)
{
	ExitActionMode();
}

bool ASPPlayerController::S_ValidateCommand(const AUnit* Unit)
{
	const ECommandBlockReason Reason = GetCommandBlockReason(Unit);
	if (Reason != ECommandBlockReason::None)
	{
		UE_LOG(LogSP, Warning, TEXT("[Cmd] 거부 - %s | 요청자=%d 담당=%d 유닛=%s"),
			*UEnum::GetValueAsString(Reason),
			PlayerState ? PlayerState->GetPlayerId() : -1,
			(Unit && Unit->GetControllingPlayerState()) ? Unit->GetControllingPlayerState()->GetPlayerId() : -1,
			*GetNameSafe(Unit));
		Client_CommandRejected(Reason);
		return false;
	}
	return true;
}

void ASPPlayerController::OnRep_PlayerState()
{
	Super::OnRep_PlayerState();

	if (ASPHUD* SPHUD = GetHUD<ASPHUD>())
	{
		SPHUD->RefreshLayout();
	}
}


void ASPPlayerController::HandleLocalDeployReadyChanged(bool bCanReady)
{
	if (bCanReady && IsLocalController() && CVarDeployAutoReady.GetValueOnGameThread() != 0)
	{
		if (const URunProgressComponent* RunProgress = URunProgressComponent::Get(this))
		{
			Server_SetReady(RunProgress->GetStageLoadSerial(), true);
		}
	}
}

void ASPPlayerController::Server_SetReady_Implementation(int32 StageSerial, bool bReady)
{
	if (URunProgressComponent* RunProgress = URunProgressComponent::Get(this))
	{
		RunProgress->S_RequestSetReady(this, StageSerial, bReady != 0);
	}
}

void ASPPlayerController::Server_PlaceUnit_Implementation(int32 StageSerial, AUnit* Unit, const FIntPoint& Coord)
{
	if (URunProgressComponent* Run = URunProgressComponent::Get(this))
	{
		Run->S_RequestPlaceUnit(this, StageSerial, Unit, Coord);
	}
}

void ASPPlayerController::Server_ClaimReward_Implementation(int32 StageSerial, int32 RevealIndex, int32 UnitSlotIndex)
{
	if (URunProgressComponent* RunProgress = URunProgressComponent::Get(this))
	{
		RunProgress->S_RequestClaimReward(this, StageSerial, RevealIndex, UnitSlotIndex);
	}
}

void ASPPlayerController::Server_VoteNode_Implementation(int32 StageSerial, int32 NodeIndex)
{
	if (URunProgressComponent* RunProgress = URunProgressComponent::Get(this))
	{
		RunProgress->S_RequestVote(this, StageSerial, NodeIndex);
	}
}

void ASPPlayerController::Server_EquipItem_Implementation(int32 UnitSlotIndex, UItemBase* Item, int32 EquipSlotIndex)
{
	UUnitSlotComponent* SlotComponent = UUnitSlotComponent::Get(this);
	if (SlotComponent == nullptr)
	{
		return;
	}
	const EEquipItemResult Result = SlotComponent->S_RequestEquipItem(PlayerState, UnitSlotIndex, Item, EquipSlotIndex);
	if (Result != EEquipItemResult::Success)
	{
		Client_EquipItemRejected(Result, UnitSlotIndex);
	}
}

void ASPPlayerController::Server_UnequipItem_Implementation(int32 UnitSlotIndex, UItemBase* Item)
{
	UUnitSlotComponent* SlotComponent = UUnitSlotComponent::Get(this);
	if (SlotComponent == nullptr)
	{
		return;
	}
	const EEquipItemResult Result = SlotComponent->S_RequestUnequipItem(PlayerState, UnitSlotIndex, Item);
	if (Result != EEquipItemResult::Success)
	{
		Client_EquipItemRejected(Result, UnitSlotIndex);
	}
}

void ASPPlayerController::Server_TransferItem_Implementation(int32 FromUnitSlotIndex, UItemBase* Item, int32 ToUnitSlotIndex)
{
	UUnitSlotComponent* SlotComponent = UUnitSlotComponent::Get(this);
	if (SlotComponent == nullptr)
	{
		return;
	}
	const EEquipItemResult Result = SlotComponent->S_RequestTransferItem(PlayerState, FromUnitSlotIndex, Item, ToUnitSlotIndex);
	if (Result != EEquipItemResult::Success)
	{
		Client_EquipItemRejected(Result, FromUnitSlotIndex);
	}
}

void ASPPlayerController::Client_CommandRejected_Implementation(ECommandBlockReason Reason)
{
	UE_LOG(LogSP, Warning, TEXT("[Cmd] 서버가 명령을 거부함 - %s (%s)"),
		*UEnum::GetValueAsString(Reason), HasAuthority() ? TEXT("Server") : TEXT("Client"));

	OnCommandRejectedEvent.Broadcast(Reason);
}

void ASPPlayerController::Client_RewardClaimRejected_Implementation(ERewardClaimRejectReason Reason, int32 StageSerial, int32 RevealIndex)
{
	UE_LOG(LogSP, Warning, TEXT("[Reward] 서버가 보상 받기를 거부함 - %s | Stage=%d 순번=%d (%s)"),
		*UEnum::GetValueAsString(Reason), StageSerial, RevealIndex, HasAuthority() ? TEXT("Server") : TEXT("Client"));

	OnRewardClaimRejectedEvent.Broadcast(Reason, StageSerial, RevealIndex);
}

void ASPPlayerController::Client_EquipItemRejected_Implementation(EEquipItemResult Reason, int32 UnitSlotIndex)
{
	UE_LOG(LogSP, Warning, TEXT("[Item] 서버가 장비 변경을 거부함 - %s | Slot=%d (%s)"),
		*UEnum::GetValueAsString(Reason), UnitSlotIndex, HasAuthority() ? TEXT("Server") : TEXT("Client"));

	OnEquipItemRejectedEvent.Broadcast(Reason, UnitSlotIndex);
}

void ASPPlayerController::SPEquip(int32 UnitSlotIndex, int32 InventoryIndex, int32 EquipSlotIndex)
{
	UUnitSlotComponent* SlotComponent = UUnitSlotComponent::Get(this);
	UUnitSlot* Slot = SlotComponent ? SlotComponent->GetUnitSlotByIndex(UnitSlotIndex) : nullptr;
	// 이 기기의 복제본 순서다. 서버 순서와 다를 수 있지만 아이템 포인터로 보내므로 고른 아이템 그대로 간다
	const TArray<FInventoryEntry>* Entries = Slot ? &Slot->GetInventoryEntries() : nullptr;
	UItemBase* Item = (Entries && Entries->IsValidIndex(InventoryIndex)) ? (*Entries)[InventoryIndex].Item.Get() : nullptr;
	UE_LOG(LogSP, Display, TEXT("[Item] SPEquip 요청 | Slot=%d 인벤=%d Item=%s 칸=%d"), UnitSlotIndex, InventoryIndex, *GetNameSafe(Item), EquipSlotIndex);
	Server_EquipItem(UnitSlotIndex, Item, EquipSlotIndex < 0 ? INDEX_NONE : EquipSlotIndex);
}

void ASPPlayerController::SPUnequip(int32 UnitSlotIndex, const FString& EquipmentName, int32 EquipSlotIndex)
{
	const FGameplayTag EquipmentTag = SPPlayerControllerPrivate::FindEquipmentTagByName(EquipmentName);
	if (EquipmentTag.IsValid() == false)
	{
		return;
	}
	// 이 기기 화면에서 그 칸에 보이는 아이템을 보낸다. 빈칸이면 nullptr → 서버가 NotEquipped
	UUnitSlotComponent* SlotComponent = UUnitSlotComponent::Get(this);
	const UUnitSlot* Slot = SlotComponent ? SlotComponent->GetUnitSlotByIndex(UnitSlotIndex) : nullptr;
	UItemBase* Item = Slot ? Slot->GetEquippedItemByTag(EquipmentTag, EquipSlotIndex) : nullptr;
	Server_UnequipItem(UnitSlotIndex, Item);
}

void ASPPlayerController::SPGive(int32 FromUnitSlotIndex, int32 InventoryIndex, int32 ToUnitSlotIndex)
{
	UUnitSlotComponent* SlotComponent = UUnitSlotComponent::Get(this);
	UUnitSlot* Slot = SlotComponent ? SlotComponent->GetUnitSlotByIndex(FromUnitSlotIndex) : nullptr;
	// 이 기기의 복제본 순서다. 아이템 포인터로 보내므로 고른 아이템 그대로 간다 (SPEquip과 같다)
	const TArray<FInventoryEntry>* Entries = Slot ? &Slot->GetInventoryEntries() : nullptr;
	UItemBase* Item = (Entries && Entries->IsValidIndex(InventoryIndex)) ? (*Entries)[InventoryIndex].Item.Get() : nullptr;
	UE_LOG(LogSP, Display, TEXT("[Item] SPGive 요청 | %d → %d 인벤=%d Item=%s"), FromUnitSlotIndex, ToUnitSlotIndex, InventoryIndex, *GetNameSafe(Item));
	Server_TransferItem(FromUnitSlotIndex, Item, ToUnitSlotIndex);
}

void ASPPlayerController::SPGiveEquipped(int32 FromUnitSlotIndex, const FString& EquipmentName, int32 EquipSlotIndex, int32 ToUnitSlotIndex)
{
	const FGameplayTag EquipmentTag = SPPlayerControllerPrivate::FindEquipmentTagByName(EquipmentName);
	if (EquipmentTag.IsValid() == false)
	{
		return;
	}
	UUnitSlotComponent* SlotComponent = UUnitSlotComponent::Get(this);
	const UUnitSlot* Slot = SlotComponent ? SlotComponent->GetUnitSlotByIndex(FromUnitSlotIndex) : nullptr;
	UItemBase* Item = Slot ? Slot->GetEquippedItemByTag(EquipmentTag, EquipSlotIndex) : nullptr;
	UE_LOG(LogSP, Display, TEXT("[Item] SPGiveEquipped 요청 | %d → %d %s[%d] Item=%s"),
		FromUnitSlotIndex, ToUnitSlotIndex, *EquipmentTag.ToString(), EquipSlotIndex, *GetNameSafe(Item));
	Server_TransferItem(FromUnitSlotIndex, Item, ToUnitSlotIndex);
}

void ASPPlayerController::SPClaimReward(int32 UnitSlotIndex, int32 RevealIndex)
{
	if (const URunProgressComponent* RunProgress = URunProgressComponent::Get(this))
	{
		const int32 RequestRevealIndex = RevealIndex >= 0 ? RevealIndex : RunProgress->GetRewardReveal().RevealIndex;
		Server_ClaimReward(RunProgress->GetStageLoadSerial(), RequestRevealIndex, UnitSlotIndex);
	}
}

void ASPPlayerController::SPReady(int32 bReady)
{
	if (const URunProgressComponent* RunProgress = URunProgressComponent::Get(this))
	{
		Server_SetReady(RunProgress->GetStageLoadSerial(), bReady != 0);
	}
}

void ASPPlayerController::SPSkipPresentation(int32 bSkip)
{
	if (UCombatEventComponent* EventComp = UCombatEventComponent::Get(this))
	{
		EventComp->SetDebugSkipPresentation(bSkip != 0);
		UE_LOG(LogSP, Log, TEXT("[Q] 디버그: 이 기기 연출 건너뛰기 %s"), bSkip != 0 ? TEXT("켬") : TEXT("끔"));
	}
}

void ASPPlayerController::SPPlace(int32 UnitSlotIndex, int32 X, int32 Y, int32 StageSerial)
{
	UUnitSlotComponent* Slots = UUnitSlotComponent::Get(this);
	const UUnitSlot* Slot = Slots ? Slots->GetUnitSlotByIndex(UnitSlotIndex) : nullptr;
	const URunProgressComponent* Run = URunProgressComponent::Get(this);
	if (Run && Slot)
	{
		Server_PlaceUnit(StageSerial == -1 ? Run->GetStageLoadSerial() : StageSerial, Slot->GetCurrentUnit(), FIntPoint(X, Y));
	}
}

void ASPPlayerController::SPVote(int32 ChoiceOrder)
{
	const URunProgressComponent* RunProgress = URunProgressComponent::Get(this);
	if (RunProgress && RunProgress->GetReachableNodes().IsValidIndex(ChoiceOrder))
	{
		Server_VoteNode(RunProgress->GetStageLoadSerial(), RunProgress->GetReachableNodes()[ChoiceOrder].NodeIndex);
	}
}


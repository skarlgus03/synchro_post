#include "Unit/Unit.h"
#include "Skill/CombatIncident.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Unit/UnitDataAsset.h"
#include "Unit/SkillComponent.h"
#include "Unit/StatComponent.h"
#include "Unit/StateComponent.h"
#include "Unit/GridMoveComponent.h"
#include "Framework/CombatEventComponent.h"
#include "Framework/SPGameState.h"
#include "Framework/TurnManager.h"
#include "Framework/GridManager.h"
#include "Grid/GridStateComponent.h"
#include "Types/SPCombatEventStructure.h"
#include "Unit/UnitPresentationBase.h"
#include "Net/UnrealNetwork.h"
#include "Framework/TurnStateComponent.h"
#include "Framework/SynchroPostSettings.h"
#include "Unit/UnitAnimSetDataAsset.h"
#include "Unit/UnitHealthBarComponent.h"
#include "Components/CapsuleComponent.h"
#include "Slot/UnitSlotComponent.h"
#include "Unit/UnitAttachment.h"
#include "AI/UnitAIBrain.h"
#include "SynchroPost.h"
#include "Types/SPGameplayTags.h"




// Sets default values
AUnit::AUnit()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	if (UCharacterMovementComponent* CharacterMoveComp = GetCharacterMovement())
	{
		CharacterMoveComp->GravityScale = 0.0f;
		CharacterMoveComp->bComponentShouldUpdatePhysicsVolume = false;
	}

	bReplicates = true;
	// 서버에서 사망 유닛을 숨기고 충돌을 꺼도 클라가 남은 피격·사망 연출에 쓸 액터를 유지한다.
	bAlwaysRelevant = true;
	SetReplicateMovement(false);

	SkillComponent = CreateDefaultSubobject<USkillComponent>(TEXT("SkillComponent"));
	StatComponent = CreateDefaultSubobject<UStatComponent>(TEXT("StatComponent"));
	StateComponent = CreateDefaultSubobject<UStateComponent>(TEXT("StateComponent"));
	GridMoveComponent = CreateDefaultSubobject<UGridMoveComponent>(TEXT("GridMoveComponent"));

	HealthBarWidgetComponent = CreateDefaultSubobject<UUnitHealthBarComponent>(TEXT("HealthBarWidgetComponent"));
	HealthBarWidgetComponent->SetupAttachment(GetMesh());
	
	if (UCapsuleComponent* CapsuleComp = GetCapsuleComponent())
	{
		CapsuleComp->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);

		if (USkeletalMeshComponent* MeshComp = GetMesh())
		{
			MeshComp->SetRelativeLocation(
				FVector(0.0f, 0.0f, -CapsuleComp->GetScaledCapsuleHalfHeight()));
		}
	}
}

// Called when the game starts or when spawned
void AUnit::BeginPlay()
{
	
	Super::BeginPlay();

	if (CurrentUnitData == nullptr && DefaultUnitData)
	{
		InitializeUnit(DefaultUnitData);
	}

	RefreshHealthBar();

	if (HasAuthority())
	{
		if (UCombatEventComponent* EventComp = GetCombatEventComponent())
		{
			EventComp->S_RegisterStateSyncTarget(this);
		}
	}

	if (StatComponent == nullptr)
	{
		UE_LOG(LogTemp, Error, TEXT("[%s] StatComponent is NULL in BeginPlay!"), *GetName());
		return;
	}

	StatComponent->OnHealthChangedEvent.AddDynamic(this, &AUnit::HandleHealthChanged);

	// BeginPlay 때 GameState는 항상 있다: 클라 BeginPlay는 GameState 복제가 월드를 시작시킨 뒤에만 돈다
	// (AActor::PostNetInit → World->HasBegunPlay, AGameStateBase::OnRep_ReplicatedHasBegunPlay → AWorldSettings::NotifyBeginPlay)
	if (HasAuthority() == false)
	{
		// 클라는 OnRep에서 이동력을 갱신한다. 서버는 방송이 끝난 뒤 TurnManager가 직접 호출한다.
		if (UTurnStateComponent* TurnState = UTurnStateComponent::Get(this))
		{
			TurnState->OnUnitTurnStartEvent.AddDynamic(this, &AUnit::HandleTurnStart);
		}

		TryApplyInitialSync();
	}
}

void AUnit::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UGridStateComponent* GridState = UGridStateComponent::Get(this))
	{
		GridState->OnTileGridUpdatedEvent.RemoveDynamic(this, &AUnit::TryApplyInitialSync);
	}
	Super::EndPlay(EndPlayReason);
}

void AUnit::TryApplyInitialSync()
{
	UGridStateComponent* GridState = UGridStateComponent::Get(this);
	if (GridState == nullptr)
	{
		return;
	}

	// 그리드를 기다리는 동안에도 첫 이벤트가 오면 그때부터는 연출 큐가 화면을 맡는다.
	const UCombatEventComponent* Events = GetCombatEventComponent();
	if (Events == nullptr || Events->HasReceivedCombatEvent())
	{
		GridState->OnTileGridUpdatedEvent.RemoveDynamic(this, &AUnit::TryApplyInitialSync);
		return;
	}

	// 치수와 타일은 따로 복제되므로 갱신 알림만으로 준비 여부를 판단할 수 없다.
	const UGridManager* GridManager = GetWorld()->GetSubsystem<UGridManager>();
	if (GridManager == nullptr || GridManager->IsGridReady() == false)
	{
		GridState->OnTileGridUpdatedEvent.AddUniqueDynamic(this, &AUnit::TryApplyInitialSync);
		return;
	}

	GridState->OnTileGridUpdatedEvent.RemoveDynamic(this, &AUnit::TryApplyInitialSync);
	if (bIsDead || GridState->GetTileGrid().IsValidCoord(GridPosition))
	{
		const FInstancedStruct InitialState = IStateSyncable::Execute_CaptureSyncState(this);
		IStateSyncable::Execute_ApplySyncState(this, InitialState);
	}
}

// Called every frame
void AUnit::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (PresentationBehavior)
	{
		PresentationBehavior->TickPresentation(this, DeltaTime);
	}

	RefreshTickEnabled();
}

// Called to bind functionality to input
void AUnit::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

}

void AUnit::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	// 호스트의 숨김이 클라의 사망 연출보다 앞서지 않도록 표시 시점은 각 기기의 연출과 상태 보정에 맡긴다.
	DisableReplicatedLifetimeProperty(StaticClass(), AActor::StaticClass(), AActor::GetHiddenPropertyName(), OutLifetimeProps);

	DOREPLIFETIME(AUnit, GridPosition);
	DOREPLIFETIME(AUnit, ReplicatedUnitData);
	DOREPLIFETIME(AUnit, Faction);
	DOREPLIFETIME(AUnit, Placement);
	DOREPLIFETIME(AUnit, bIsDead);
}


void AUnit::RefreshTickEnabled()
{
	const bool bNeedsTick = PresentationBehavior && PresentationBehavior->NeedsTick();

	SetActorTickEnabled(bNeedsTick);
}


void AUnit::InitializeUnit(const UUnitDataAsset* UnitData)
{
	
	if (UnitData)
	{
		CurrentUnitData = UnitData;
	}
	else
	{
		CurrentUnitData = DefaultUnitData;
	}

	if (CurrentUnitData == nullptr)
	{
		UE_LOG(LogTemp, Error, TEXT("[%s] CurrentUnitData is NULL in InitializeUnit!"), *GetName());
		return;
	}


	if (HasAuthority())
	{
		ReplicatedUnitData = TSoftObjectPtr<UUnitDataAsset>(FSoftObjectPath(CurrentUnitData.Get()));
	}

	// Skeletal Mesh와 애니메이션 클래스 설정
	if (CurrentUnitData->UnitMesh.IsNull() == false)
	{
		GetMesh()->SetSkeletalMesh(CurrentUnitData->UnitMesh.LoadSynchronous());
		GetMesh()->SetRelativeRotation(CurrentUnitData->MeshRotationOffset);
		if (const UUnitAnimSetDataAsset* AnimSet = CurrentUnitData->AnimSet)
		{
			if (AnimSet->AnimClass.IsNull() == false)
			{
				GetMesh()->SetAnimInstanceClass(AnimSet->AnimClass.LoadSynchronous());
			}
		}
	}
	
	// 부착물 부착하기
	RebuildAttachments();
	
	if (SkillComponent)
	{
		SkillComponent->InitializeSkillComponent(CurrentUnitData);
	}
	if (StatComponent)
	{
		StatComponent->InitializeStats(CurrentUnitData->UnitStatData, 1);
		StatComponent->InitializeGimmickStats(CurrentUnitData);
	}

	TSubclassOf<UUnitPresentationBase> PresentationClassToUse = CurrentUnitData->PresentationClass;
	if (PresentationClassToUse == nullptr)
	{
		if (const USynchroPostSettings* Settings = GetDefault<USynchroPostSettings>())
		{
			PresentationClassToUse = Settings->DefaultPresentationClass;
		}
	}
	if (PresentationClassToUse == nullptr)
	{
		PresentationClassToUse = UUnitPresentationBase::StaticClass();
	}
	PresentationBehavior = NewObject<UUnitPresentationBase>(this, PresentationClassToUse);


	AIBrain = nullptr;
	if (HasAuthority() && CurrentUnitData->AIBrain)
	{
		AIBrain = DuplicateObject<UUnitAIBrain>(CurrentUnitData->AIBrain, this);
	}

	RefreshHealthBar();
}

void AUnit::SnapToTile(const FIntPoint& TileCoord)
{
	SetActorLocation(GetStandLocation(TileCoord));
}

FVector AUnit::GetStandLocation(const FIntPoint& Coord) const
{
	UGridManager* GridManager = GetWorld() ? GetWorld()->GetSubsystem<UGridManager>() : nullptr;
	if (GridManager == nullptr)
	{
		return GetActorLocation();
	}
	FVector Location = GridManager->GetTileWorldLocation(Coord);
	if (const UCapsuleComponent* CapsuleComp = GetCapsuleComponent())
	{
		Location.Z += CapsuleComp->GetScaledCapsuleHalfHeight();
	}
	return Location;
}

APlayerState* AUnit::GetControllingPlayerState() const
{
	const ASPGameState* SPGameState = GetWorld() ? GetWorld()->GetGameState<ASPGameState>() : nullptr;
	const UUnitSlotComponent* SlotComp = SPGameState ? SPGameState->GetUnitSlotComponent() : nullptr;

	return SlotComp ? SlotComp->GetOwnerOfUnit(this) : nullptr;
}

bool AUnit::IsControlledBy(const APlayerState* InPlayerState) const
{
	return InPlayerState != nullptr && GetControllingPlayerState() == InPlayerState;
}

bool AUnit::FindSocketLocation(FName SocketName, FVector& OutLocation) const
{
	if (SocketName.IsNone())
	{
		return false;
	}

	if (UMeshComponent* MeshComp = FindSocketComponent(SocketName))
	{
		OutLocation = MeshComp->GetSocketLocation(SocketName);
		return true;
	}

	UE_LOG(LogSP, Warning, TEXT("[%s] 소켓 '%s'을(를) 부착물·몸 어디서도 못 찾음"), *GetName(), *SocketName.ToString());
	return false;
}

UMeshComponent* AUnit::FindSocketComponent(FName SocketName) const
{
	if (SocketName.IsNone())
	{
		return nullptr;
	}

	for (UMeshComponent* MeshComp : AttachmentComponents)
	{
		if (MeshComp && MeshComp->DoesSocketExist(SocketName))
		{
			return MeshComp;
		}
	}

	USkeletalMeshComponent* BodyMesh = GetMesh();
	if (BodyMesh && BodyMesh->DoesSocketExist(SocketName))
	{
		return BodyMesh;
	}
	return nullptr;
}

void AUnit::S_PlaceForStage(int32 StageSerial, const FIntPoint& Coord)
{
	if (HasAuthority() == false)
	{
		return;
	}
	Placement.StageSerial = StageSerial;
	Placement.Location = GetStandLocation(Coord);
	OnRep_Placement();
}

void AUnit::HandleHealthChanged(int32 NewHealth, const FSPHealthActionData& ActionData)
{
	// 사망/부활 판정은 서버만. 클라는 체력 OnRep의 마지막 값만 받아서
	// 한 행동 안의 50 → 0 → 30(사망 후 부활)을 놓친다. 클라 화면은 서버가 넣은 사망·부활 이벤트로 그린다
	if (HasAuthority() == false)
	{
		return;
	}

	const bool bWasDead = bIsDead;
	bIsDead = (NewHealth <= 0);

	// 상태가 죽음으로 바뀌었거나 회복된 경우
	if (bIsDead && bWasDead == false)
	{
		UE_LOG(LogTemp, Log, TEXT("[%s] has died."), *GetName());
		
		if (UCombatEventComponent* EventComp = GetCombatEventComponent())
		{
			FUnitDeathEntry Entry;
			Entry.Unit = this;
			Entry.Causer = ActionData.Causer;
			Entry.DeathCoordinate = GetGridPosition();

			EventComp->PushDeathReaction(Entry);
		}
		OnUnitDiedEvent.Broadcast(this);
	}
	else if (bIsDead == false && bWasDead)
	{
		

		if (UCombatEventComponent* EventComp = GetCombatEventComponent())
		{
			FCombatEvent Event;
			Event.Source = this;

			FUnitRevivedPayload RevivedPayload;
			RevivedPayload.Causer = ActionData.Causer;
			
			// 만약 살릴위치가 다른곳이라면 이쪽 코드 수정해줘야한다.
			// 일단 그냥 죽은 유닛 위치를 넣었다.
			RevivedPayload.RevivalCoordinate = GetGridPosition();
			Event.Payload = FInstancedStruct::Make(RevivedPayload);

			EventComp->PushReactionEvent(Event);
		}
		OnUnitRevivedEvent.Broadcast(this);
	}
}

void AUnit::HandleTurnStart(AUnit* Unit)
{
	if (Unit != this)
	{
		return;
	}

	{
		UCombatEventComponent* EventComp = HasAuthority() ? GetCombatEventComponent() : nullptr;
		FCombatActionScope ActionScope(EventComp);
		const FCombatSettleLock SettleLock(EventComp);
		if (GridMoveComponent)
		{
			GridMoveComponent->RefillMovePoint();
		}
		if (SkillComponent)
		{
			SkillComponent->HandleUnitTurnStart(this);
		}
		if (StateComponent)
		{
			StateComponent->HandleUnitTurnStart(this);
		}
		S_ReportTurnIncident(ECombatIncidentType::TurnStart);
	}

	if (HasAuthority() && AIBrain && IsDead() == false && GetControllingPlayerState() == nullptr)
	{
		const UTurnStateComponent* TurnState = UTurnStateComponent::Get(this);
		if (TurnState && TurnState->GetCurrentUnit() == this)
		{
			AIBrain->BeginTurn();
		}
	}
}

void AUnit::HandleTurnEnd(AUnit* Unit)
{
	if (Unit != this)
	{
		return;
	}

	UCombatEventComponent* EventComp = HasAuthority() ? GetCombatEventComponent() : nullptr;
	{
		// 구간이 닫힐 때 턴 끝의 반응을 다 실행한다. 이번 턴에 끝나는 상태도 그때까지는 걸려 있다
		FCombatActionScope TurnEndScope(EventComp);
		const FCombatSettleLock SettleLock(EventComp);
		if (SkillComponent)
		{
			SkillComponent->HandleUnitTurnEnd(this);
		}
		if (StateComponent)
		{
			StateComponent->HandleUnitTurnEnd(this);
		}
		S_ReportTurnIncident(ECombatIncidentType::TurnEnd);
	}

	// 턴 끝에 쓰러졌으면 줄일 것이 없다. 줄이면 사망 뒤에 만료 이벤트가 나가고 다른 유닛이 거기에 반응한다
	if (StateComponent && HasAuthority() && IsDead() == false)
	{
		FCombatActionScope ExpirationScope(EventComp);
		const FCombatSettleLock SettleLock(EventComp);
		StateComponent->S_ReduceDurationByOneTurn();
	}
}

void AUnit::S_ReportTurnIncident(ECombatIncidentType Type)
{
	// 턴 효과로 이미 쓰러졌으면 그 유닛의 턴에 반응할 것이 없다
	UCombatEventComponent* EventComp = GetCombatEventComponent();
	if (HasAuthority() == false || EventComp == nullptr || IsDead())
	{
		return;
	}
	FCombatIncident Incident;
	Incident.Type = Type;
	Incident.Victim = this;
	Incident.VictimCoordinate = GetGridPosition();
	EventComp->S_ReportIncident(Incident);
}

FSPHealthActionData AUnit::ApplyHealthChange_Implementation(const FSPHealthActionData& ActionData)
{
	if (StatComponent == nullptr || bIsDead)
	{
		return FSPHealthActionData();
	}

	return StatComponent->ApplyHealthChange(ActionData);
}

void AUnit::ApplyVisualDamage_Implementation(int32 DisplayAmount, int32 NewTargetHealth, bool bIsCritical, const FGameplayTagContainer& TypeTags)
{
	if (HealthBarWidgetComponent)
	{
		HealthBarWidgetComponent->NotifyHealthPresented(DisplayAmount, NewTargetHealth, bIsCritical, TypeTags);
	}
}

int32 AUnit::GetCurrentHealth_Implementation() const
{
	if (StatComponent)
	{
		return StatComponent->GetCurrentHealth();
	}
	return 0;
}



void AUnit::OnRep_GridPosition(FIntPoint OldGridPosition)
{
	UE_LOG(LogSP, Warning, TEXT("[NET] OnRep_GridPosition %s: %s → %s"),
		*GetName(), *OldGridPosition.ToString(), *GridPosition.ToString());
}

void AUnit::OnRep_UnitData()
{
	if (ReplicatedUnitData.IsNull() == false)
	{
		InitializeUnit(ReplicatedUnitData.LoadSynchronous());
		
	}
}

void AUnit::OnRep_Faction()
{
	OnFactionChangedEvent.Broadcast(this);
}

void AUnit::PresentDeath()
{
	
	if (PresentationBehavior)
	{
		PresentationBehavior->PresentDeath(this);
	}
	else
	{
		NotifyMyPresentationFinished(PresentationSerial);
	}
}

void AUnit::PresentRevive()
{
	if (PresentationBehavior)
	{
		PresentationBehavior->PresentRevive(this);
	}
	else
	{
		NotifyMyPresentationFinished(PresentationSerial);
	}
}

void AUnit::PresentHit()
{
	if (PresentationBehavior)
	{
		PresentationBehavior->PresentHit(this);
	}
}

void AUnit::PresentMoveSegment(const TArray<FIntPoint>& Waypoints)
{
	if (PresentationBehavior)
	{
		// 화면 위치가 출발 칸과 크게 다르면(늦은 참가, 연출 어긋남) 먼저 출발 칸으로 스냅한다.
		// 안 하면 틀린 위치에서 출발 칸까지 대각선으로 미끄러진다. 출발 칸은 이벤트가 든 정답이다
		if (Waypoints.Num() > 0)
		{
			const UGridManager* GridManager = GetWorld() ? GetWorld()->GetSubsystem<UGridManager>() : nullptr;
			const float SnapThreshold = GridManager ? GridManager->GetTileSize() * 0.5f : 50.f;
			if (FVector::Dist2D(GetActorLocation(), GetStandLocation(Waypoints[0])) > SnapThreshold)
			{
				UE_LOG(LogSP, Warning, TEXT("[Sync] %s 이동 출발 칸 %s 로 스냅 (화면 위치가 어긋나 있었음)"), *GetName(), *Waypoints[0].ToString());
				SnapToTile(Waypoints[0]);
			}
		}

		UE_LOG(LogSP, Verbose, TEXT("[%s] PresentMoveSegment: %s → %s"), *GetName(), *Waypoints[0].ToString(), *Waypoints.Last().ToString());
		PresentationBehavior->PresentMoveSegment(this, Waypoints);
		RefreshTickEnabled();
	}
	else
	{
		NotifyMyPresentationFinished(PresentationSerial);
	}
}

void AUnit::FinalizeDeath()
{
	if (PresentationBehavior)
	{
		PresentationBehavior->FinalizeDeath(this);
	}
}

void AUnit::FinalizeRevive()
{
	if (PresentationBehavior)
	{
		PresentationBehavior->FinalizeRevive(this);
	}
}

void AUnit::FinalizeMoveSegment(const TArray<FIntPoint>& Waypoints)
{
	if (PresentationBehavior)
	{
		PresentationBehavior->FinalizeMoveSegment(this, Waypoints);
		RefreshTickEnabled();
	}
}

FInstancedStruct AUnit::CaptureSyncState_Implementation() const
{
	FUnitSyncState State;
	State.Coordinate = GridPosition;
	State.Health = StatComponent ? StatComponent->GetCurrentHealth() : 0;
	State.bDead = bIsDead;
	return FInstancedStruct::Make(State);
}

bool AUnit::ApplySyncState_Implementation(const FInstancedStruct& SyncState)
{
	const FUnitSyncState* StatePtr = SyncState.GetPtr<FUnitSyncState>();
	if (StatePtr == nullptr)
	{
		UE_LOG(LogSP, Warning, TEXT("[Sync] %s: FUnitSyncState가 아닌 상태를 받음"), *GetName());
		return false;
	}
	const FUnitSyncState& State = *StatePtr;
	TArray<FString> Fixed;

	if (IsHidden() != State.bDead)
	{
		SetActorHiddenInGame(State.bDead);
		SetActorEnableCollision(State.bDead == false);
		Fixed.Add(State.bDead ? TEXT("숨김") : TEXT("보이기"));
	}

	if (State.bDead == false)
	{
		// 서는 위치와 수평 거리로 비교 (높이는 지형에 따라 다를 수 있음)
		if (FVector::Dist2D(GetActorLocation(), GetStandLocation(State.Coordinate)) > 1.f)
		{
			// 이동 연출이 남아 있으면 멈추고 스냅 (칸 하나짜리 경로 → 방향은 그대로)
			FinalizeMoveSegment({ State.Coordinate });
			Fixed.Add(FString::Printf(TEXT("위치 %s"), *State.Coordinate.ToString()));
		}

		const int32 Shown = HealthBarWidgetComponent ? HealthBarWidgetComponent->GetPresentedHealth() : INDEX_NONE;
		if (Shown != INDEX_NONE && Shown != State.Health)
		{
			HealthBarWidgetComponent->SetPresentedHealth(State.Health);
			Fixed.Add(FString::Printf(TEXT("체력 %d→%d"), Shown, State.Health));
		}
	}

	if (Fixed.Num() > 0)
	{
		UE_LOG(LogSP, Warning, TEXT("[Sync] %s 보정: %s"), *GetName(), *FString::Join(Fixed, TEXT(", ")));
		return true;
	}
	return false;
}

void AUnit::PresentFace(const FIntPoint& From, const FIntPoint& Toward)
{
	if (PresentationBehavior)
	{
		PresentationBehavior->PresentFace(this, From, Toward);
		RefreshTickEnabled();
	}
}

void AUnit::NotifyMyPresentationFinished(int32 Serial)
{
	if (UCombatEventComponent* EventComp = GetCombatEventComponent())
	{
		EventComp->NotifyPresentationFinished(Serial);
	}
}

void AUnit::SetGridPosition(const FIntPoint& NewPosition)
{
	UE_LOG(LogSP, Warning, TEXT("[NET] SetGridPosition %s (Auth=%d): %s → %s"),
		*GetName(), HasAuthority() ? 1 : 0,
		*GridPosition.ToString(), *NewPosition.ToString());

	GridPosition = NewPosition;
}

void AUnit::SetFaction(EFaction NewFaction)
{
	if (Faction != NewFaction)
	{
		Faction = NewFaction;
		OnFactionChangedEvent.Broadcast(this);
	}
}

int32 AUnit::GetSpeed() const
{
	if (StatComponent)
	{
		return StatComponent->GetStat(SPTags::Stat::Combat::Primary::Speed);
	}
	return 0;
}

FGameplayTagContainer AUnit::GetStateTags() const
{
	return StateComponent ? StateComponent->GetStateTags() : FGameplayTagContainer();
}

const UUnitAnimSetDataAsset* AUnit::GetAnimSet() const
{
	return CurrentUnitData ? CurrentUnitData->AnimSet.Get() : nullptr;
}

UCombatEventComponent* AUnit::GetCombatEventComponent() const
{
	if (ASPGameState* GameState = GetWorld()->GetGameState<ASPGameState>())
	{
		return GameState->GetCombatEventComponent();
	}

	return nullptr;
}

void AUnit::SetHovered(bool bHovered)
{
	if (bIsHovered == bHovered)
	{
		return;
	}
	bIsHovered = bHovered;
	if (HealthBarWidgetComponent)
	{
		HealthBarWidgetComponent->SetHovered(bHovered);
	}
	
}

void AUnit::SetSelected(bool bSelected)
{
	if (bIsSelected == bSelected)
	{
		return;
	}
	bIsSelected = bSelected;
	if (HealthBarWidgetComponent)
	{
		HealthBarWidgetComponent->SetSelected(bSelected);
	}
}

void AUnit::RebuildAttachments()
{
	for (UMeshComponent* AttachmentComp : AttachmentComponents)
	{
		if (AttachmentComp)
		{
			AttachmentComp->DestroyComponent();
		}
	}
	AttachmentComponents.Empty();

	for (UUnitAttachment* Attachment : CurrentUnitData->Attachments)
	{
		if (Attachment)
		{
			UMeshComponent* NewAttachmentComp = Attachment->CreateAttachedComponent(this);
			if (NewAttachmentComp)
			{
				AttachmentComponents.Add(NewAttachmentComp);
			}
		}
		else
		{
			UE_LOG(LogSP, Warning, TEXT("[Attachment] 유닛 데이터에 NULL Attachment이 있습니다. %s"), *GetName());
		}
	}
}

void AUnit::RefreshHealthBar()
{
	if(HealthBarWidgetComponent == nullptr)
	{
		return;
	}

	if (CurrentUnitData == nullptr)
	{
		HealthBarWidgetComponent->SetVisibility(false);
		return;
	}

	const int32 Health = StatComponent ? StatComponent->GetCurrentHealth() : 0;
	const int32 MaxHealth = StatComponent ? StatComponent->GetStat(SPTags::Stat::Combat::Primary::MaxHealth) : 0;

	HealthBarWidgetComponent->Refresh(CurrentUnitData->GetHealthBarSettings(), GetMesh(), Health, MaxHealth);
}

void AUnit::OnRep_Placement()
{
	SetActorLocation(Placement.Location);
}

bool AUnit::IsPresentingMove() const
{
	return PresentationBehavior && PresentationBehavior->IsPresentingMove();
}

float AUnit::GetPresentationMoveSpeed() const
{
	if (PresentationBehavior)
	{
		return PresentationBehavior->GetPresentationMoveSpeed();
	}
	return 0.0f;
}

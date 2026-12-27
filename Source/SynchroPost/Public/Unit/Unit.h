#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "Types/SPGameplayTags.h"
#include "Types/SynchroPostTypes.h"
#include "Types/SPSkillStructure.h"
#include "Interfaces/Damageable.h"
#include "Interfaces/Selectable.h"
#include "Interfaces/StateSyncable.h"
#include "Unit.generated.h"

class UUnitDataAsset;
class UUnitSlot;
class USkillComponent;
class UStatComponent;
class UStateComponent;
class UGridMoveComponent;
class UCombatEventComponent;
class UUnitPresentationBase;
class UUnitHealthBarWidget;
class UUnitAnimSetDataAsset;
class UUnitHealthBarComponent;
class UMeshComponent;
class UUnitAIBrain;
enum class ECombatIncidentType : uint8;


DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnUnitDied, AUnit*, DeadUnit);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnUnitRevived, AUnit*, RevivedUnit);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnFactionChanged, AUnit*, Unit);

// 스테이지 시작 배치. 평소 이동이 아니라 "스테이지가 바뀌어서 다른 자리에 선다"를 복제한다
USTRUCT()
struct FUnitPlacementState
{
	GENERATED_BODY()

	// 어느 스테이지의 배치인가. 칸과 위치가 이전 스테이지와 같아도 번호가 달라서 OnRep이 불린다
	UPROPERTY()
	int32 StageSerial = 0;

	// 서버가 계산한 서 있을 위치 (클라에 새 그리드가 아직 없어도 맞는 자리에 놓이게)
	UPROPERTY()
	FVector Location = FVector::ZeroVector;
};

UCLASS()
class SYNCHROPOST_API AUnit : public ACharacter, public IDamageable, public ISelectable, public IStateSyncable
{
	GENERATED_BODY()

	// ========================================== EVENTS ==========================================
public:
	FOnUnitDied OnUnitDiedEvent;

	FOnUnitRevived OnUnitRevivedEvent;

	UPROPERTY(BlueprintAssignable, Category = "Unit")
	FOnFactionChanged OnFactionChangedEvent;

	// ========================================= FUNCTIONS ========================================
public:
	// Sets default values for this character's properties
	AUnit();

	// Called every frame
	virtual void Tick(float DeltaTime) override;

	// Called to bind functionality to input
	virtual void SetupPlayerInputComponent(class UInputComponent* PlayerInputComponent) override;

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// 틱이 필요한 이유를 모아 틱을 켜고 끔
	void RefreshTickEnabled();

	UFUNCTION(BlueprintPure, Category = "Unit|Presentation")
	bool IsPresentingMove() const;

	UFUNCTION(BlueprintPure, Category = "Unit|Presentation")
	float GetPresentationMoveSpeed() const;

	bool IsDead() const { return bIsDead; }

	UFUNCTION(BlueprintCallable)
	void InitializeUnit(const UUnitDataAsset* UnitData);

	// 액터를 이 타일 위에 세운다. 순수 배치 함수
	UFUNCTION(BlueprintCallable, Category = "Unit")
	void SnapToTile(const FIntPoint& TileCoord);

	/* 이 유닛이 해당 타일에 서 있을 때의 액터 위치
	*  캡슐 중심이 액터 원점이므로 타일 바닥 + CapsuleHalfHeight 임
	*  이동 보간의 목표 위치도 이것을 써야함.
	*/
	UFUNCTION(BlueprintCallable, Category = "Unit")
	FVector GetStandLocation(const FIntPoint& Coord) const;

	// 이 유닛을 조종하는 플레이어를 파티 슬롯 배정에서 찾는다.
	UFUNCTION(BlueprintCallable, Category = "Unit")
	APlayerState* GetControllingPlayerState() const;

	UFUNCTION(BlueprintCallable, Category = "Unit")
	bool IsControlledBy(const APlayerState* InPlayerState) const; 

	bool FindSocketLocation(FName SocketName, FVector& OutLocation) const;

	// 소켓을 가진 컴포넌트를 찾음. (부착물 먼저, 없으면 스켈레탈 메시에 있는 소켓) 없으면 nullptr
	UMeshComponent* FindSocketComponent(FName SocketName) const;

	// 서버 전용. 스테이지 시작 시 배치: 화면 위치를 복제 상태로 (논리 위치는 GridManager::SetUnitAt()이 따로)
	void S_PlaceForStage(int32 StageSerial, const FIntPoint& Coord);

	// == Handle Functions ==

	UFUNCTION()
	void HandleHealthChanged(int32 NewHealth, const FSPHealthActionData& ActionData);

	UFUNCTION()
	void HandleTurnStart(AUnit* Unit);

	UFUNCTION()
	void HandleTurnEnd(AUnit* Unit);

	UFUNCTION()
	void OnRep_GridPosition(FIntPoint OldGridPosition);

	UFUNCTION()
	void OnRep_UnitData();

	UFUNCTION()
	void OnRep_Faction();

	// == Presentation ==

	UFUNCTION(BlueprintCallable, Category = "Unit")
	void PresentDeath();

	UFUNCTION(BlueprintCallable, Category = "Unit")
	void PresentRevive();

	UFUNCTION(BlueprintCallable, Category = "Unit")
	void PresentHit();

	UFUNCTION(BlueprintCallable, Category = "Unit")
	void PresentMoveSegment(const TArray<FIntPoint>& Waypoints);

	UFUNCTION(BlueprintCallable, Category = "Unit")
	void PresentFace(const FIntPoint& From, const FIntPoint& Toward);

	// 타임아웃으로 잘린 연출을 끝난 모습으로 즉시 맞춘다 (큐의 Finalize가 부른다)
	void FinalizeDeath();
	void FinalizeRevive();
	void FinalizeMoveSegment(const TArray<FIntPoint>& Waypoints);

	// 연출이 끝났음을 큐에 알린다. Serial = 그 연출을 시작할 때의 GetPresentationSerial() 값
	UFUNCTION(BlueprintCallable, Category = "Unit")
	void NotifyMyPresentationFinished(int32 Serial);

	// 큐가 이 유닛에게 연출(사망·부활·이동)을 맡기기 직전에 번호를 넣는다.
	// 연출 쪽은 시작할 때 이 값을 붙잡아 두고, 끝날 때 그 값으로 알린다 (끝날 때 다시 읽으면 다음 연출의 번호일 수 있다)
	void SetPresentationSerial(int32 Serial) { PresentationSerial = Serial; }

	UFUNCTION(BlueprintPure, Category = "Unit|Presentation")
	int32 GetPresentationSerial() const { return PresentationSerial; }

	// == Getter / Setter ==

	void SetCurrentSlot(UUnitSlot* NewSlot) { CurrentSlot = NewSlot; }
	void SetGridPosition(const FIntPoint& NewPosition);
	void SetFaction(EFaction NewFaction);

	UUnitSlot* GetCurrentSlot() const { return CurrentSlot; }
	// 클라에서는 ReplicatedUnitData가 도착해 InitializeUnit이 돌기 전까지 nullptr
	const UUnitDataAsset* GetUnitData() const { return CurrentUnitData; }
	EFaction GetFaction() const { return Faction; }
	FIntPoint GetGridPosition() const { return GridPosition; }
	int32 GetSpeed() const;
	UStatComponent* GetStatComponent() const { return StatComponent; }
	USkillComponent* GetSkillComponent() const { return SkillComponent; }
	UStateComponent* GetStateComponent() const { return StateComponent; }
	UGridMoveComponent* GetGridMoveComponent() const { return GridMoveComponent; }
	FGameplayTagContainer GetStateTags() const;
	const UUnitAnimSetDataAsset* GetAnimSet() const;

	UFUNCTION(BlueprintCallable, Category = "Unit")
	UCombatEventComponent* GetCombatEventComponent() const;

	UFUNCTION(BlueprintCallable, Category = "Unit|UI")
	bool IsHovered() const { return bIsHovered; }

	UFUNCTION(BlueprintCallable, Category = "Unit|UI")
	bool IsSelected() const { return bIsSelected; }

protected:
	// Called when the game starts or when spawned
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	// 부착물 컴포넌트들을 재구성한다. (DA 변경 시 호출)
	void RebuildAttachments();

	// 체력바를 갱신한다. (DA 변경 시 호출)
	void RefreshHealthBar();

	void S_ReportTurnIncident(ECombatIncidentType Type);

	UFUNCTION()
	void TryApplyInitialSync();

	UFUNCTION()
	void OnRep_Placement();

	// ========================================= INTERFACE ========================================
public:
	// Damageable 인터페이스 구현

	// 유닛의 체력 변화를 적용한다. 체력 변화량을 반환한다. (음수면 피해, 양수면 회복)
	FSPHealthActionData ApplyHealthChange_Implementation(const FSPHealthActionData& ActionData) override;

	// 유닛의 체력 변화를 시각적으로 표현한다. (UI, 이펙트 등)
	void ApplyVisualDamage_Implementation(int32 DisplayAmount, int32 NewTargetHealth, bool bIsCritical, const FGameplayTagContainer& TypeTags) override;

	// 유닛의 현재 체력을 반환한다.
	int32 GetCurrentHealth_Implementation() const override;

	// ISelectable — 마우스 호버 / 선택 상태 (컨트롤러가 호출)

	virtual void SetHovered(bool bHovered) override;
	virtual void SetSelected(bool bSelected) override;

	// IStateSyncable: FUnitSyncState (칸 = GridPosition, 체력 = CurrentHealth, bDead = bIsDead)
	virtual FInstancedStruct CaptureSyncState_Implementation() const override;
	virtual bool ApplySyncState_Implementation(const FInstancedStruct& State) override;

	// ======================================== PROPERTIES ========================================
public:
	// 게임 도중에 실시간으로 바뀔 수 있는 DA 프로퍼티
	UPROPERTY(BlueprintReadOnly, Category = "Unit Data")
	TObjectPtr<const UUnitDataAsset> CurrentUnitData;

protected:
	// 에디터에서 기본적으로 사용할 DA를 지정할 수 있는 프로퍼티
	UPROPERTY(EditAnywhere, Category = "Unit Data")
	TObjectPtr<UUnitDataAsset> DefaultUnitData;

	UPROPERTY(BlueprintReadOnly)
	TObjectPtr<UUnitSlot> CurrentSlot;

	// == 컴포넌트들 ==

	UPROPERTY(BlueprintReadOnly)
	TObjectPtr<USkillComponent> SkillComponent;

	UPROPERTY(BlueprintReadOnly)
	TObjectPtr<UStatComponent> StatComponent;

	UPROPERTY(BlueprintReadOnly)
	TObjectPtr<UStateComponent> StateComponent;

	UPROPERTY(BlueprintReadOnly)
	TObjectPtr<UGridMoveComponent> GridMoveComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "UI")
	TObjectPtr<UUnitHealthBarComponent> HealthBarWidgetComponent;

	UPROPERTY(ReplicatedUsing = OnRep_Faction, EditAnywhere, BlueprintReadOnly, Category = "Unit")
	EFaction Faction = EFaction::Neutral;

	// 판정은 서버만 (HandleHealthChanged). 클라는 복제값을 받는다
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Unit")
	bool bIsDead = false;

	// Current grid position of the unit on the map
	UPROPERTY(ReplicatedUsing = OnRep_GridPosition, EditAnywhere, Category = "Unit State|Grid")
	FIntPoint GridPosition;

	UPROPERTY(ReplicatedUsing = OnRep_UnitData)
	TSoftObjectPtr<UUnitDataAsset> ReplicatedUnitData;

	UPROPERTY()
	TObjectPtr<UUnitPresentationBase> PresentationBehavior;

	UPROPERTY()
	TObjectPtr<UUnitAIBrain> AIBrain;

	UPROPERTY()
	TArray<TObjectPtr<UMeshComponent>> AttachmentComponents;

private:
	bool bIsHovered = false;
	bool bIsSelected = false;

	UPROPERTY(ReplicatedUsing = OnRep_Placement)
	FUnitPlacementState Placement;

	// 이 유닛에게 마지막으로 맡겨진 연출의 이벤트 번호 (로컬, 복제 안 함)
	int32 PresentationSerial = 0;
};

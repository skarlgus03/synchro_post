#include "Grid/GridObstacle.h"
#include "Grid/ObstacleDataAsset.h"
#include "Framework/GridManager.h"
#include "Components/StaticMeshComponent.h"
#include "Types/SPGameplayTags.h"
#include "Net/UnrealNetwork.h"
#include "SynchroPost.h"
#include "Math/DamageMath.h"
#include "Math/StatMath.h"
#include "Unit/UnitHealthBarComponent.h"
#include "Framework/CombatEventComponent.h"

AGridObstacle::AGridObstacle()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	MeshComponent = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("MeshComponent"));
	MeshComponent->SetupAttachment(Root);

	// 메시에 붙인다 — 높이가 메시 기준이고 배치 스케일을 따라간다 (유닛과 같은 방식)
	HealthBarWidgetComponent = CreateDefaultSubobject<UUnitHealthBarComponent>(TEXT("HealthBarWidgetComponent"));
	HealthBarWidgetComponent->SetupAttachment(MeshComponent);
}

void AGridObstacle::BeginPlay()
{
	Super::BeginPlay();
	
	RefreshHealthBar();

	if (HasAuthority())
	{
		if (UCombatEventComponent* EventComp = UCombatEventComponent::Get(this))
		{
			EventComp->S_RegisterStateSyncTarget(this);
		}
	}
}

FInstancedStruct AGridObstacle::CaptureSyncState_Implementation() const
{
	FObstacleSyncState State;
	State.Health = CurrentHealth;
	State.bDestroyed = bIsDestroyed;
	return FInstancedStruct::Make(State);
}

bool AGridObstacle::ApplySyncState_Implementation(const FInstancedStruct& SyncState)
{
	const FObstacleSyncState* StatePtr = SyncState.GetPtr<FObstacleSyncState>();
	if (StatePtr == nullptr)
	{
		UE_LOG(LogSP, Warning, TEXT("[Sync] %s: FObstacleSyncState가 아닌 상태를 받음"), *GetName());
		return false;
	}
	const FObstacleSyncState& State = *StatePtr;
	TArray<FString> Fixed;

	if (IsHidden() != State.bDestroyed)
	{
		SetActorHiddenInGame(State.bDestroyed);
		SetActorEnableCollision(State.bDestroyed == false);
		Fixed.Add(State.bDestroyed ? TEXT("숨김") : TEXT("보이기"));
	}

	if (State.bDestroyed == false && HealthBarWidgetComponent)
	{
		const int32 Shown = HealthBarWidgetComponent->GetPresentedHealth();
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

void AGridObstacle::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AGridObstacle, CurrentHealth);
	DOREPLIFETIME(AGridObstacle, SpawnInfo);
	DOREPLIFETIME(AGridObstacle, bIsDestroyed);
}

void AGridObstacle::InitializeObstacle(const FObstacleSpawnInfo& Info)
{
	if (Info.ObstacleData == nullptr)
	{
		UE_LOG(LogTemp, Error, TEXT("[%s] ObstacleData is NULL in InitializeObstacle!"), *GetName());
		return;
	}

	SpawnInfo = Info;
	if (HasAuthority())
	{
		CurrentHealth = Info.ObstacleData->MaxHealth;
		ResistanceByTag = Info.ObstacleData->Resistances;
	}
	
	ApplyVisuals();
}

FSPHealthActionData  AGridObstacle::ApplyHealthChange_Implementation(const FSPHealthActionData& ActionData)
{
	if (HasAuthority() == false || bIsDestroyed)
	{
		return FSPHealthActionData();
	}

	FSPHealthActionData Result = ActionData;
	const bool bIsHeal = Result.ActionTypeTags.HasTag(SPTags::Action::Heal);

	// 피해면 조각마다 저항 적용 (장애물은 방어력 개념 없음)
	if (bIsHeal)
	{
		Result.SyncTotalsFromParts();
	}
	else
	{
		// 장애물은 방어력 없음(1배). 저항은 DA 맵 — 약점(음수)도 허용
		DamageMath::ResolveDamage(Result,
			[](const FGameplayTagContainer&, const FPenetrationData&) { return 1.f; },
			[this](const FGameplayTagContainer& PartTags)
			{
				float Multiplier = 1.f;
				for (const TPair<FGameplayTag, int32>& Pair : ResistanceByTag)
				{
					if (PartTags.HasTag(Pair.Key))
					{
						Multiplier *= StatMath::ResistanceToMultiplier(Pair.Value);
					}
				}
				return Multiplier;
			});
	}

	CurrentHealth = FMath::Clamp(CurrentHealth + (bIsHeal ? Result.Amount : -Result.Amount), 0, MaxHealth);

	if (CurrentHealth <= 0 && bIsDestroyed == false)
	{
		bIsDestroyed = true;
		if (UGridManager* GridManager = GetWorld()->GetSubsystem<UGridManager>())
		{
			GridManager->ClearOccupantAt(GetGridPosition());
		}
	}

	return Result;
}

int32 AGridObstacle::GetCurrentHealth_Implementation() const
{
	return CurrentHealth;
}

void AGridObstacle::ApplyVisualDamage_Implementation(int32 DisplayAmount, int32 NewTargetHealth, bool bIsCritical, const FGameplayTagContainer& TypeTags)
{
	if (HealthBarWidgetComponent)
	{
		HealthBarWidgetComponent->NotifyHealthPresented(DisplayAmount, NewTargetHealth, bIsCritical, TypeTags);
	}

	if (NewTargetHealth <= 0)
	{
		// 기본 파괴 연출: 액터째 숨김 + 충돌 제거. 메시만 숨기면 피격 유지 타이머가 끝날 때
		// 체력바가 WhenDamaged 규칙으로 다시 켜진다. 특수 연출은 서브클래스에서 오버라이드
		SetActorHiddenInGame(true);
		SetActorEnableCollision(false);
	}
}

void AGridObstacle::SetHovered(bool bHovered)
{
	if (HealthBarWidgetComponent)
	{
		HealthBarWidgetComponent->SetHovered(bHovered);
	}
}

void AGridObstacle::SetSelected(bool bSelected)
{
	if (HealthBarWidgetComponent)
	{
		HealthBarWidgetComponent->SetSelected(bSelected);
	}
}

void AGridObstacle::OnRep_SpawnInfo()
{
	ApplyVisuals();
}


void AGridObstacle::ApplyVisuals()
{
	const UObstacleDataAsset* Data = SpawnInfo.ObstacleData;
	if (Data == nullptr)
	{
		UE_LOG(LogSP, Error, TEXT("[%s] ApplyVisuals : ObstacleData is NULL!"), *GetName());
		return;
	}

	MaxHealth = Data->MaxHealth;

	if (MeshComponent)
	{
		MeshComponent->SetStaticMesh(Data->ObstacleMesh.LoadSynchronous());

		const FTransform Placement(SpawnInfo.Rotation, FVector::ZeroVector, SpawnInfo.Scale);
		MeshComponent->SetRelativeTransform(Data->MeshRelativeTransform * Placement);
	}

	RefreshHealthBar();
}

void AGridObstacle::RefreshHealthBar()
{
	const UObstacleDataAsset* Data = SpawnInfo.ObstacleData;
	if (Data == nullptr || HealthBarWidgetComponent == nullptr)
	{
		return;
	}

	HealthBarWidgetComponent->Refresh(Data->HealthBar, MeshComponent, CurrentHealth, MaxHealth);
}
#include "Unit/UnitPresentation.h"
#include "Unit/Unit.h"
#include "Unit/UnitAnimSetDataAsset.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h" 
#include "Framework/GridManager.h"
#include "Framework/CombatEventComponent.h"
#include "Math/GridMath.h"
#include "Math/GridPath.h"

#include "DrawDebugHelpers.h"
#include "HAL/IConsoleManager.h"

static TAutoConsoleVariable<int32> CVarDebugMovePath(
	TEXT("sp.MovePath.Debug"),
	0,
	TEXT("이동 경로 시각화. 0: 끔 / 1: 원래 경로(빨강) + 실제 경로(초록) / 2: + 경로 칸(노랑), 실 당기기(파랑)"),
	ECVF_Cheat);


UAnimInstance* UUnitPresentation::PlayMontageOn(AUnit* Owner, UAnimMontage* Montage) const
{
	if (Owner == nullptr || Montage == nullptr)
	{
		return nullptr;
	}

	USkeletalMeshComponent* MeshComp = Owner->GetMesh();
	UAnimInstance* AnimInst = MeshComp ? MeshComp->GetAnimInstance() : nullptr;
	if (AnimInst == nullptr)
	{
		return nullptr;
	}

	return (AnimInst->Montage_Play(Montage) > 0.f) ? AnimInst : nullptr;
}

void UUnitPresentation::PlayAndNotifyWhenDone(AUnit* Owner, UAnimMontage* Montage)
{
	if (Owner == nullptr)
	{
		return;
	}   // 통보할 대상 자체가 없음

	const int32 Serial = Owner->GetPresentationSerial();
	UAnimInstance* AnimInst = PlayMontageOn(Owner, Montage);

	// 몽타주가 없거나 재생 실패 - 큐를 멈추지 말고 즉시 넘긴다
	if (AnimInst == nullptr)
	{
		Owner->NotifyMyPresentationFinished(Serial);
		return;
	}

	FOnMontageEnded EndDelegate;
	EndDelegate.BindUObject(this, &UUnitPresentation::HandleMontageEnded, TWeakObjectPtr<AUnit>(Owner), Serial);
	AnimInst->Montage_SetEndDelegate(EndDelegate, Montage);
}

void UUnitPresentation::HandleMontageEnded(UAnimMontage* /*Montage*/, bool /*bInterrupted*/, TWeakObjectPtr<AUnit> Owner, int32 Serial)
{
	// 중단되어도 큐에 알린다. 여기서 멈추면 게임이 정지한다. 지난 연출의 번호면 큐가 무시한다
	if (AUnit* Unit = Owner.Get())
	{
		Unit->NotifyMyPresentationFinished(Serial);
	}
}

void UUnitPresentation::TickFace(AUnit* Owner, float DeltaTime)
{
	const FRotator NewRotation = FMath::RInterpTo(Owner->GetActorRotation(), FaceTargetRotation, DeltaTime, RotationInterpSpeed);
	Owner->SetActorRotation(NewRotation);

	if (NewRotation.Equals(FaceTargetRotation, 1.f))
	{
		Owner->SetActorRotation(FaceTargetRotation);
		bIsFacing = false;
	}
}

void UUnitPresentation::FinishDeath(TWeakObjectPtr<AUnit> WeakOwner, int32 Serial)
{
	AUnit* Owner = WeakOwner.Get();
	if (Owner == nullptr)
	{
		return;
	}


	// 시체를 치움. 부활이 있으므로 객체를 파괴하지 않고, 숨기기만 함.
	Owner->SetActorHiddenInGame(true);
	Owner->SetActorEnableCollision(false);

	Owner->NotifyMyPresentationFinished(Serial);
}


void UUnitPresentation::FinalizeDeath(AUnit* Owner)
{
	// 사망 타이머가 나중에 또 숨기고 완료를 알리지 않게 끊는다
	if (Owner)
	{
		Owner->GetWorldTimerManager().ClearTimer(DeathTimerHandle);
	}
	Super::FinalizeDeath(Owner);
}

void UUnitPresentation::FinalizeMoveSegment(AUnit* Owner, const TArray<FIntPoint>& Waypoints)
{
	// 진행 중인 이동을 멈춘다 (안 멈추면 다음 Tick에 경로 중간으로 다시 끌고 간다)
	MoveDuration = 0.f;
	MoveElapsedTime = 0.f;
	bIsFacing = false;
	Super::FinalizeMoveSegment(Owner, Waypoints);
}

FVector UUnitPresentation::SamplePath(float Distance) const
{
	int32 Seg = 1;
	while (Seg < MoveCumulativeDist.Num() - 1 && MoveCumulativeDist[Seg] < Distance)
	{
		++Seg;
	}
	const float SegStart = MoveCumulativeDist[Seg - 1];
	const float SegLength = MoveCumulativeDist[Seg] - SegStart;
	const float T = (SegLength > KINDA_SMALL_NUMBER) ? (Distance - SegStart) / SegLength : 1.f;
	return FMath::Lerp(MovePoints[Seg - 1], MovePoints[Seg], FMath::Clamp(T, 0.f, 1.f));
}


void UUnitPresentation::PresentDeath_Implementation(AUnit* Owner)
{
	if (Owner == nullptr)
	{
		return;
	}

	const int32 Serial = Owner->GetPresentationSerial();

	const UUnitAnimSetDataAsset* AnimSet = Owner->GetAnimSet();
	UAnimMontage* Montage = AnimSet ? AnimSet->DeathMontage : nullptr;

	const float Duration = (Montage && PlayMontageOn(Owner, Montage))
		? Montage->GetPlayLength()
		: 0.f;

	if (Duration <= 0.f)
	{
		FinishDeath(Owner, Serial);
		return;
	}

	Owner->GetWorldTimerManager().SetTimer(DeathTimerHandle,
		FTimerDelegate::CreateUObject(this, &UUnitPresentation::FinishDeath, TWeakObjectPtr<AUnit>(Owner), Serial),
		Duration, false);

}

void UUnitPresentation::PresentRevive_Implementation(AUnit* Owner)
{
	if (Owner)
	{
		Owner->SetActorHiddenInGame(false);
		Owner->SetActorEnableCollision(true);
	}
	const UUnitAnimSetDataAsset* AnimSet = Owner ? Owner->GetAnimSet() : nullptr;
	PlayAndNotifyWhenDone(Owner, AnimSet ? AnimSet->ReviveMontage : nullptr);
}

void UUnitPresentation::PresentHit_Implementation(AUnit* Owner)
{
	const UUnitAnimSetDataAsset* AnimSet = Owner ? Owner->GetAnimSet() : nullptr;
	if (AnimSet == nullptr || AnimSet->HitMontages.IsEmpty() || LastHitFrame == GFrameCounter)
	{
		return;
	}
	LastHitFrame = GFrameCounter;

	// 직전 것을 뺀 나머지에서 고른다
	const int32 Count = AnimSet->HitMontages.Num();
	int32 Index = 0;
	if (Count > 1)
	{
		Index = AnimSet->HitMontages.IsValidIndex(LastHitMontageIndex)
			? (LastHitMontageIndex + 1 + FMath::RandHelper(Count - 1)) % Count
			: FMath::RandHelper(Count);
	}
	LastHitMontageIndex = Index;

	// fire-and-forget. 큐를 점유하지 않으므로 완료 통보 없음.
	PlayMontageOn(Owner, AnimSet->HitMontages[Index]);
}

void UUnitPresentation::PresentMoveSegment_Implementation(AUnit* Owner, const TArray<FIntPoint>& Waypoints)
{
	if (Owner == nullptr)
	{
		return;
	}
	bIsFacing = false; // 이동이 방향을 정한다
	MoveSerial = Owner->GetPresentationSerial();

	if (Waypoints.Num() < 2)
	{
		if (Waypoints.Num() == 1)
		{
			Owner->SnapToTile(Waypoints[0]);
		}
		Owner->NotifyMyPresentationFinished(MoveSerial);
		return;
	}

	// ── 도착 정보 ────────────────────────────────────────────
	// 도착 방향은 격자의 마지막 두 칸으로 정확한 4방향
	MoveEndCoord = Waypoints.Last();
	CalcFacingRotation(Waypoints[Waypoints.Num() - 2], MoveEndCoord, MoveFinalRotation);

	const UGridManager* GridManager = Owner->GetWorld() ? Owner->GetWorld()->GetSubsystem<UGridManager>() : nullptr;
	if (GridManager == nullptr)
	{
		MoveDuration = 0.f;
		Owner->SetActorRotation(MoveFinalRotation);
		Owner->NotifyMyPresentationFinished(MoveSerial);
		return;
	}
	const float TileSize = GridManager->GetTileSize();

	// ── 1~3) 칸 경로 → 부드러운 월드 꺾은선 (경로 화살표와 같은 함수) ──
	// 첫 점은 실제 현재 위치
	TArray<FIntPoint> Corners;
	MovePoints = GridPath::BuildSmoothPath(*GridManager, Waypoints,
		[Owner](const FIntPoint& Coord) { return Owner->GetStandLocation(Coord); },
		Owner->GetActorLocation(), &Corners);

	// ── 4) 누적 거리 표 (점 목록이 확정된 뒤에) ─────────────
	MoveCumulativeDist.Reset();
	MoveCumulativeDist.Add(0.f);
	for (int32 i = 1; i < MovePoints.Num(); ++i)
	{
		MoveCumulativeDist.Add(MoveCumulativeDist.Last() + static_cast<float>(FVector::Dist(MovePoints[i - 1], MovePoints[i])));
	}
	const float TotalLength = MoveCumulativeDist.Last();

	// ── 5) 소요 시간 ─────────────────────────────────────────
	const int32 NumTiles = Waypoints.Num() - 1;
	// MoveDuration = NumTiles * SecondsPerTile;                                    // A: 시간 고정
	MoveDuration = (TileSize > 0.f)
		? TotalLength / (TileSize / SecondsPerTile)   // B: 속도 고정 (한 칸 거리를 SecondsPerTile초에)
		: NumTiles * SecondsPerTile;
	MoveElapsedTime = 0.f;


	// 디버그하기
	DrawDebugMovePath(Owner, Waypoints, Corners, TileSize);

	// ── 6) 갈 거리가 없으면 즉시 완료 ────────────────────────
	if (MoveDuration <= 0.f || TotalLength <= KINDA_SMALL_NUMBER)
	{
		MoveDuration = 0.f;
		Owner->SnapToTile(MoveEndCoord);
		Owner->SetActorRotation(MoveFinalRotation);
		Owner->NotifyMyPresentationFinished(MoveSerial);
		return;
	}

	// 긴 이동이 고정 타임아웃(8초)에 잘리지 않게, 예상 시간 + 여유로 늘린다
	if (UCombatEventComponent* EventComp = Owner->GetCombatEventComponent())
	{
		EventComp->ExtendTimeout(MoveSerial, MoveDuration + MoveTimeoutMargin);
	}
}

void UUnitPresentation::PresentFace_Implementation(AUnit* Owner, const FIntPoint& From, const FIntPoint& Toward)
{
	FRotator Target;
	if (Owner == nullptr || CalcFacingRotation(From, Toward, Target) == false)
	{
		return;
	}
	FaceTargetRotation = Target;
	bIsFacing = true;
}

void UUnitPresentation::TickPresentation(AUnit* Owner, float DeltaTime)
{
	if (Owner == nullptr)
	{
		return;
	}

	// 이동 연출이 없으면 회전만 처리
	if (IsPresentingMove() == false)
	{
		if (bIsFacing)
		{
			TickFace(Owner, DeltaTime);
		}
		return;
	}

	// 경과 시간을 더하고 진행률을 구해 출발부터 현재까지 이동한 거리 계산
	MoveElapsedTime += DeltaTime;
	const float Alpha = FMath::Clamp(MoveElapsedTime / MoveDuration, 0.f, 1.f);
	const float Distance = Alpha * MoveCumulativeDist.Last();

	const float TotalLength = MoveCumulativeDist.Last();

	// 위치: 지금 거리
	const FVector Position = SamplePath(Distance);
	Owner->SetActorLocation(Position);

	// 회전: 경로상 조금 앞을 바라본다. 끝에 다다르면 도착 방향
	const FVector Ahead = SamplePath(FMath::Min(Distance + FacingLookAhead, TotalLength));
	const FVector ToAhead = Ahead - Position;
	const FRotator Facing = (ToAhead.SizeSquared2D() > 1.f)
		? FRotator(0.f, ToAhead.Rotation().Yaw, 0.f)
		: MoveFinalRotation;
	Owner->SetActorRotation(FMath::RInterpTo(Owner->GetActorRotation(), Facing, DeltaTime, RotationInterpSpeed));

	/*
	* 마지막 칸에 정확히 스냅하고 연출 종료 통보. 남은 회전은 TickFace가 부드럽게 마무리한다
	* (대각선으로 끝나면 최대 45° 남는다. 바로 맞추면 툭 돈다)
	*/
	if (Alpha >= 1.f)
	{
		Owner->SnapToTile(MoveEndCoord);
		FaceTargetRotation = MoveFinalRotation;
		bIsFacing = true;

		MoveDuration = 0.f;
		MoveElapsedTime = 0.f;

		Owner->NotifyMyPresentationFinished(MoveSerial); // 마지막 줄
		return;
	}
}

bool UUnitPresentation::NeedsTick() const
{
	bool bNeedsTick = IsPresentingMove() || bIsFacing;

	return bNeedsTick;
}


void UUnitPresentation::DrawDebugMovePath(const AUnit* Owner, const TArray<FIntPoint>& Waypoints,
	const TArray<FIntPoint>& Corners, float TileSize) const
{
#if ENABLE_DRAW_DEBUG
	const int32 Level = CVarDebugMovePath.GetValueOnGameThread();
	UWorld* World = Owner ? Owner->GetWorld() : nullptr;
	if (Level <= 0 || World == nullptr)
	{
		return;
	}

	const float LifeTime = MoveDuration + 1.5f; // 걷는 동안 + 도착 후 잠깐
	auto Lift = [](const FVector& P, float Z) { return P + FVector(0.f, 0.f, Z); }; // 선끼리 겹치지 않게 높이만 다르게

	// 경로 칸 바닥 (노랑)
	if (Level >= 2)
	{
		const FVector Half(TileSize * 0.45f, TileSize * 0.45f, 2.f);
		for (const FIntPoint& Tile : Waypoints)
		{
			DrawDebugBox(World, Lift(Owner->GetStandLocation(Tile), 2.f), Half, FColor::Yellow, false, LifeTime, 0, 2.f);
		}
	}

	// 원래 경로: 칸 중심을 잇는 꺾은선 (빨강)
	for (int32 i = 1; i < Waypoints.Num(); ++i)
	{
		DrawDebugLine(World,
			Lift(Owner->GetStandLocation(Waypoints[i - 1]), 5.f),
			Lift(Owner->GetStandLocation(Waypoints[i]), 5.f),
			FColor::Red, false, LifeTime, 0, 4.f);
	}

	// 실 당기기 결과 (파랑)
	if (Level >= 2)
	{
		for (int32 i = 1; i < Corners.Num(); ++i)
		{
			DrawDebugLine(World,
				Lift(Owner->GetStandLocation(Corners[i - 1]), 10.f),
				Lift(Owner->GetStandLocation(Corners[i]), 10.f),
				FColor::Blue, false, LifeTime, 0, 4.f);
		}
	}

	// 실제로 걷는 최종 경로 (초록)
	for (int32 i = 1; i < MovePoints.Num(); ++i)
	{
		DrawDebugLine(World, Lift(MovePoints[i - 1], 15.f), Lift(MovePoints[i], 15.f),
			FColor::Green, false, LifeTime, 0, 5.f);
	}
#endif
}

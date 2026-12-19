#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Types/SynchroPostTypes.h"
#include "GridTrigger.generated.h"

class AUnit;
struct FTileGrid;

/** 서버가 감시 구역을 검사하는 시점. 이동 경로의 각 걸음과 이동을 마친 뒤의 점유 상태를 구분한다. */
UENUM(BlueprintType)
enum class EGridTriggerEvent : uint8
{
	/** 감시 칸에 들어선 걸음마다 검사한다. 지나가는 칸도 포함하며, Boundary Only를 켜면 구역 밖에서 들어올 때만 검사한다. */
	UnitEnter UMETA(DisplayName = "Unit Enter"),

	/** 감시 칸을 떠난 걸음마다 검사한다. Boundary Only를 켜면 구역 밖으로 나갈 때만 검사한다. 같은 걸음의 진입보다 먼저 처리한다. */
	UnitExit UMETA(DisplayName = "Unit Exit"),

	/** 등록 시 한 번, 이후 감시 칸의 점유자가 바뀌면 검사한다. 이동 중 통과한 칸은 제외하고 이동 전후의 점유를 구역 전체에서 한 번 비교한다. */
	OccupancyChanged UMETA(DisplayName = "Occupancy Changed"),

	/** 한 칸 이상 이동한 유닛이 살아서 감시 칸에 멈추면 한 번 검사한다. 목적지에 못 가고 도중에 멈춘 경우도 포함한다. */
	MovementFinished UMETA(DisplayName = "Movement Finished")
};

/** 이동한 유닛을 설치 당시의 진영과 비교한다. 점유 변경에는 진영 필터를 적용하지 않는다. */
UENUM(BlueprintType)
enum class EGridTriggerTarget : uint8
{
	/** 설치자 자신을 포함한 모든 진영에 반응한다. 설치자가 없는 맵 기믹에도 사용할 수 있다. */
	Any UMETA(DisplayName = "Any"),

	/** 설치자 자신과 설치 당시 같은 진영인 유닛에 반응한다. 등록할 때 설치자가 필요하다. */
	Ally UMETA(DisplayName = "Ally"),

	/** 설치자 자신을 제외하고 설치 당시 진영과 다른 유닛에 반응한다. 중립도 진영이 다르면 적으로 취급한다. 등록할 때 설치자가 필요하다. */
	Enemy UMETA(DisplayName = "Enemy")
};

/** 여러 구역이 공유할 발동 조건과 수명 설정. 실제 좌표와 남은 횟수는 등록한 구역마다 따로 관리한다. */
UCLASS(BlueprintType)
class SYNCHROPOST_API UGridTriggerDataAsset : public UDataAsset
{
	GENERATED_BODY()

public:
	/** 검사할 사건을 하나 이상 선택한다. 여러 사건을 선택해도 같은 구역의 발동 횟수를 공유한다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Trigger")
	TSet<EGridTriggerEvent> Events;

	/** 켜면 같은 구역 안에서 칸을 옮길 때 진입과 이탈을 모두 건너뛴다. 점유 변경과 이동 종료에는 영향이 없다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Trigger")
	bool bBoundaryOnly = false;

	/** 진입·이탈·이동 종료에 반응할 대상. 설치자가 없는 구역은 Any를 선택한다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Trigger")
	EGridTriggerTarget Target = EGridTriggerTarget::Any;

	/** 한 이동 명령에서 처음 수락한 뒤에는 같은 구역의 다른 사건도 건너뛴다. 다음 이동 명령에서는 다시 발동할 수 있다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Trigger")
	bool bOncePerMovement = false;

	/** 구역 전체에서 수락할 수 있는 총횟수. 0은 무제한이며 1이면 첫 수락 직후 모든 감시 칸에서 해제된다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Lifetime", meta = (ClampMin = "0"))
	int32 ActivationLimit = 0;

	/** 설치한 라운드를 포함한 지속 기간. 1이면 설치한 라운드가 끝날 때 해제되고 0이면 라운드로 만료되지 않는다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Lifetime", meta = (ClampMin = "0"))
	int32 DurationRounds = 0;

	/** 켜면 살아 있는 설치자가 필요하며 설치자가 죽으면 구역을 해제한다. 설치 후 독립적으로 남는 지뢰는 끈다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Lifetime")
	bool bExpireOnSourceDeath = false;

	/** 수신자가 실행할 행동을 구분하는 태그. Receive Grid Trigger에서 Definition을 통해 읽는다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Trigger")
	FGameplayTag ActionTag;

	/** 구역 표시용 스타일 태그. 비워 두면 표시를 지정하지 않는다. 현재는 설정만 보관하며 오버레이 렌더링은 지원하지 않는다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Visual")
	FGameplayTag OverlayStyle;
};

/** 서버가 수신자에게 전달하는 사건 한 건의 정보. 이동한 유닛과 구역을 설치한 유닛을 구분한다. */
USTRUCT(BlueprintType)
struct SYNCHROPOST_API FGridTriggerContext
{
	GENERATED_BODY()

public:
	/** 등록한 구역 전체를 식별하는 번호. 같은 정의로 설치한 다른 구역과 구분하거나 이 구역만 해제할 때 쓴다. */
	UPROPERTY(BlueprintReadOnly)
	int64 Handle = 0;

	/** 이 구역을 등록할 때 사용한 데이터 에셋. Action Tag 등 공통 설정을 담는다. */
	UPROPERTY(BlueprintReadOnly)
	TObjectPtr<UGridTriggerDataAsset> Definition;

	/** 구역을 설치한 유닛. 맵에서 직접 설치했거나 설치자가 사라졌으면 비어 있을 수 있다. */
	UPROPERTY(BlueprintReadOnly)
	TObjectPtr<AUnit> Source;

	/** 이동한 유닛. 점유 변경에서는 비어 있으므로 Coordinates의 각 칸을 Grid Manager에서 조회한다. */
	UPROPERTY(BlueprintReadOnly)
	TObjectPtr<AUnit> Unit;

	/** 이번 통보를 발생시킨 사건. 여러 사건을 구독한 경우 이 값으로 처리를 나눈다. */
	UPROPERTY(BlueprintReadOnly)
	EGridTriggerEvent Event = EGridTriggerEvent::UnitEnter;

	/** 진입·이탈은 이번 걸음의 출발 칸, 이동 종료는 전체 이동의 시작 칸이다. 점유 변경에서는 사용하지 않는다. */
	UPROPERTY(BlueprintReadOnly)
	FIntPoint From = FIntPoint::ZeroValue;

	/** 진입·이탈은 이번 걸음의 도착 칸, 이동 종료는 실제로 멈춘 칸이다. 점유 변경에서는 사용하지 않는다. */
	UPROPERTY(BlueprintReadOnly)
	FIntPoint To = FIntPoint::ZeroValue;

	/** 이 구역에 등록된 모든 감시 좌표. 여러 발판의 동시 점유를 확인할 때 각 칸의 현재 점유자를 조회한다. */
	UPROPERTY(BlueprintReadOnly)
	TArray<FIntPoint> Coordinates;
};

/** 서버에서 그리드 트리거의 행동을 처리할 액터가 구현하는 인터페이스. */
UINTERFACE(Blueprintable)
class SYNCHROPOST_API UGridTriggerReceiver : public UInterface
{
	GENERATED_BODY()
};

/** 발동 조건을 통과한 사건을 받아 행동의 수락 여부를 즉시 결정한다. */
class SYNCHROPOST_API IGridTriggerReceiver
{
	GENERATED_BODY()

public:
	/** 행동을 수락하면 true를 반환한다. false면 발동 횟수를 소비하지 않고 같은 이동 중에도 다시 시도할 수 있다. */
	UFUNCTION(BlueprintNativeEvent, BlueprintAuthorityOnly, Category = "Grid Trigger")
	bool ReceiveGridTrigger(const FGridTriggerContext& Context);
};

/** 서버에 설치된 구역 하나의 실행 상태. 감시 좌표 전체가 남은 횟수와 만료 라운드를 공유한다. */
USTRUCT()
struct FGridTriggerInstance
{
	GENERATED_BODY()

public:
	UPROPERTY()
	TObjectPtr<UGridTriggerDataAsset> Definition;

	TArray<FIntPoint> Coordinates;
	TWeakObjectPtr<AActor> Receiver;
	TWeakObjectPtr<AUnit> Source;
	EFaction SourceFaction = EFaction::Neutral;
	int32 Remaining = 0;
	int32 LastRound = 0;
	bool bExecuting = false;
};

/** 서버 GridManager가 소유하는 구역 등록부. 좌표로 후보를 찾고 핸들 순서대로 검사한다. */
USTRUCT()
struct FGridTriggerRegistry
{
	GENERATED_BODY()

public:
	// 핸들 상위 32비트는 스테이지 번호, 하위는 등록 순번이다. 등록 실패 시 0을 반환한다.
	int64 Add(const FTileGrid& Grid, FGridTriggerInstance Instance, int32 StageSerial, int32 Round);
	bool Remove(int64 Handle);
	void Reset();
	void Prune(int32 EndedRound = 0, const ULevel* RemovedLevel = nullptr);

	TArray<int64> Collect(const TArray<FIntPoint>& Coordinates) const;
	void Dispatch(const TArray<int64>& Candidates, EGridTriggerEvent Event, AUnit* Unit,
		FIntPoint From, FIntPoint To, TSet<int64>* Activated, TFunctionRef<bool()> CanContinue,
		TFunctionRef<bool(AActor*, const FGridTriggerContext&)> Execute);

	bool IsEmpty() const { return InstanceByHandle.IsEmpty(); }
	bool Contains(int64 Handle) const { return InstanceByHandle.Contains(Handle); }

private:
	UPROPERTY()
	TMap<int64, FGridTriggerInstance> InstanceByHandle;

	TMap<FIntPoint, TArray<int64>> HandlesByCoord;
	uint32 NextId = 0;
};

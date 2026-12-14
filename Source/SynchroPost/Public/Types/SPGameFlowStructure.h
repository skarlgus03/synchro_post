#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "SPGameFlowStructure.generated.h"


class UStageDataAsset;
class UUnitDataAsset;
class ASPPlayerState;
class UItemDataAsset;


UENUM(BlueprintType)
enum class EStageType : uint8
{
	Combat,
	Elite,
	Boss,
	Event,
	Rest,
	Upgrade,
	Shop,
	Draft
};


USTRUCT(BlueprintType)
struct FEnemySpawnInfo
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Enemy")
	TObjectPtr<UUnitDataAsset> UnitData;

	// 난이도 스케일링 계수 등 (나중에 구체화)
	UPROPERTY(EditAnywhere, Category = "Enemy")
	int32 ScalingLevel = 0;
};

// 순수 장식용 메쉬. 로직이 없고, 단순히 스테이지 디자인을 위해 배치되는 오브젝트
USTRUCT(BlueprintType)
struct FPropSlotInfo
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere)
	FGameplayTag SlotType;
	
	UPROPERTY(EditAnywhere)
	FTransform Transform;

	UPROPERTY(EditAnywhere) 
	TSoftObjectPtr<UStaticMesh> Mesh;
};

// 실제 액터로 스폰되는 로직이 있는 오브젝트. (NPC, 상호작용 오브젝트 등)
USTRUCT(BlueprintType)
struct FEntitySlotInfo
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere)
	FGameplayTag SlotType;

	UPROPERTY(EditAnywhere)
	TSoftClassPtr<AActor> ActorClass;

	UPROPERTY(EditAnywhere)
	FTransform Transform;
};

USTRUCT(BlueprintType)
struct FExitSlotInfo
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere)
	FGameplayTag Position;

	UPROPERTY(EditAnywhere)
	FTransform Transform;

	UPROPERTY(EditAnywhere)
	TSoftObjectPtr<UStaticMesh> Mesh;
};

USTRUCT(BlueprintType)
struct FFloorGenerationConfig
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere)
	int32 StageCount = 10;

	UPROPERTY(EditAnywhere)
	float CombatStageRatio = 0.5f;

	UPROPERTY(EditAnywhere)
	int32 GuaranteedUpgradeCount = 1;
	
	UPROPERTY(EditAnywhere)
	bool bGuaranteeRestBeforeBoss = true;

	UPROPERTY(EditAnywhere)
	int32 LaneCount = 5;

	UPROPERTY(EditAnywhere)
	TMap<EStageType, float> NonCombatWeights;

	FFloorGenerationConfig()
	{
		NonCombatWeights.Add(EStageType::Event, 10.f);
		NonCombatWeights.Add(EStageType::Rest, 5.0f);
		NonCombatWeights.Add(EStageType::Upgrade, 2.0f);
		NonCombatWeights.Add(EStageType::Shop, 5.0f);
		NonCombatWeights.Add(EStageType::Draft, 2.0f);
	}
};

UENUM(BlueprintType)
enum class EGameDifficulty : uint8
{
	Easy,
	Normal,
	Hard,
	Challenge
};

USTRUCT(BlueprintType)
struct FDifficultySetting
{
	GENERATED_BODY()

	// 엘리트 스테이지가 등장할 확률
	UPROPERTY(EditAnywhere)
	float EliteChance = 0.0f;

	// 몬스터 스폰 예산에 곱해지는 계수
	UPROPERTY(EditAnywhere)
	float BudgetMultiplier = 1.0f;

	// 몬스터 스탯에 곱해지는 계수
	UPROPERTY(EditAnywhere)
	float MonsterStatMultiplier = 1.0f;

	// 특수 제약 
	UPROPERTY(EditAnywhere, meta = (Categories = "Modifier"))
	FGameplayTagContainer ModifierTags;
};

USTRUCT(BlueprintType)
struct FStageNode
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stage")
	EStageType StageType = EStageType::Combat;

	// 이 노드가 실제로 로드할 그리드/ 적 구성 데이터
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stage")
	TSoftObjectPtr<UStageDataAsset> StageData;

	// 이 노드의 깊이 (루트 노드가 0)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stage")
	int32 Depth = 0;

	// 다음으로 이어질 수 있는 노드들의 인덱스 
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stage")
	TArray<int32> NextNodeIndices;

	UPROPERTY(BlueprintReadOnly, Category = "Stage")
	TArray<FEnemySpawnInfo> ResolvedEnemyComposition;
};

// 런 진행 단계 (서버가 바꾸고, 클라는 복제로 받아 UI를 정한다)
UENUM(BlueprintType)
enum class ERunPhase : uint8
{
	None,
	Deploy,		// 스테이지 로드 + 배치 + 준비 완료 대기
	Combat,
	NodeSelect,
	RunEnd
};

UENUM(BlueprintType)
enum class EPlayerActivity : uint8
{
	None,		// 전투 중 등 따로 보여줄 것이 없음
	Deploying,	// 배치 중 (준비 안 함)
	Ready,		// 준비 완료
	Rewarding,	// 보상 확인 중
	Voting,		// 다음 노드 고르는 중
	Voted		// 투표 완료 (추첨 대기)
};

// 노드 선택 화면에 보여줄 정보만 (그래프 전체나 적 구성은 클라에 보내지 않는다)
USTRUCT(BlueprintType)
struct FNodeChoice
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Run Progress")
	int32 NodeIndex = INDEX_NONE;

	UPROPERTY(BlueprintReadOnly, Category = "Run Progress")
	EStageType StageType = EStageType::Combat;
};

// 한 플레이어의 노드 투표. StageSerial이 현재 스테이지 번호와 같을 때만 유효
USTRUCT(BlueprintType)
struct FNodeVote
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Run Progress")
	int32 StageSerial = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Run Progress")
	int32 NodeIndex = INDEX_NONE;
};

// 추첨 당시 표 한장
USTRUCT(BlueprintType)
struct FNodeBallot
{
	GENERATED_BODY()

	// 표의 주인
	UPROPERTY(BlueprintReadOnly, Category = "Run Progress")
	TObjectPtr<ASPPlayerState> Voter;

	UPROPERTY(BlueprintReadOnly, Category = "Run Progress")
	int32 NodeIndex = INDEX_NONE;
};


// 이번 스테이지 추첨 결과. StageSerial이 현재 번호와 같으면 결정된 것
USTRUCT(BlueprintType)
struct FNodeVoteResult
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Run Progress")
	int32 StageSerial = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Run Progress")
	int32 NodeIndex = INDEX_NONE;

	// PlayerNumber 순. 투표 표 배열
	UPROPERTY(BlueprintReadOnly, Category = "Run Progress")
	TArray<FNodeBallot> Ballots;

	UPROPERTY(BlueprintReadOnly, Category = "Run Progress")
	int32 WinnerBallotIndex = INDEX_NONE;
};

UENUM(BlueprintType)
enum class ECombatResult : uint8
{
	Victory,
	Defeat
};

// 보상 받기 요청이 거부된 이유 (결정 0030)
UENUM(BlueprintType)
enum class ERewardClaimRejectReason : uint8
{
	None,
	NotRewardPhase,		// 보상 단계가 아님 (지난 스테이지 요청 포함)
	AlreadyClaimed,		// 그 아이템은 이미 누가 받았다 (공개 순번 불일치)
	InvalidSlot,		// 없는 슬롯
	NotMySlot,			// 요청자가 맡은 슬롯이 아님
	GiveFailed			// 지급 실패 (아이템 생성 실패)
};

// 공개된 보상 하나를 누가 받았나
USTRUCT(BlueprintType)
struct FRewardClaim
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Reward")
	TObjectPtr<UItemDataAsset> Item;

	UPROPERTY(BlueprintReadOnly, Category = "Reward")
	int32 UnitSlotIndex = INDEX_NONE;

	UPROPERTY(BlueprintReadOnly, Category = "Reward")
	TObjectPtr<ASPPlayerState> Claimer;
};

// 이번 스테이지 보상 공개 상태. StageSerial이 현재 번호와 같을 때만 유효.
// 다음 아이템은 서버만 안다 (하나씩 공개). 이 구조체 하나로 결과 창을 다 그릴 수 있게 직전 수령도 담는다
USTRUCT(BlueprintType)
struct FRewardReveal
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Reward")
	int32 StageSerial = 0;

	// 지금 공개 중인 아이템의 순번 (0부터). TotalCount와 같으면 다 받았다
	UPROPERTY(BlueprintReadOnly, Category = "Reward")
	int32 RevealIndex = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Reward")
	int32 TotalCount = 0;

	// 다 받았으면 nullptr
	UPROPERTY(BlueprintReadOnly, Category = "Reward")
	TObjectPtr<UItemDataAsset> CurrentItem;

	// 이번 스테이지에서 마지막으로 받은 것. 아직 아무도 안 받았으면 Item이 nullptr
	UPROPERTY(BlueprintReadOnly, Category = "Reward")
	FRewardClaim LastClaim;
};


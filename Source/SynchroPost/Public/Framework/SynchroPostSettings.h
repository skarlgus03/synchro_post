#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "Unit/UnitStatDataAsset.h"
#include "Unit/UnitDataAsset.h"
#include "GameplayTagContainer.h"
#include "Types/SPGameFlowStructure.h"
#include "UI/UnitHealthBarWidget.h"
#include "SynchroPostSettings.generated.h"



UCLASS(Config=Game, defaultconfig, meta=(DisplayName="SynchroPost Settings"))
class SYNCHROPOST_API USynchroPostSettings : public UDeveloperSettings
{
	GENERATED_BODY()

	// ======================================== PROPERTIES ========================================
public:
	UPROPERTY(Config, EditAnywhere, Category = "Stats")
	TSoftObjectPtr<UUnitStatDataAsset> BaseStatDefaultData;

	// 상태이상의 이동포인트 페널티 수치를 정합니다. 0.1% 단위: 0 = 이동불가, 500 = 절반, 1000 = 정상
	UPROPERTY(Config, EditAnywhere, Category = "Movement", meta = (Categories = "StatusEffect"))
	TMap<FGameplayTag, int32> DefaultMovementPenaltyTable;

	// 속도가 이동포인트로 환산되는 비율을 정합니다. 1 = 1속도당 1이동포인트, 0.5 = 1속도당 0.5이동포인트
	UPROPERTY(Config, EditAnywhere, Category = "Movement")
	float SpeedToMovePointRatio = 0.1f;


	// 난이도별 수치값 설정
	UPROPERTY(Config, EditAnywhere, Category = "Floor Generation")
	TMap<EGameDifficulty, FDifficultySetting> DifficultySettings;

	// 기본 전투 스테이지 몬스터 예산 값
	UPROPERTY(Config, EditAnywhere, Category = "Floor Generation")
	int32 BaseCombatBudget = 5;

	// 층에 따른 예산 증가량
	UPROPERTY(Config, EditAnywhere, Category = "Floor Generation")
	int32 BudgetPerFloor = 3;

	// 기본 엘리트 스테이지 몬스터 예산 값
	UPROPERTY(Config, EditAnywhere, Category = "Floor Generation")
	int32 BaseEliteBudget = 8;

	// 기본 보스 호위 몬스터 예산 값
	UPROPERTY(Config, EditAnywhere, Category = "Floor Generation")
	int32 BaseBossEscortBudget = 6;

	// 추첨 결과를 보여주는 시간 (초). 끝나면 뽑힌 노드로 진입한다.
	UPROPERTY(Config, EditAnywhere, Category = "Run Flow", meta = (ClampMin = "0.0"))
	float VoteRevealDuration = 3.f;

	// AI 유닛마다 모든 기기의 연출 완료를 기다리는 최대 시간(초).
	UPROPERTY(Config, EditAnywhere, Category = "Combat", meta = (ClampMin = "0.1"))
	float AITurnWaitTimeoutSeconds = 10.f;


	UPROPERTY(Config, EditAnywhere, Category = "Test")
	TArray<TSoftObjectPtr<UUnitDataAsset>> TestParty;

	UPROPERTY(Config, EditAnywhere, Category = "Presentation")
	TSubclassOf<UUnitPresentationBase> DefaultPresentationClass;

	UPROPERTY(Config, EditAnywhere, Category = "UI")
	TSubclassOf<UUnitHealthBarWidget> DefaultHealthBarWidgetClass;

	UPROPERTY(Config, EditAnywhere, Category = "Players")
	TArray<FLinearColor> PlayerColors = {
		FLinearColor(0.90f, 0.20f, 0.20f),	// 1P 빨강
		FLinearColor(0.20f, 0.45f, 1.00f),	// 2P 파랑
		FLinearColor(0.25f, 0.80f, 0.30f),	// 3P 초록
		FLinearColor(1.00f, 0.80f, 0.15f),	// 4P 노랑
		FLinearColor(0.65f, 0.30f, 0.90f),	// 5P 보라
		FLinearColor(1.00f, 0.50f, 0.10f),	// 6P 주황
	};
};


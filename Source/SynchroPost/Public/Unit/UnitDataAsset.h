#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Unit/UnitStatDataAsset.h"
#include "Skill/SkillDataAsset.h"
#include "Types/SPUIStructure.h"
#include "UnitDataAsset.generated.h"

class UUnitPresentationBase;
class UUnitHealthBarWidget;
class UUnitAnimSetDataAsset;
class UUnitAttachment;
class UUnitAIBrain;




UCLASS()
class SYNCHROPOST_API UUnitDataAsset : public UPrimaryDataAsset
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif

	FHealthBarSettings GetHealthBarSettings() const
	{
		FHealthBarSettings Settings;
		Settings.WidgetClass = HealthBarWidgetClass;
		Settings.Socket = HealthBarSocket;
		Settings.ZOffset = HealthBarZOffset;
		Settings.Display = HealthBarDisplay;
		return Settings;
	}

	// ======================================== PROPERTIES ========================================
public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Identity")
	FText UnitName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Visual")
	TSoftObjectPtr<USkeletalMesh> UnitMesh;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Visual")
	FRotator MeshRotationOffset = FRotator(0.f, -90.f, 0.f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Visual")
	TObjectPtr<UUnitAnimSetDataAsset> AnimSet;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stats")
	TObjectPtr<UUnitStatDataAsset> UnitStatData;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skills", meta = (Categories = "Skill.Slot"))
	TMap<FGameplayTag, TObjectPtr<USkillDataAsset>> SkillDataAssetMap;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gimmick Stats", meta = (Categories = "Stat.Gimmick"))
	TMap<FGameplayTag, int32> GimmickStats;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Presentation")
	TSubclassOf<UUnitPresentationBase> PresentationClass;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "UI")
	TSubclassOf<UUnitHealthBarWidget> HealthBarWidgetClass;

	// 체력바 높이의 기준이 될 본/소켓 이름. 비워두면 메시 바운즈를 사용
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "UI")
	FName HealthBarSocket = NAME_None;

	// 위에서 구한 기준 높이에 더할 여유값. 음수가능
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "UI")
	float HealthBarZOffset = 20.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "UI")
	EHealthBarDisplay HealthBarDisplay = EHealthBarDisplay::WhenDamaged;

	// 캐릭터 부착물
	UPROPERTY(EditAnywhere, Instanced, BlueprintReadOnly, Category = "Attachments")
	TArray<TObjectPtr<UUnitAttachment>> Attachments;

	// 비우면 플레이어 조종 전용. 적은 최소한 UnitAIBrain(턴 넘기기)을 넣어야 함
	UPROPERTY(EditAnywhere, Instanced, BlueprintReadOnly, Category = "AI")
	TObjectPtr<UUnitAIBrain> AIBrain;
};

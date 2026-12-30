#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "Types/SPCombatEventStructure.h"
#include "PresentationStep.generated.h"

class UCombatPresentation;
class USkillComponent;
struct FEffectSetNames;

/**
 * 연출 대본의 한 줄.
 *
 * 책임은 두 가지뿐이다.
 *   (1) 뭔가를 시작한다
 *   (2) 그게 끝나면 Finish()를 부른다
 * 판단이나 계산은 하지 않는다.
 */
UCLASS(Abstract, EditInlineNew, DefaultToInstanced, BlueprintType)
class SYNCHROPOST_API UPresentationStep : public UObject
{
	GENERATED_BODY()

	// ========================================== EVENTS ==========================================
public:
	DECLARE_DELEGATE(FOnStepFinished);
	FOnStepFinished OnStepFinishedEvent;

	// ========================================= FUNCTIONS ========================================
public:
	void Begin(UCombatPresentation* InPresentation);

	/** 연출 중단(타임아웃) 시 정리. 이미 끝난 Step에도 불린다. 남은 결과는 대본이 보여준다 */
	virtual void Abort() {}

	// 시작한 뒤 끝날 때까지의 예상 시간(초). 시간 제한이 긴 몽타주나 투사체를 자르지 않게 한다. 모르면 0
	virtual float GetExpectedSeconds() const { return 0.f; }

	// 결과를 보여주는 Step이면 맡을 EffectName 목록. 빈 목록 = 다른 Step이 맡지 않은 나머지 전부. 결과와 무관한 Step은 nullptr
	virtual const TArray<FName>* GetResultNames() const { return nullptr; }

	// DA를 저장할 때의 검사. KnownNames = 이 DA에 있는 이름
	virtual void CollectErrors(const FEffectSetNames& KnownNames, TArray<FText>& OutErrors) const;

	// Finish() 뒤에도 아직 보여줄 것이 남았나 (기다리지 않는 투사체). 대본은 이것까지 끝나야 끝난다
	virtual bool HasBackgroundWork() const { return false; }

protected:
	/**
	 * 스텝 시작. 자식 클래스가 오버라이드한다.
	 * 기본 구현이 '즉시 종료'인 이유 - 잘못 만든 스텝 하나가 연출 큐 전체를
	 * 멈추게 하면 턴제에서는 게임이 그대로 정지한다. PURE_VIRTUAL을 쓰지 않는다.
	 */
	virtual void Start() { Finish(); }

	/** "나 끝났어". 두 번 불려도 한 번만 통과시킨다. */
	void Finish();

	bool IsFinished() const { return bFinished; }

	UCombatPresentation* GetPresentation() const { return Presentation; }
	const FEffectEventPayload& GetPayload() const;

	// 연출 주체. 없을 수 있다 (주인 없는 함정)
	AUnit* GetSubject() const { return GetPayload().Subject.Get(); }

	// 애님 큐를 받을 곳. 주체가 없으면 nullptr
	USkillComponent* GetCueSource() const;

	FVector GetTileLocation(const FIntPoint& Coordinate) const;

	// 타겟의 월드 위치. 유닛이 있으면 액터 위치. 없으면 타일 바닥
	FVector ResolveTargetLocation(const FAffectedTarget& Target,
		FName InSocketName = NAME_None,
		const FVector& InOffset = FVector::ZeroVector) const;

	// ======================================== PROPERTIES ========================================
public:
	// 업그레이드가 이 Step을 가리키는 이름. 가리킬 것만 적는다. DA 안에서 겹치면 안 된다 (분기 안쪽 포함)
	UPROPERTY(EditAnywhere, Category = "Step")
	FName StepName;

private:
	UPROPERTY(Transient)
	TObjectPtr<UCombatPresentation> Presentation;

	bool bFinished = false;
};

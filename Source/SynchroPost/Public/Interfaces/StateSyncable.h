#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "Types/SPCombatEventStructure.h"

#include "StateSyncable.generated.h"

UINTERFACE(MinimalAPI, Blueprintable)
class UStateSyncable : public UInterface
{
	GENERATED_BODY()
};

/**
 * 상태 동기화 이벤트(FStateSyncPayload)으로 화면을 맞출 수 있는 객체. 유닛, 장애물, (나중에) 트리거 등.
 * 서버에서 UCombatEventComponent::S_RegisterStateSyncTarget으로 등록해야 이벤트에 담긴다.
 * BP 액터도 구현할 수 있다.
 */
class SYNCHROPOST_API IStateSyncable
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	// 서버: 지금의 보이는 상태를 자기 구조체(FUnitSyncState 등)에 담아 돌려준다. 비어 있으면 이벤트에서 빠진다
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "State Sync")
	FInstancedStruct CaptureSyncState() const;

	// 모든 기기: CaptureSyncState가 만든 구조체를 받아 화면을 맞춘다.
	// 실제로 고친 게 있으면 true (정상 흐름이면 false여야 한다)
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "State Sync")
	bool ApplySyncState(const FInstancedStruct& State);
};

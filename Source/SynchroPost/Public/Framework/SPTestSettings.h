#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "Types/SPGameFlowStructure.h"
#include "SPTestSettings.generated.h"

/*
* PIE 테스트를 원하는 상황에서 시작하게 하는 개인 설정 (Project Settings > Game > SynchroPost Test).
* 사람마다 다르게 쓰므로 git에 올라가지 않는 Saved/Config/<플랫폼>Editor/EditorPerProjectUserSettings.ini에 저장한다
* (defaultconfig가 아닌 설정은 설정 창이 SaveConfig()로 저장한다 — FSettingsSection::Save).
* 패키징 빌드에는 이 ini가 없으므로 전부 꺼진 기본값이 된다.
*/
UCLASS(Config = EditorPerProjectUserSettings, meta = (DisplayName = "SynchroPost Test"))
class SYNCHROPOST_API USPTestSettings : public UDeveloperSettings
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	USPTestSettings();

	// 기본값이면 Editor Preferences에 들어간다. SynchroPost Settings 옆에서 찾도록 Project Settings에 둔다
	virtual FName GetContainerName() const override;

	// ======================================== PROPERTIES ========================================
public:
	// 켜면 0번 노드 대신 이 종류의 노드에서 시작한다. 같은 종류가 여럿이면 가장 앞쪽 층
	UPROPERTY(Config, EditAnywhere, Category = "Start", meta = (InlineEditConditionToggle))
	bool bOverrideStartStage = false;

	UPROPERTY(Config, EditAnywhere, Category = "Start", meta = (EditCondition = "bOverrideStartStage"))
	EStageType StartStageType = EStageType::Combat;

	// 배치 화면에서 준비할 수 있게 되면 모든 창이 자동으로 준비한다 (런 시작 때 sp.Deploy.AutoReady 1)
	UPROPERTY(Config, EditAnywhere, Category = "Start")
	bool bAutoReady = false;

	// 첫 전투가 시작되면 바로 이긴다. 보상 화면부터 테스트할 때 (sp.Run.WinCombat과 같다)
	UPROPERTY(Config, EditAnywhere, Category = "Start")
	bool bAutoWinFirstCombat = false;

	// 런 시작 직후 서버 창에서 순서대로 실행할 콘솔 명령
	// 예: sp.Item.Give 0 DA_Wooden_Sword equip / sp.Unit.SetHealth 1 5
	UPROPERTY(Config, EditAnywhere, Category = "Start")
	TArray<FString> StartCommands;
};

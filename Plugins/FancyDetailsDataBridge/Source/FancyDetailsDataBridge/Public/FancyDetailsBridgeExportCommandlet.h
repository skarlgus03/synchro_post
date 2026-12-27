#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"

#include "FancyDetailsBridgeExportCommandlet.generated.h"

/**
 * CI 및 Track 4b 외부 정적 HTML 뷰어용 통합 번들 추출 Commandlet.
 * DataBridge(export.json, describe_*.json) + FancyDetailsExport(ui.json, thumbnails/*.png, styles/, themes/) + manifest.json을 한 번에 생성한다.
 *
 * 사용법:
 *   UnrealEditor-Cmd.exe <Project>.uproject -run=FancyDetailsBridgeExport -Paths=/Game/SynchroPost -OutDir=<Dir> [-Class=SkillDataAsset] [-Thumbnails] [-Describe] [-IncludeStyles] [-Validate] -unattended -nullrhi
 */
UCLASS()
class FANCYDETAILSDATABRIDGE_API UFancyDetailsBridgeExportCommandlet : public UCommandlet
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	UFancyDetailsBridgeExportCommandlet();

	virtual int32 Main(const FString& Params) override;
};

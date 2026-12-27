#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"

#include "FancyDetailsExportCommandlet.generated.h"

/**
 * DataBridge 없이 단독 실행 가능한 헤드리스 사이드카/썸네일/스타일 추출 Commandlet.
 * 사용법:
 *   UnrealEditor-Cmd.exe <Project>.uproject -run=FancyDetailsExport -Paths=/Game/SynchroPost -OutDir=<Dir> [-Class=SkillDataAsset] [-Thumbnails] [-IncludeStyles] -unattended -nullrhi
 */
UCLASS()
class FANCYDETAILSEXPORT_API UFancyDetailsExportCommandlet : public UCommandlet
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	UFancyDetailsExportCommandlet();

	virtual int32 Main(const FString& Params) override;
};

#pragma once

#include "CoreMinimal.h"
#include "DataBridgeImportPlan.h"
#include "DataBridgeTypes.h"

/**
 * DataBridge Dry-Run(Rehearse) → Stale 스냅샷 검증 → Commit 과정을 관리하는 상태 객체.
 * GUI(SFancyDataBridgeDiffWindow)와 헤드리스 테스트가 동일한 검증·Stale 차단 경로를 공유한다.
 */
class FANCYDETAILSDATABRIDGE_API FFancyDataBridgeDryRunSession
{
	// ========================================= FUNCTIONS ========================================
public:
	void Reset();

	/** 파일 경로(상대 경로면 프로젝트 폴더 기준)를 읽어 Plan + Rehearse + 기준 스냅샷을 생성한다. */
	bool RehearseFromFile(const FString& FilePath);

	/** JSON 문자열에서 직접 Plan + Rehearse + 기준 스냅샷을 생성한다. */
	bool RehearseFromJsonString(const FString& JsonText, const FString& SourceLabel = TEXT("<memory>"));

	/**
	 * Rehearse 시점에 기록한 기준 스냅샷과 현재 에셋 상태를 구조적으로 재비교해 Stale(중간 수정) 여부를 검출한다.
	 * 변경된 대상이 하나도 없으면 false, 하나 이상이면 true를 반환하고 OutStaleReasons에 사유를 채운다.
	 */
	bool HasStaleTargets(TArray<FString>& OutStaleReasons) const;

	/**
	 * Stale 검사를 통과한 경우에만 FDataBridgePipeline::Commit을 실행한다.
	 * Stale이 감지되면 Commit을 호출하지 않고 false를 반환한다.
	 */
	bool TryCommit(TArray<FString>& OutStaleReasons, FDataBridgeContext& OutCommitCtx);

	bool GetIsRehearseSucceeded() const { return bRehearseSucceeded; }
	bool GetIsCommitted() const { return bCommitted; }
	bool CanCommit() const { return bRehearseSucceeded && bCommitted == false; }

	const FString& GetSourceLabel() const { return SourceLabel; }
	const FDataBridgeImportPlan& GetPlan() const { return Plan; }
	const TArray<FString>& GetChanges() const { return Changes; }
	const FDataBridgeContext& GetRehearseContext() const { return RehearseCtx; }
	int32 GetBaselineSnapshotCount() const { return BaselineSnapshotByPackageName.Num(); }

private:
	static bool CaptureAssetSnapshot(
		const FDataBridgeImportEntry& Entry,
		TSharedPtr<FDataBridgeObject>& OutSnapshotObj,
		FString& OutErrorReason);
	static bool AreJsonObjectsEquivalent(const FDataBridgeObject& A, const FDataBridgeObject& B);

	// ======================================== PROPERTIES ========================================
private:
	FString SourceLabel;
	FDataBridgeImportPlan Plan;
	TArray<FString> Changes;
	FDataBridgeContext RehearseCtx;
	TMap<FString, TSharedPtr<FDataBridgeObject>> BaselineSnapshotByPackageName;
	bool bRehearseSucceeded = false;
	bool bCommitted = false;
};

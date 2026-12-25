#pragma once

#include "CoreMinimal.h"
#include "Types/SPCombatEventStructure.h"

/**
 * 대본 하나가 보여 줄 결과와 어디까지 보여 줬는지.
 * Step들이 하나를 같이 써서 같은 결과가 두 번 나오지 않고, 체력바는 어떤 순서로 보여줘도 서버 값으로 끝난다.
 */
struct SYNCHROPOST_API FPresentationResults
{
	/* 표시 단위. 피해 조각 하나, 회복 하나, 상태 변화 하나 */
	struct FPiece
	{
		int32 RecordIndex = INDEX_NONE;
		int32 Amount = 0;              // 표시할 양 (피해 음수, 회복 양수). 상태 변화는 0
		int32 ShownAmount = 0;
		FGameplayTagContainer Tags;    // 숫자 색, 트랙 필터
		bool bCritical = false;
		bool bShown = false;
	};

	void Build(const TArray<FEffectRecord>& InRecords);

	const TArray<FPiece>& GetPieces() const { return Pieces; }
	const FEffectRecord& GetRecord(const FPiece& Piece) const { return Records[Piece.RecordIndex]; }

	// 조각을 PartCount 토막으로 나눈 PartIndex번째를 보여준다. 나눌 수 없는 결과(상태)는 마지막 토막에 나온다.
	// bDoHitMontage = 피해면 맞은 유닛의 피격 모션도 튼다
	void ShowPart(int32 PieceIndex, int32 PartIndex, int32 PartCount, bool bDoHitMontage);

	void ShowRemaining(int32 PieceIndex, bool bDoHitMontage);

	// 지금까지 보여준 결과로 계산한 이 대상의 체력. 체력 결과가 없는 대상이면 INDEX_NONE
	int32 GetPresentedHealth(const AActor* Target) const;

private:
	void ShowAmount(FPiece& Piece, int32 Amount, bool bDoHitMontage);
	void ShowState(FPiece& Piece);

	TArray<FEffectRecord> Records;
	TArray<FPiece> Pieces;

	// 기록마다 지금까지 보여준 양 (초과 피해 포함)과 아직 다 안 보여준 조각 수
	TArray<int32> ShownAmountByRecord;
	TArray<int32> PendingPieceCountByRecord;
};
